cmake_minimum_required(VERSION 3.22)
# Version du plugin (GitHub la remplace automatiquement lors d'une Release)
if(NOT DEFINED YTS_BUILD_VERSION OR YTS_BUILD_VERSION STREQUAL "")
    set(YTS_BUILD_VERSION 1.1.0)
endif()
project(YTSampler VERSION ${YTS_BUILD_VERSION})
message(STATUS "YT Sampler version ${PROJECT_VERSION}")

# Dépôt GitHub où sont publiées les nouvelles versions (pseudo/nom-du-depot)
set(YTS_UPDATE_REPO "Texgur/YTSampler" CACHE STRING "Depot GitHub pour les mises a jour")
# Un ancien dossier build peut avoir gardé l'ancienne valeur : on la remplace
if(YTS_UPDATE_REPO STREQUAL "TON-PSEUDO/YTSampler" OR YTS_UPDATE_REPO STREQUAL "")
    set(YTS_UPDATE_REPO "Texgur/YTSampler" CACHE STRING "Depot GitHub pour les mises a jour" FORCE)
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(YTSampler
    COMPANY_NAME "Texgur"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    PLUGIN_MANUFACTURER_CODE Txgr
    PLUGIN_CODE Ytsp
    FORMATS VST3 Standalone
    PRODUCT_NAME "YT Sampler"
)

target_sources(YTSampler PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Analysis.cpp
)

target_compile_definitions(YTSampler PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    YTS_VERSION="${PROJECT_VERSION}"
    YTS_UPDATE_REPO="${YTS_UPDATE_REPO}"
)

# Les accents dans le code source sont en UTF-8
target_compile_options(YTSampler PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(YTSampler
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
