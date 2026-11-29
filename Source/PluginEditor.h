#pragma once
#include "PluginProcessor.h"

//==============================================================================
// Affiche la forme d'onde ; on l'attrape à la souris pour la glisser dans FL.
class WaveformDrag : public juce::Component, private juce::ChangeListener
{
public:
    explicit WaveformDrag (juce::AudioFormatManager& fm);
    ~WaveformDrag() override;

    void setFile (const juce::File& f);

    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }

    juce::AudioThumbnailCache cache { 4 };
    juce::AudioThumbnail thumbnail;
    juce::File file;
    bool dragging = false;
};

//==============================================================================
class YTSamplerEditor : public juce::AudioProcessorEditor,
                        private juce::Timer,
                        private juce::ChangeListener,
                        private juce::ListBoxModel
{
public:
    explicit YTSamplerEditor (YTSamplerProcessor&);
    ~YTSamplerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void startDownload();
    void chooseFile();

    // Liste des résultats de recherche
    int getNumRows() override { return results.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override { downloadResult (row); }
    void downloadResult (int row);

    juce::TextEditor searchBox;
    juce::TextButton searchBtn;
    juce::ListBox resultsList;
    juce::Array<SearchResult> results;
    int shownSearchVersion = -1;
    juce::Rectangle<int> leftPanel;

    YTSamplerProcessor& proc;
    juce::LookAndFeel_V4 lnf { juce::LookAndFeel_V4::getMidnightColourScheme() };

    juce::Label title, status;
    juce::Label bpmTitle, bpmValue, keyTitle, keyValue, scaleLabel;
    juce::Label versionLabel;
    juce::TextButton updateBtn;
    juce::String updateUrl;
    juce::Rectangle<int> bpmCard, keyCard;
    void updateAnalysis();
    juce::TextEditor urlBox;
    juce::TextButton downloadBtn, loadBtn, folderBtn;
    double progressValue = 0.0;
    juce::ProgressBar progressBar { progressValue };
    WaveformDrag waveform;
    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (YTSamplerEditor)
};
