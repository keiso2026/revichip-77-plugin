cmake_minimum_required(VERSION 3.22)

# Minimum macOS version: 10.13 (High Sierra) on Intel.
# The arm64 (Apple Silicon) slice automatically gets 11.0 as its minimum,
# because no Apple Silicon Mac runs an older macOS.
# This must be set before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(ReviChip77 VERSION 1.1.0)

# ---------------------------------------------------------------------------
# JUCE (fetched automatically by CMake; no need to install it manually)
# ---------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.10
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Plugin target
#   Formats: VST3 + AU (macOS) + Standalone
#   Instrument (synth): IS_SYNTH TRUE, NEEDS_MIDI_INPUT TRUE
#   Vendor: keiso (lowercase). Manufacturer code Keis / plugin code RCH7
#   are identifiers; do not change.
# ---------------------------------------------------------------------------
juce_add_plugin(ReviChip77
    COMPANY_NAME            "keiso"
    COMPANY_COPYRIGHT       "Copyright (c) 2026 keiso"
    BUNDLE_ID               "com.keiso.revichip77"
    PLUGIN_MANUFACTURER_CODE Keis
    PLUGIN_CODE             RCH7
    FORMATS                 VST3 AU Standalone
    PRODUCT_NAME            "ReviChip 77"
    DESCRIPTION             "Monophonic gated / one-shot effects synthesizer modelling the SN76477 complex sound generator chip (VCO, SLF oscillator, shift-register noise, logic mixer, envelope / one-shot)"
    IS_SYNTH                TRUE
    NEEDS_MIDI_INPUT        TRUE
    NEEDS_MIDI_OUTPUT       FALSE
    IS_MIDI_EFFECT          FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES         Instrument Synth
    AU_MAIN_TYPE            kAudioUnitType_MusicDevice
)

juce_generate_juce_header(ReviChip77)

target_sources(ReviChip77
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/ParameterSnapshot.h
        Source/ChipDSP.h
)

target_compile_definitions(ReviChip77
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(ReviChip77
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# Headless DSP test harness (Test/TestMain.cpp)
# ---------------------------------------------------------------------------
option(REVICHIP77_BUILD_TESTS "Build the ReviChip 77 DSP test harness" OFF)
if(REVICHIP77_BUILD_TESTS)
    juce_add_console_app(ReviChip77Test PRODUCT_NAME "ReviChip77Test" VERSION 1.1.0)
    juce_generate_juce_header(ReviChip77Test)
    target_sources(ReviChip77Test PRIVATE
        Test/TestMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/ParameterSnapshot.h
        Source/ChipDSP.h)
    target_compile_definitions(ReviChip77Test PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="ReviChip 77"
        JucePlugin_Desc="SN76477 complex sound generator model"
        JucePlugin_Manufacturer="keiso"
        JucePlugin_ManufacturerCode=0x4b656973
        JucePlugin_PluginCode=0x52434837
        JucePlugin_VersionString="1.1.0")
    target_link_libraries(ReviChip77Test PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

    juce_add_console_app(ReviChip77Snapshot PRODUCT_NAME "ReviChip77Snapshot" VERSION 1.1.0)
    juce_generate_juce_header(ReviChip77Snapshot)
    target_sources(ReviChip77Snapshot PRIVATE
        Test/SnapshotMain.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/ParameterSnapshot.h
        Source/ChipDSP.h)
    target_compile_definitions(ReviChip77Snapshot PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="ReviChip 77"
        JucePlugin_Desc="SN76477 complex sound generator model"
        JucePlugin_Manufacturer="keiso"
        JucePlugin_ManufacturerCode=0x4b656973
        JucePlugin_PluginCode=0x52434837
        JucePlugin_VersionString="1.1.0")
    target_link_libraries(ReviChip77Snapshot PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_basics
        PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
