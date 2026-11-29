#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>
#include "Analysis.h"

// Texte avec accents -> String JUCE
inline juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

class Downloader;
class Searcher;
class Updater;

// Infos sur une nouvelle version du plugin publiée sur GitHub
struct UpdateInfo
{
    bool available = false;
    juce::String latestVersion, pageUrl;
};

struct SearchResult
{
    juce::String id, title, duration, channel;
    juce::String getUrl() const { return "https://www.youtube.com/watch?v=" + id; }
};

class YTSamplerProcessor : public juce::AudioProcessor
{
public:
    YTSamplerProcessor();
    ~YTSamplerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "YT Sampler"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Téléchargement / sampler ---
    void startDownload (const juce::String& url);
    bool isDownloading() const { return downloading.load(); }
    juce::String getStatus() const;

    // --- Recherche YouTube intégrée ---
    void startSearch (const juce::String& query);
    bool isSearching() const { return searching.load(); }
    juce::Array<SearchResult> getSearchResults() const;
    int getSearchVersion() const { return searchVersion.load(); }   // change à chaque nouvelle liste

    bool loadSample (const juce::File& file);   // utilisable depuis n'importe quel thread
    juce::File getCurrentFile() const;

    // --- Analyse BPM / tonalité (lancée automatiquement à chaque son chargé) ---
    bool isAnalysing() const { return analysing.load(); }
    AnalysisResult getAnalysis() const;

    // --- Mises à jour ---
    void checkForUpdatesOnce();                     // appelé à l'ouverture de l'interface
    UpdateInfo getUpdateInfo() const;
    bool isUpdatingTools() const { return updatingTools.load(); }
    static juce::String getVersion() { return YTS_VERSION; }

    // Documents/YT Sampler (contient "Sons" et "tools")
    static juce::File getBaseFolder();

    juce::AudioFormatManager formatManager;
    juce::MidiKeyboardState keyboardState;
    juce::ChangeBroadcaster changes;          // prévient l'interface quand un son est chargé
    std::atomic<float> progress { 0.0f };     // 0..1 pendant le téléchargement

private:
    friend class Downloader;
    friend class Searcher;
    friend class Updater;
    void setStatus (const juce::String& s);

    juce::Synthesiser synth;
    juce::File currentFile;
    juce::String status;
    mutable juce::CriticalSection dataLock;

    std::atomic<bool> downloading { false };
    std::unique_ptr<Downloader> downloader;

    juce::Array<SearchResult> searchResults;
    std::atomic<bool> searching { false };
    std::atomic<int> searchVersion { 0 };
    std::unique_ptr<Searcher> searcher;

    UpdateInfo updateInfo;
    std::atomic<bool> updatingTools { false }, updateCheckStarted { false };
    std::unique_ptr<Updater> updater;

    void analyseAsync (const juce::File& file);
    AnalysisResult analysis;
    std::atomic<bool> analysing { false }, cancelAnalysis { false };
    juce::ThreadPool analysisPool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YTSamplerProcessor)
};
