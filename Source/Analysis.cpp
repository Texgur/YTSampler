#include "Analysis.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <vector>

static juce::String fr8 (const char* s) { return juce::String::fromUTF8 (s); }

static const char* notesFr[12] = { "Do", "Do#", "Ré", "Mib", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "Sib", "Si" };
static const char* notesEn[12] = { "C",  "C#",  "D",  "Eb",  "E",  "F",  "F#",  "G",   "G#",   "A",  "Bb",  "B"  };

//==============================================================================
AnalysisResult analyseAudio (juce::AudioFormatManager& formatManager,
                             const juce::File& file,
                             const std::atomic<bool>& cancel)
{
    AnalysisResult res;

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
        return res;

    const double sr = reader->sampleRate;
    const auto total = (juce::int64) juce::jmin ((double) reader->lengthInSamples, sr * 240.0);
    const int numCh = (int) juce::jlimit (1u, 2u, reader->numChannels);

    // --- 1. Lecture en mono ---
    std::vector<float> mono ((size_t) total, 0.0f);
    {
        const int blockSize = 65536;
        juce::AudioBuffer<float> block (numCh, blockSize);

        for (juce::int64 pos = 0; pos < total; pos += blockSize)
        {
            if (cancel.load()) return res;

            const int n = (int) juce::jmin ((juce::int64) blockSize, total - pos);
            block.clear();
            reader->read (&block, 0, n, pos, true, numCh > 1);

            for (int ch = 0; ch < numCh; ++ch)
            {
                const float* src = block.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                    mono[(size_t) (pos + i)] += src[i] / (float) numCh;
            }
        }
    }

    // --- 2. Spectre image par image : énergie des attaques + chroma (12 notes) ---
    constexpr int fftOrder = 12;
    constexpr int N = 1 << fftOrder;   // 4096
    constexpr int hop = 512;
    const int numBins = N / 2 + 1;

    if (total < N * 4)
        return res;

    juce::dsp::FFT fft (fftOrder);
    juce::dsp::WindowingFunction<float> window ((size_t) N, juce::dsp::WindowingFunction<float>::hann, false);

    std::vector<float> fftData ((size_t) N * 2);
    std::vector<float> prevLog ((size_t) numBins, 0.0f);
    std::vector<float> onset;
    onset.reserve ((size_t) (total / hop) + 1);

    int frameCount = 0;
    for (juce::int64 start = 0; start + N <= total; start += hop, ++frameCount)
    {
        if ((frameCount & 255) == 0 && cancel.load())
            return res;

        std::fill (fftData.begin(), fftData.end(), 0.0f);
        std::copy (mono.begin() + start, mono.begin() + start + N, fftData.begin());

        window.multiplyWithWindowingTable (fftData.data(), (size_t) N);
        fft.performFrequencyOnlyForwardTransform (fftData.data());

        float flux = 0.0f;

        for (int k = 1; k < numBins; ++k)
        {
            const float mag = fftData[(size_t) k];
            const float lg = std::log1p (mag);
            flux += juce::jmax (0.0f, lg - prevLog[(size_t) k]);
            prevLog[(size_t) k] = lg;
        }

        onset.push_back (flux);
    }

    // --- 2b. Notes jouées (chroma) : grande FFT pour bien séparer les basses ---
    std::array<double, 12> chroma {}, bassChroma {};
    {
        constexpr int order2 = 14;
        constexpr int N2 = 1 << order2;   // 16384 -> ~2,7 Hz de précision
        constexpr int hop2 = N2 / 2;
        const int bins2 = N2 / 2 + 1;

        if (total >= N2)
        {
            juce::dsp::FFT fft2 (order2);
            juce::dsp::WindowingFunction<float> window2 ((size_t) N2, juce::dsp::WindowingFunction<float>::hann, false);

            // Pour chaque case de fréquence : la note (0-11), et si c'est de la basse
            std::vector<int> binNote ((size_t) bins2, -1);
            std::vector<char> isBass ((size_t) bins2, 0);
            for (int k = 1; k < bins2; ++k)
            {
                const double f = k * sr / N2;
                if (f < 35.0 || f > 2500.0)
                    continue;

                const double midiF = 69.0 + 12.0 * std::log2 (f / 440.0);
                const int midi = (int) std::lround (midiF);
                if (f >= 200.0 && std::abs (midiF - midi) > 0.35)   // entre deux notes : on ignore
                    continue;

                binNote[(size_t) k] = ((midi % 12) + 12) % 12;
                isBass[(size_t) k] = f < 200.0 ? 1 : 0;
            }

            std::vector<float> data ((size_t) N2 * 2);
            int frame = 0;
            for (juce::int64 start = 0; start + N2 <= total; start += hop2, ++frame)
            {
                if ((frame & 31) == 0 && cancel.load())
                    return res;

                std::fill (data.begin(), data.end(), 0.0f);
                double energy = 0.0;
                for (int i = 0; i < N2; ++i)
                {
                    const float v = mono[(size_t) (start + i)];
                    data[(size_t) i] = v;
                    energy += (double) v * v;
                }

                if (std::sqrt (energy / N2) < 1.0e-3)   // silence
                    continue;

                window2.multiplyWithWindowingTable (data.data(), (size_t) N2);
                fft2.performFrequencyOnlyForwardTransform (data.data());

                std::array<double, 12> fc {}, fb {};
                for (int k = 1; k < bins2; ++k)
                {
                    const int note = binNote[(size_t) k];
                    if (note < 0) continue;

                    const double mag = data[(size_t) k];
                    if (isBass[(size_t) k]) fb[(size_t) note] += mag;
                    else                    fc[(size_t) note] += mag;
                }

                // Chaque image compte pareil (les passages forts n'écrasent pas le reste)
                auto addNormalised = [] (std::array<double, 12>& dest, const std::array<double, 12>& src)
                {
                    double mx = 0.0;
                    for (auto v : src) mx = juce::jmax (mx, v);
                    if (mx > 0.0)
                        for (size_t p = 0; p < 12; ++p)
                            dest[p] += src[p] / mx;
                };
                addNormalised (chroma, fc);
                addNormalised (bassChroma, fb);
            }

            // La basse compte aussi dans la gamme générale
            for (size_t p = 0; p < 12; ++p)
                chroma[p] += bassChroma[p];
        }
    }

    // --- 3. Tempo : autocorrélation de la courbe d'attaques ---
    const int numFrames = (int) onset.size();
    const double hopTime = hop / sr;

    {
        // On enlève la moyenne locale pour ne garder que les "coups"
        std::vector<float> env ((size_t) numFrames, 0.0f);
        const int half = 16;
        double running = 0.0;
        int count = 0;
        int lo = 0, hi = -1;

        for (int i = 0; i < numFrames; ++i)
        {
            while (hi < juce::jmin (numFrames - 1, i + half)) { running += onset[(size_t) ++hi]; ++count; }
            while (lo < i - half) { running -= onset[(size_t) lo++]; --count; }
            env[(size_t) i] = juce::jmax (0.0f, onset[(size_t) i] - (float) (running / count));
        }

        const int maxLag = (int) std::ceil (4.0 * 60.0 / (55.0 * hopTime)) + 2;
        if (numFrames > maxLag * 3)
        {
            std::vector<double> ac ((size_t) maxLag + 1, 0.0);
            for (int lag = 1; lag <= maxLag; ++lag)
            {
                if ((lag & 31) == 0 && cancel.load()) return res;

                double sum = 0.0;
                for (int i = 0; i + lag < numFrames; ++i)
                    sum += (double) env[(size_t) i] * env[(size_t) (i + lag)];
                ac[(size_t) lag] = sum / (numFrames - lag);
            }

            auto acAt = [&] (double lag)
            {
                const int i = (int) lag;
                if (i < 1 || i + 1 > maxLag) return 0.0;
                const double t = lag - i;
                return ac[(size_t) i] * (1.0 - t) + ac[(size_t) (i + 1)] * t;
            };

            double bestBpm = 0.0, bestScore = -1.0;
            for (double bpm = 60.0; bpm <= 200.0; bpm += 0.05)
            {
                const double lag = 60.0 / (bpm * hopTime);
                // Préférence douce pour les tempos autour de 120
                const double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0) / 1.0, 2.0));
                // On regarde aussi la mesure (4 temps) : évite les erreurs 3/4 - 4/3
                const double score = (acAt (lag) + 0.5 * acAt (2.0 * lag) + 0.5 * acAt (4.0 * lag)) * prior;

                if (score > bestScore) { bestScore = score; bestBpm = bpm; }
            }

            if (bestBpm > 0.0)
            {
                res.bpm = (double) std::lround (bestBpm);
                if (res.bpm >= 120.0)      res.altBpm = (double) std::lround (bestBpm / 2.0);
                else if (res.bpm <= 95.0)  res.altBpm = (double) std::lround (bestBpm * 2.0);
            }
        }
    }

    // --- 4. Tonalité : comparaison avec les profils de Krumhansl ---
    {
        static const double major[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double minorP[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

        auto correlate = [&] (const double* profile, int tonic)
        {
            double mx = 0.0, my = 0.0;
            for (int i = 0; i < 12; ++i) { mx += chroma[(size_t) ((tonic + i) % 12)]; my += profile[i]; }
            mx /= 12.0; my /= 12.0;

            double num = 0.0, dx = 0.0, dy = 0.0;
            for (int i = 0; i < 12; ++i)
            {
                const double x = chroma[(size_t) ((tonic + i) % 12)] - mx;
                const double y = profile[i] - my;
                num += x * y; dx += x * x; dy += y * y;
            }
            return (dx > 0.0 && dy > 0.0) ? num / std::sqrt (dx * dy) : -1.0;
        };

        struct Cand { int tonic; bool minor; double r; };
        std::vector<Cand> cands;
        for (int t = 0; t < 12; ++t)
        {
            cands.push_back ({ t, false, correlate (major, t) });
            cands.push_back ({ t, true,  correlate (minorP, t) });
        }

        std::sort (cands.begin(), cands.end(), [] (const Cand& a, const Cand& b) { return a.r > b.r; });

        if (cands[0].r > 0.0)
        {
            res.tonic = cands[0].tonic;
            res.minor = cands[0].minor;

            // Majeur / mineur relatif (ex. C / Am) : mêmes notes. On départage avec
            // la basse (l'808 joue le plus souvent la tonique).
            int relTonic = res.minor ? (res.tonic + 3) % 12 : (res.tonic + 9) % 12;

            for (const auto& c : cands)
            {
                if (c.tonic == relTonic && c.minor != res.minor)
                {
                    if (c.r > 0.3
                         && bassChroma[(size_t) c.tonic] > bassChroma[(size_t) res.tonic] * 1.3)
                    {
                        res.tonic = c.tonic;
                        res.minor = c.minor;
                        relTonic = cands[0].tonic;
                    }
                    break;
                }
            }

            for (size_t i = 1; i < cands.size(); ++i)
            {
                const auto& c = cands[i];
                if ((c.tonic == relTonic && c.minor != res.minor)
                     || (c.tonic == res.tonic && c.minor == res.minor))
                    continue;

                if (cands[0].r - c.r < 0.05)
                {
                    res.keyUncertain = true;
                    res.altTonic = c.tonic;
                    res.altMinor = c.minor;
                }
                break;
            }
        }
    }

    res.ok = res.bpm > 0.0 || res.tonic >= 0;
    return res;
}

//==============================================================================
juce::String keyToText (int tonic, bool minor)
{
    if (tonic < 0) return "?";
    return fr8 (notesFr[tonic]) + (minor ? " mineur (" : " majeur (")
           + notesEn[tonic] + (minor ? "m)" : ")");
}

juce::String relativeKeyText (int tonic, bool minor)
{
    if (tonic < 0) return {};
    return minor ? keyToText ((tonic + 3) % 12, false)
                 : keyToText ((tonic + 9) % 12, true);
}

juce::String scaleNotes (int tonic, bool minor)
{
    if (tonic < 0) return {};

    static const int majorSteps[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int minorSteps[7] = { 0, 2, 3, 5, 7, 8, 10 };
    const int* steps = minor ? minorSteps : majorSteps;

    juce::StringArray names;
    for (int i = 0; i < 7; ++i)
        names.add (fr8 (notesFr[(tonic + steps[i]) % 12]));

    return names.joinIntoString ("  ");
}
