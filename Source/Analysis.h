#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>

// Résultat de l'analyse d'un son : tempo + tonalité
struct AnalysisResult
{
    bool ok = false;
    double bpm = 0.0;          // tempo principal
    double altBpm = 0.0;       // moitié / double (0 si aucun)
    int tonic = -1;            // 0 = Do ... 11 = Si
    bool minor = false;
    bool keyUncertain = false; // deux tonalités très proches
    int altTonic = -1;         // 2e choix si incertain
    bool altMinor = false;
};

// Analyse les 4 premières minutes du fichier. "cancel" permet d'arrêter en cours.
AnalysisResult analyseAudio (juce::AudioFormatManager& formatManager,
                             const juce::File& file,
                             const std::atomic<bool>& cancel);

juce::String keyToText (int tonic, bool minor);    // "La mineur (Am)"
juce::String scaleNotes (int tonic, bool minor);   // "La  Si  Do  Ré  Mi  Fa  Sol"
juce::String relativeKeyText (int tonic, bool minor); // "Do majeur (C)"
