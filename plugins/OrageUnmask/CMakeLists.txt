cmake_minimum_required(VERSION 3.22)

project(OrageUnmask VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -----------------------------------------------------------------------------
# JUCE Discovery (compatible with root super-build and standalone build)
# -----------------------------------------------------------------------------
set(JUCE_PATH "C:/JUCE/JUCE" CACHE PATH "Path to local JUCE installation")

if(NOT TARGET juce::juce_audio_utils)
    if(EXISTS "${JUCE_PATH}/CMakeLists.txt")
        message(STATUS "Using local JUCE from: ${JUCE_PATH}")
        add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
    elseif(DEFINED ENV{JUCE_PATH} AND EXISTS "$ENV{JUCE_PATH}/CMakeLists.txt")
        add_subdirectory("$ENV{JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
    else()
        find_package(JUCE CONFIG REQUIRED)
    endif()
endif()

set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

juce_add_plugin(OrageUnmask
    COMPANY_NAME "Orage Audio"
    BUNDLE_ID "com.orage.unmask"
    VERSION "1.0.0"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Orag
    PLUGIN_CODE OrUm
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Orage Unmask"
)

target_sources(OrageUnmask
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/DSP/BiquadFilter.h
        Source/DSP/EnvelopeFollower.h
        Source/DSP/SpectralCarverEngine.h
        Source/UI/OrageUnmaskSpectrum.h
        ../../shared/OrageTheme.h
        ../../shared/OrageLogoFont.h
        ../../shared/OrageUpdateChecker.h
)

target_compile_definitions(OrageUnmask
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(MSVC)
    target_compile_options(OrageUnmask PRIVATE /utf-8 /MP)
endif()

target_link_libraries(OrageUnmask
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

add_executable(OrageUnmaskGuiPreview
    Tests/gui_preview.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_compile_definitions(OrageUnmaskGuiPreview PRIVATE
    JucePlugin_Name="Orage Unmask"
    JucePlugin_Manufacturer="Orage Audio"
    JucePlugin_Version="1.0.0"
    JucePlugin_VersionCode=0x10000
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(MSVC)
    target_compile_options(OrageUnmaskGuiPreview PRIVATE /utf-8)
endif()

target_link_libraries(OrageUnmaskGuiPreview
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
)
