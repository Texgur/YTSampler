#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// Cherche un outil (yt-dlp, ffmpeg) : d'abord dans Documents/YT Sampler/tools,
// puis dans les dossiers d'installation classiques.
static juce::File findTool (const juce::String& baseName)
{
   #if JUCE_WINDOWS
    const auto exe = baseName + ".exe";
   #else
    const auto exe = baseName;
   #endif

    juce::Array<juce::File> candidates;
    candidates.add (YTSamplerProcessor::getBaseFolder().getChildFile ("tools").getChildFile (exe));
   #if JUCE_MAC
    candidates.add (juce::File ("/opt/homebrew/bin/" + exe));
    candidates.add (juce::File ("/usr/local/bin/" + exe));
   #elif JUCE_LINUX
    candidates.add (juce::File ("/usr/bin/" + exe));
    candidates.add (juce::File ("/usr/local/bin/" + exe));
   #endif

    for (auto& f : candidates)
        if (f.existsAsFile())
            return f;

    return {};
}

//==============================================================================
// Thread qui lance yt-dlp, suit la progression et charge le WAV à la fin.
class Downloader : public juce::Thread
{
public:
    Downloader (YTSamplerProcessor& p, const juce::String& u)
        : juce::Thread ("YT Sampler download"), owner (p), url (u) {}

    ~Downloader() override
    {
        signalThreadShouldExit();
        proc.kill();
        stopThread (5000);
    }

    void run() override
    {
        auto file = download();

        if (file.existsAsFile())
        {
            owner.setStatus (fr ("Chargement du son..."));

            if (owner.loadSample (file))
                owner.setStatus (fr ("Prêt : ") + file.getFileName()
                                 + fr ("  —  glisse la forme d'onde dans FL"));
            else
                owner.setStatus (fr ("Téléchargé, mais impossible de lire le fichier."));
        }

        owner.progress = file.existsAsFile() ? 1.0f : 0.0f;
        owner.downloading = false;
        owner.changes.sendChangeMessage();
    }

private:
    juce::File download()
    {
        auto outDir = YTSamplerProcessor::getBaseFolder().getChildFile ("Sons");
        auto toolsDir = YTSamplerProcessor::getBaseFolder().getChildFile ("tools");
        outDir.createDirectory();
        toolsDir.createDirectory();

        const auto ytdlp  = findTool ("yt-dlp");
        const auto ffmpeg = findTool ("ffmpeg");

        juce::StringArray args;
        args.add (ytdlp.existsAsFile() ? ytdlp.getFullPathName() : juce::String ("yt-dlp"));
        args.add ("--no-playlist");
        args.add ("-x");
        args.add ("--audio-format");      args.add ("wav");
        args.add ("--restrict-filenames");
        args.add ("--no-mtime");
        args.add ("--force-overwrites");
        args.add ("--encoding");          args.add ("utf-8");
        args.add ("--newline");
        args.add ("--progress");
        args.add ("--no-simulate");
        args.add ("--print");             args.add ("after_move:filepath");
        args.add ("-P");                  args.add (outDir.getFullPathName());
        args.add ("-o");                  args.add ("%(title).80s_[%(id)s].%(ext)s");

        if (ffmpeg.existsAsFile())
        {
            args.add ("--ffmpeg-location");
            args.add (ffmpeg.getParentDirectory().getFullPathName());
        }

        args.add ("--");
        args.add (url);

        const auto startTime = juce::Time::getCurrentTime() - juce::RelativeTime::seconds (2.0);

        if (! proc.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            owner.setStatus (fr ("yt-dlp introuvable. Mets yt-dlp dans : ") + toolsDir.getFullPathName());
            return {};
        }

        if (threadShouldExit()) { proc.kill(); return {}; }

        owner.setStatus (fr ("Téléchargement..."));

        std::string pending;
        char buffer[256];

        for (;;)
        {
            const int n = proc.readProcessOutput (buffer, (int) sizeof (buffer));

            if (threadShouldExit()) { proc.kill(); return {}; }

            if (n <= 0)
            {
                if (! proc.isRunning())
                    break;

                wait (20);
                continue;
            }

            pending.append (buffer, (size_t) n);

            for (auto pos = pending.find_first_of ("\r\n"); pos != std::string::npos;
                 pos = pending.find_first_of ("\r\n"))
            {
                handleLine (juce::String::fromUTF8 (pending.data(), (int) pos));
                pending.erase (0, pos + 1);
            }
        }

        if (! pending.empty())
            handleLine (juce::String::fromUTF8 (pending.data(), (int) pending.size()));

        const auto exitCode = proc.getExitCode();

        juce::File result (resultPath.isNotEmpty() && juce::File::isAbsolutePath (resultPath)
                               ? juce::File (resultPath) : juce::File());

        // Plan B : le .wav le plus récent du dossier
        if (! result.existsAsFile() && exitCode == 0)
        {
            for (auto& f : outDir.findChildFiles (juce::File::findFiles, false, "*.wav"))
                if (f.getLastModificationTime() >= startTime
                     && (! result.existsAsFile()
                          || f.getLastModificationTime() > result.getLastModificationTime()))
                    result = f;
        }

        if (result.existsAsFile())
            return result;

        if (lastError.isNotEmpty())
            owner.setStatus (lastError.substring (0, 160));
        else if (! ffmpeg.existsAsFile())
            owner.setStatus (fr ("Échec : ffmpeg manquant ? Mets ffmpeg dans : ") + toolsDir.getFullPathName());
        else
            owner.setStatus (fr ("Échec du téléchargement (code ") + juce::String (exitCode) + ")");

        return {};
    }

    void handleLine (juce::String line)
    {
        line = line.trim();
        if (line.isEmpty())
            return;

        if (line.startsWith ("[download]") && line.containsChar ('%'))
        {
            auto pct = line.fromFirstOccurrenceOf ("]", false, false)
                           .upToFirstOccurrenceOf ("%", false, false).trim();

            if (pct.containsOnly ("0123456789."))
            {
                owner.progress = juce::jlimit (0.0f, 1.0f, pct.getFloatValue() / 100.0f);
                owner.setStatus (fr ("Téléchargement : ") + pct + " %");
            }
        }
        else if (line.startsWith ("[ExtractAudio]"))
        {
            owner.setStatus (fr ("Conversion en WAV..."));
        }
        else if (line.startsWith ("ERROR"))
        {
            lastError = line;
        }
        else if (juce::File::isAbsolutePath (line) && line.endsWithIgnoreCase (".wav"))
        {
            resultPath = line;
            owner.setStatus (fr ("Conversion terminée"));
        }
    }

    YTSamplerProcessor& owner;
    const juce::String url;
    juce::ChildProcess proc;
    juce::String resultPath, lastError;
};

//==============================================================================
// Recherche YouTube via yt-dlp ("ytsearch20:mots clés"), sans rien télécharger.
class Searcher : public juce::Thread
{
public:
    Searcher (YTSamplerProcessor& p, const juce::String& q)
        : juce::Thread ("YT Sampler search"), owner (p), query (q) {}

    ~Searcher() override
    {
        signalThreadShouldExit();
        proc.kill();
        stopThread (5000);
    }

    void run() override
    {
        juce::Array<SearchResult> results;
        const auto ytdlp = findTool ("yt-dlp");

        juce::StringArray args;
        args.add (ytdlp.existsAsFile() ? ytdlp.getFullPathName() : juce::String ("yt-dlp"));
        args.add ("--flat-playlist");
        args.add ("--no-warnings");
        args.add ("--encoding");  args.add ("utf-8");
        args.add ("--print");     // Séparateur sans espace ni tabulation : sous Windows, ils couperaient l'argument
        args.add ("%(id)s|~|%(title)s|~|%(duration_string)s|~|%(channel)s");
        args.add ("--");
        args.add ("ytsearch20:" + query);

        if (! proc.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            finish (results, fr ("yt-dlp introuvable. Mets yt-dlp dans : ")
                             + YTSamplerProcessor::getBaseFolder().getChildFile ("tools").getFullPathName());
            return;
        }

        if (threadShouldExit()) { proc.kill(); return; }

        // Une recherche renvoie peu de texte : on lit tout d'un coup
        juce::MemoryOutputStream out;
        char buffer[4096];
        for (;;)
        {
            const int n = proc.readProcessOutput (buffer, (int) sizeof (buffer));
            if (threadShouldExit()) { proc.kill(); return; }
            if (n <= 0) { if (! proc.isRunning()) break; wait (20); continue; }
            out.write (buffer, (size_t) n);
        }

        juce::StringArray lines;
        lines.addLines (juce::String::fromUTF8 ((const char*) out.getData(), (int) out.getDataSize()));

        juce::String lastError;

        for (auto& line : lines)
        {
            if (line.startsWith ("ERROR"))
                lastError = line;

            juce::StringArray parts;
            for (auto rest = line; rest.isNotEmpty();)
            {
                const int sep = rest.indexOf ("|~|");
                parts.add (sep < 0 ? rest : rest.substring (0, sep));
                rest = sep < 0 ? juce::String() : rest.substring (sep + 3);
            }
            if (parts.size() < 2 || parts[0].trim().isEmpty() || parts[0].containsChar (' '))
                continue;

            SearchResult r;
            r.id = parts[0].trim();
            r.title = parts[1].trim();
            r.duration = parts.size() > 2 && parts[2] != "NA" ? parts[2].trim() : juce::String();
            r.channel  = parts.size() > 3 && parts[3] != "NA" ? parts[3].trim() : juce::String();
            results.add (r);
        }

        finish (results, results.isEmpty() ? (lastError.isNotEmpty() ? lastError.substring (0, 160)
                                                                  : fr ("Aucun résultat (ou yt-dlp à mettre à jour)."))
                                           : juce::String (results.size()) + fr (" résultats  —  double-clique pour télécharger"));
    }

private:
    void finish (const juce::Array<SearchResult>& results, const juce::String& message)
    {
        {
            const juce::ScopedLock sl (owner.dataLock);
            owner.searchResults = results;
        }
        if (! owner.isDownloading())
            owner.setStatus (message);
        owner.searching = false;
        ++owner.searchVersion;
    }

    YTSamplerProcessor& owner;
    const juce::String query;
    juce::ChildProcess proc;
};

//==============================================================================
// Mises à jour, en arrière-plan à l'ouverture du plugin :
//  1. yt-dlp se met à jour tout seul (une fois par jour maximum)
//  2. on regarde sur GitHub si une nouvelle version du plugin est sortie
static bool isNewerVersion (const juce::String& latest, const juce::String& current)
{
    auto parse = [] (juce::String v)
    {
        v = v.trim();
        if (v.startsWithIgnoreCase ("v"))
            v = v.substring (1);

        juce::StringArray parts;
        parts.addTokens (v.upToFirstOccurrenceOf ("-", false, false), ".", {});

        juce::Array<int> nums;
        for (auto& p : parts)
            nums.add (p.getIntValue());
        while (nums.size() < 3)
            nums.add (0);
        return nums;
    };

    const auto a = parse (latest), b = parse (current);
    for (int i = 0; i < juce::jmax (a.size(), b.size()); ++i)
    {
        const int x = a[i], y = b[i];
        if (x != y)
            return x > y;
    }
    return false;
}

class Updater : public juce::Thread
{
public:
    explicit Updater (YTSamplerProcessor& p) : juce::Thread ("YT Sampler updates"), owner (p) {}

    ~Updater() override
    {
        signalThreadShouldExit();
        stopThread (8000);
    }

    void run() override
    {
        updateYtDlp();

        if (! threadShouldExit())
            checkPluginVersion();
    }

private:
    void updateYtDlp()
    {
        // Seulement pour le yt-dlp.exe rangé dans notre dossier "tools"
        auto toolsDir = YTSamplerProcessor::getBaseFolder().getChildFile ("tools");
       #if JUCE_WINDOWS
        auto ytdlp = toolsDir.getChildFile ("yt-dlp.exe");
       #else
        auto ytdlp = toolsDir.getChildFile ("yt-dlp");
       #endif
        if (! ytdlp.existsAsFile())
            return;

        // Une fois par jour maximum
        auto stamp = toolsDir.getChildFile ("derniere-maj-yt-dlp.txt");
        const auto now = juce::Time::getCurrentTime();
        if (stamp.existsAsFile()
             && now - juce::Time (stamp.loadFileAsString().trim().getLargeIntValue()) < juce::RelativeTime::days (1.0))
            return;

        // Une seule mise à jour à la fois, même avec plusieurs YT Sampler ouverts
        static std::atomic<bool> busy { false };
        if (busy.exchange (true))
            return;

        // On bloque les nouveaux téléchargements, puis on attend la fin de celui en cours
        // (le .exe ne peut pas être remplacé pendant qu'il tourne)
        owner.updatingTools = true;
        while (owner.isDownloading() && ! threadShouldExit())
            wait (500);

        if (threadShouldExit()) { owner.updatingTools = false; busy = false; return; }

        owner.setStatus (fr ("Vérification des mises à jour de yt-dlp..."));

        juce::ChildProcess proc;
        juce::String output;
        if (proc.start (juce::StringArray { ytdlp.getFullPathName(), "-U" },
                        juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            juce::MemoryOutputStream out;
            char buffer[1024];
            for (;;)
            {
                const int n = proc.readProcessOutput (buffer, (int) sizeof (buffer));
                if (threadShouldExit()) { proc.kill(); break; }
                if (n <= 0) { if (! proc.isRunning()) break; wait (50); continue; }
                out.write (buffer, (size_t) n);
            }
            output = juce::String::fromUTF8 ((const char*) out.getData(), (int) out.getDataSize());
        }

        owner.updatingTools = false;
        busy = false;

        stamp.replaceWithText (juce::String (now.toMilliseconds()));

        const auto updatedLine = juce::StringArray::fromLines (output).joinIntoString (" ");
        if (updatedLine.containsIgnoreCase ("Updated yt-dlp to"))
        {
            auto version = updatedLine.fromFirstOccurrenceOf ("Updated yt-dlp to", false, true)
                                      .trim().upToFirstOccurrenceOf (" ", false, false);
            owner.setStatus (fr ("yt-dlp mis à jour (") + version + fr (")  —  colle un lien ou fais une recherche"));
        }
        else if (! owner.isDownloading() && ! owner.isSearching())
        {
            owner.setStatus (fr ("Colle un lien et clique sur Télécharger"));
        }
    }

    void checkPluginVersion()
    {
        const juce::String repo (YTS_UPDATE_REPO);
        if (repo.isEmpty() || repo.startsWith ("TON-PSEUDO"))
            return;   // dépôt pas encore configuré

        juce::URL url ("https://api.github.com/repos/" + repo + "/releases/latest");

        auto options = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                           .withConnectionTimeoutMs (6000)
                           .withExtraHeaders ("User-Agent: YTSampler\r\nAccept: application/vnd.github+json");

        auto stream = url.createInputStream (options);
        if (stream == nullptr || threadShouldExit())
            return;

        auto json = juce::JSON::parse (stream->readEntireStreamAsString());
        const auto tag = json.getProperty ("tag_name", {}).toString();
        const auto page = json.getProperty ("html_url", {}).toString();

        if (tag.isEmpty() || ! isNewerVersion (tag, YTSamplerProcessor::getVersion()))
            return;

        const juce::ScopedLock sl (owner.dataLock);
        owner.updateInfo.available = true;
        owner.updateInfo.latestVersion = tag.startsWithIgnoreCase ("v") ? tag.substring (1) : tag;
        owner.updateInfo.pageUrl = page.startsWith ("https://") ? page
                                                                : "https://github.com/" + repo + "/releases/latest";
    }

    YTSamplerProcessor& owner;
};

//==============================================================================
YTSamplerProcessor::YTSamplerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    formatManager.registerBasicFormats();

    for (int i = 0; i < 16; ++i)
        synth.addVoice (new juce::SamplerVoice());

    status = fr ("Colle un lien et clique sur Télécharger");
}

YTSamplerProcessor::~YTSamplerProcessor()
{
    updater.reset();
    searcher.reset();
    downloader.reset();
    cancelAnalysis = true;
    analysisPool.removeAllJobs (true, 5000);
}

juce::File YTSamplerProcessor::getBaseFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("YT Sampler");
}

void YTSamplerProcessor::prepareToPlay (double sampleRate, int)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
    keyboardState.reset();
}

bool YTSamplerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void YTSamplerProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    synth.renderNextBlock (buffer, midi, 0, buffer.getNumSamples());
}

//==============================================================================
void YTSamplerProcessor::startDownload (const juce::String& url)
{
    const auto u = url.trim();

    if (u.isEmpty() || downloading.load())
        return;

    if (updatingTools.load())
    {
        setStatus (fr ("yt-dlp est en train de se mettre à jour, réessaie dans quelques secondes."));
        return;
    }

    if (! (u.startsWithIgnoreCase ("https://") || u.startsWithIgnoreCase ("http://")))
    {
        setStatus (fr ("Lien invalide : il doit commencer par https://"));
        return;
    }

    downloader.reset();          // l'ancien thread est déjà terminé
    downloading = true;
    progress = 0.0f;
    setStatus (fr ("Démarrage..."));

    downloader = std::make_unique<Downloader> (*this, u);
    downloader->startThread();
}

void YTSamplerProcessor::checkForUpdatesOnce()
{
    if (updateCheckStarted.exchange (true))
        return;

    updater = std::make_unique<Updater> (*this);
    updater->startThread (juce::Thread::Priority::low);
}

UpdateInfo YTSamplerProcessor::getUpdateInfo() const
{
    const juce::ScopedLock sl (dataLock);
    return updateInfo;
}

void YTSamplerProcessor::startSearch (const juce::String& query)
{
    const auto q = query.trim();
    if (q.isEmpty())
        return;

    if (updatingTools.load())
    {
        setStatus (fr ("yt-dlp est en train de se mettre à jour, réessaie dans quelques secondes."));
        return;
    }

    searcher.reset();   // annule une recherche en cours
    searching = true;
    if (! isDownloading())
        setStatus (fr ("Recherche de \"") + q + "\"...");

    searcher = std::make_unique<Searcher> (*this, q);
    searcher->startThread();
}

juce::Array<SearchResult> YTSamplerProcessor::getSearchResults() const
{
    const juce::ScopedLock sl (dataLock);
    return searchResults;
}

bool YTSamplerProcessor::loadSample (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));

    if (reader == nullptr)
        return false;

    juce::BigInteger allNotes;
    allNotes.setRange (0, 128, true);

    // Note C5 (60) = vitesse normale. Limité à 10 minutes de son.
    auto* sound = new juce::SamplerSound ("sample", *reader, allNotes, 60, 0.005, 0.05, 600.0);

    synth.clearSounds();
    synth.addSound (sound);

    {
        const juce::ScopedLock sl (dataLock);
        currentFile = file;
    }

    changes.sendChangeMessage();
    analyseAsync (file);
    return true;
}

void YTSamplerProcessor::analyseAsync (const juce::File& file)
{
    // On arrête une éventuelle analyse précédente
    cancelAnalysis = true;
    analysisPool.removeAllJobs (true, 3000);
    cancelAnalysis = false;

    {
        const juce::ScopedLock sl (dataLock);
        analysis = {};
    }
    analysing = true;

    analysisPool.addJob ([this, file]
    {
        auto result = analyseAudio (formatManager, file, cancelAnalysis);

        if (cancelAnalysis.load())
            return;

        {
            const juce::ScopedLock sl (dataLock);
            analysis = result;
        }
        analysing = false;
        changes.sendChangeMessage();
    });
}

AnalysisResult YTSamplerProcessor::getAnalysis() const
{
    const juce::ScopedLock sl (dataLock);
    return analysis;
}

juce::File YTSamplerProcessor::getCurrentFile() const
{
    const juce::ScopedLock sl (dataLock);
    return currentFile;
}

juce::String YTSamplerProcessor::getStatus() const
{
    const juce::ScopedLock sl (dataLock);
    return status;
}

void YTSamplerProcessor::setStatus (const juce::String& s)
{
    const juce::ScopedLock sl (dataLock);
    status = s;
}

//==============================================================================
// Le projet FL se souvient du dernier son chargé
void YTSamplerProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("YTSampler");
    state.setProperty ("file", getCurrentFile().getFullPathName(), nullptr);

    juce::MemoryOutputStream mos (destData, false);
    state.writeToStream (mos);
}

void YTSamplerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto state = juce::ValueTree::readFromData (data, (size_t) sizeInBytes);

    if (! state.isValid())
        return;

    const auto path = state.getProperty ("file").toString();

    if (path.isNotEmpty() && juce::File::isAbsolutePath (path))
    {
        juce::File f (path);
        if (f.existsAsFile() && loadSample (f))
            setStatus (fr ("Son rechargé : ") + f.getFileName());
    }
}

juce::AudioProcessorEditor* YTSamplerProcessor::createEditor()
{
    return new YTSamplerEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new YTSamplerProcessor();
}
