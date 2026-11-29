#include "PluginEditor.h"

static const juce::Colour accent (0xffff4d5a);

//==============================================================================
WaveformDrag::WaveformDrag (juce::AudioFormatManager& fm)
    : thumbnail (512, fm, cache)
{
    thumbnail.addChangeListener (this);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

WaveformDrag::~WaveformDrag()
{
    thumbnail.removeChangeListener (this);
}

void WaveformDrag::setFile (const juce::File& f)
{
    if (f == file)
        return;

    file = f;

    if (file.existsAsFile())
        thumbnail.setSource (new juce::FileInputSource (file));
    else
        thumbnail.clear();

    repaint();
}

void WaveformDrag::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();

    g.setColour (juce::Colour (0xff15161c));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

    if (thumbnail.getNumChannels() == 0)
    {
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.setFont (15.0f);
        g.drawFittedText (fr ("Aucun son chargé"), getLocalBounds(), juce::Justification::centred, 1);
        return;
    }

    auto waveArea = getLocalBounds().reduced (10, 26);
    g.setColour (accent);
    thumbnail.drawChannels (g, waveArea, 0.0, thumbnail.getTotalLength(), 1.0f);

    auto info = getLocalBounds().reduced (10, 4);
    g.setFont (13.0f);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.drawFittedText (file.getFileName(), info.removeFromTop (18), juce::Justification::centredLeft, 1);

    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawFittedText (fr ("Attrape la forme d'onde et glisse-la dans la Playlist ou le Channel Rack"),
                      info.removeFromBottom (18), juce::Justification::centredRight, 1);
}

void WaveformDrag::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || ! file.existsAsFile() || e.getDistanceFromDragStart() < 6)
        return;

    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this,
                                                                [this] { dragging = false; });
}

void WaveformDrag::mouseUp (const juce::MouseEvent&)
{
    dragging = false;
}

//==============================================================================
YTSamplerEditor::YTSamplerEditor (YTSamplerProcessor& p)
    : AudioProcessorEditor (&p),
      proc (p),
      waveform (p.formatManager),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);

    // --- Recherche YouTube ---
    searchBox.setTextToShowWhenEmpty (fr ("Rechercher sur YouTube (ex : type beat Ninho)"),
                                      juce::Colours::white.withAlpha (0.35f));
    searchBox.setFont (juce::FontOptions (15.0f));
    searchBox.onReturnKey = [this] { proc.startSearch (searchBox.getText()); };
    addAndMakeVisible (searchBox);

    searchBtn.setButtonText (fr ("Chercher"));
    searchBtn.onClick = [this] { proc.startSearch (searchBox.getText()); };
    addAndMakeVisible (searchBtn);

    resultsList.setModel (this);
    resultsList.setRowHeight (46);
    resultsList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff15161c));
    resultsList.setOutlineThickness (0);
    addAndMakeVisible (resultsList);

    versionLabel.setText ("v" + YTSamplerProcessor::getVersion(), juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (12.0f));
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.35f));
    versionLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (versionLabel);

    updateBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2e9e5b));
    updateBtn.onClick = [this]
    {
        if (updateUrl.startsWith ("https://"))
            juce::URL (updateUrl).launchInDefaultBrowser();
    };
    addChildComponent (updateBtn);

    title.setText ("YT SAMPLER", juce::dontSendNotification);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, accent);
    addAndMakeVisible (title);

    urlBox.setTextToShowWhenEmpty (fr ("Colle le lien de la vidéo ici..."),
                                   juce::Colours::white.withAlpha (0.35f));
    urlBox.setFont (juce::FontOptions (15.0f));
    urlBox.onReturnKey = [this] { startDownload(); };
    addAndMakeVisible (urlBox);

    downloadBtn.setButtonText (fr ("Télécharger"));
    downloadBtn.setColour (juce::TextButton::buttonColourId, accent);
    downloadBtn.onClick = [this] { startDownload(); };
    addAndMakeVisible (downloadBtn);

    progressBar.setPercentageDisplay (false);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, accent);
    addAndMakeVisible (progressBar);

    status.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.75f));
    addAndMakeVisible (status);

    auto setupCard = [this] (juce::Label& t, juce::Label& v, const juce::String& name)
    {
        t.setText (name, juce::dontSendNotification);
        t.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        t.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.5f));
        t.setJustificationType (juce::Justification::centred);
        v.setFont (juce::FontOptions (24.0f, juce::Font::bold));
        v.setColour (juce::Label::textColourId, juce::Colours::white);
        v.setJustificationType (juce::Justification::centred);
        v.setMinimumHorizontalScale (0.6f);
        addAndMakeVisible (t);
        addAndMakeVisible (v);
    };
    setupCard (bpmTitle, bpmValue, "BPM");
    setupCard (keyTitle, keyValue, fr ("TONALITÉ"));

    scaleLabel.setFont (juce::FontOptions (14.0f));
    scaleLabel.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.85f));
    scaleLabel.setJustificationType (juce::Justification::centred);
    scaleLabel.setMinimumHorizontalScale (0.6f);
    addAndMakeVisible (scaleLabel);

    addAndMakeVisible (waveform);

    loadBtn.setButtonText (fr ("Ouvrir un fichier..."));
    loadBtn.onClick = [this] { chooseFile(); };
    addAndMakeVisible (loadBtn);

    folderBtn.setButtonText (fr ("Dossier des sons"));
    folderBtn.onClick = []
    {
        auto dir = YTSamplerProcessor::getBaseFolder().getChildFile ("Sons");
        dir.createDirectory();
        dir.startAsProcess();
    };
    addAndMakeVisible (folderBtn);

    keyboard.setWantsKeyboardFocus (false);
    keyboard.setAvailableRange (36, 96);
    addAndMakeVisible (keyboard);

    proc.changes.addChangeListener (this);
    waveform.setFile (proc.getCurrentFile());

    updateAnalysis();
    setSize (1040, 560);

    proc.checkForUpdatesOnce();
    startTimerHz (15);
}

YTSamplerEditor::~YTSamplerEditor()
{
    proc.changes.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void YTSamplerEditor::startDownload()
{
    proc.startDownload (urlBox.getText());
    timerCallback();
}

void YTSamplerEditor::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> (fr ("Choisis un son"),
                                                   YTSamplerProcessor::getBaseFolder().getChildFile ("Sons"),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.ogg");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f.existsAsFile() && ! proc.loadSample (f))
                                  status.setText (fr ("Impossible de lire ce fichier."), juce::dontSendNotification);
                          });
}

void YTSamplerEditor::timerCallback()
{
    status.setText (proc.getStatus(), juce::dontSendNotification);
    progressValue = (double) proc.progress.load();

    const bool busy = proc.isDownloading();
    downloadBtn.setEnabled (! busy);
    urlBox.setReadOnly (busy);

    searchBtn.setEnabled (! proc.isSearching());

    const auto upd = proc.getUpdateInfo();
    if (upd.available && ! updateBtn.isVisible())
    {
        updateUrl = upd.pageUrl;
        updateBtn.setButtonText (fr ("Nouvelle version ") + upd.latestVersion + fr (" dispo  —  Télécharger"));
        updateBtn.setVisible (true);
    }
    if (proc.getSearchVersion() != shownSearchVersion)
    {
        shownSearchVersion = proc.getSearchVersion();
        results = proc.getSearchResults();
        resultsList.deselectAllRows();
        resultsList.updateContent();
        resultsList.repaint();
        resultsList.scrollToEnsureRowIsOnscreen (0);
    }

    updateAnalysis();
}

void YTSamplerEditor::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, results.size()))
        return;

    const auto& r = results.getReference (row);

    if (selected)
    {
        g.setColour (accent.withAlpha (0.25f));
        g.fillRect (0, 0, width, height);
    }

    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRect (0, height - 1, width, 1);

    auto area = juce::Rectangle<int> (0, 0, width, height).reduced (10, 4);
    auto top = area.removeFromTop (area.getHeight() / 2 + 2);

    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.setColour (juce::Colours::white);
    g.drawFittedText (r.title, top, juce::Justification::bottomLeft, 1, 0.8f);

    g.setFont (juce::FontOptions (12.0f));
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    juce::String info = r.channel;
    if (r.duration.isNotEmpty())
        info << (info.isNotEmpty() ? "  ·  " : "") << r.duration;
    g.drawFittedText (info, area, juce::Justification::topLeft, 1, 0.8f);
}

void YTSamplerEditor::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, results.size()) && ! proc.isDownloading())
        urlBox.setText (results.getReference (row).getUrl(), false);
}

void YTSamplerEditor::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    downloadResult (row);
}

void YTSamplerEditor::downloadResult (int row)
{
    if (! juce::isPositiveAndBelow (row, results.size()) || proc.isDownloading())
        return;

    urlBox.setText (results.getReference (row).getUrl(), false);
    startDownload();
}

void YTSamplerEditor::updateAnalysis()
{
    juce::String bpm = "-", key = "-", scale;

    if (proc.isAnalysing())
    {
        bpm = key = "...";
        scale = fr ("Analyse du son en cours...");
    }
    else
    {
        const auto a = proc.getAnalysis();

        if (a.bpm > 0.0)
        {
            bpm = juce::String ((int) a.bpm);
            if (a.altBpm > 0.0)
                bpm << "  (ou " << (int) a.altBpm << ")";
        }

        if (a.tonic >= 0)
        {
            key = keyToText (a.tonic, a.minor);
            scale = fr ("Notes pour l'autotune :  ") + scaleNotes (a.tonic, a.minor)
                    + fr ("   (même gamme que ") + relativeKeyText (a.tonic, a.minor) + ")";

            if (a.keyUncertain)
                scale << fr ("\nPas sûr à 100 % : essaie aussi ") << keyToText (a.altTonic, a.altMinor);
        }
        else if (proc.getCurrentFile().existsAsFile() && ! a.ok)
        {
            scale = fr ("Analyse impossible sur ce son.");
        }
    }

    bpmValue.setText (bpm, juce::dontSendNotification);
    keyValue.setText (key, juce::dontSendNotification);
    scaleLabel.setText (scale, juce::dontSendNotification);
}

void YTSamplerEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    waveform.setFile (proc.getCurrentFile());
}

void YTSamplerEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1d1f27));

    // Panneau de recherche à gauche
    g.setColour (juce::Colour (0xff181a21));
    g.fillRect (leftPanel);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillRect (leftPanel.getRight(), 0, 1, getHeight());
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("RECHERCHE YOUTUBE", leftPanel.reduced (14).removeFromTop (30),
                juce::Justification::centredLeft);

    for (auto card : { bpmCard, keyCard })
    {
        g.setColour (juce::Colour (0xff15161c));
        g.fillRoundedRectangle (card.toFloat(), 8.0f);
        g.setColour (accent.withAlpha (0.6f));
        g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 8.0f, 1.0f);
    }
}

void YTSamplerEditor::resized()
{
    auto all = getLocalBounds();

    // --- Colonne de gauche : recherche ---
    leftPanel = all.removeFromLeft (380);
    {
        auto l = leftPanel.reduced (14);
        l.removeFromTop (38);   // aligné sous le titre
        auto row = l.removeFromTop (32);
        searchBtn.setBounds (row.removeFromRight (90));
        row.removeFromRight (6);
        searchBox.setBounds (row);
        l.removeFromTop (10);
        resultsList.setBounds (l);
    }

    // --- Colonne de droite : téléchargement, analyse, sampler ---
    auto r = all.reduced (16);

    auto titleRow = r.removeFromTop (30);
    updateBtn.setBounds (titleRow.removeFromRight (300).reduced (0, 2));
    title.setBounds (titleRow.removeFromLeft (150));
    versionLabel.setBounds (titleRow.removeFromLeft (80).withTrimmedTop (6));
    r.removeFromTop (8);

    auto row = r.removeFromTop (32);
    downloadBtn.setBounds (row.removeFromRight (130));
    row.removeFromRight (8);
    urlBox.setBounds (row);

    r.removeFromTop (10);
    progressBar.setBounds (r.removeFromTop (8));
    r.removeFromTop (4);
    status.setBounds (r.removeFromTop (24));

    r.removeFromTop (6);
    auto cards = r.removeFromTop (64);
    bpmCard = cards.removeFromLeft (cards.getWidth() * 2 / 5);
    cards.removeFromLeft (10);
    keyCard = cards;

    for (auto [card, t, v] : { std::tuple (bpmCard, &bpmTitle, &bpmValue),
                               std::tuple (keyCard, &keyTitle, &keyValue) })
    {
        auto inner = card.reduced (8, 4);
        t->setBounds (inner.removeFromTop (18));
        v->setBounds (inner);
    }

    r.removeFromTop (4);
    scaleLabel.setBounds (r.removeFromTop (38));

    keyboard.setBounds (r.removeFromBottom (70));
    r.removeFromBottom (10);

    auto buttons = r.removeFromBottom (28);
    loadBtn.setBounds (buttons.removeFromLeft (170));
    buttons.removeFromLeft (8);
    folderBtn.setBounds (buttons.removeFromLeft (170));

    r.removeFromBottom (10);
    waveform.setBounds (r);
}
