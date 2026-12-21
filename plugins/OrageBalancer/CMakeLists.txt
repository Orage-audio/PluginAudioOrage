cmake_minimum_required(VERSION 3.22)

project(OrageBalancer VERSION 1.1.0 LANGUAGES C CXX)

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

add_library(OrageBalancerDSP STATIC
    Source/LoudnessMeter.h
    Source/LoudnessMeter.cpp
    Source/TruePeakMeter.h
    Source/TruePeakMeter.cpp
    Source/BandAnalyzer.h
    Source/BandAnalyzer.cpp
    Source/StereoAnalyzer.h
    Source/StereoAnalyzer.cpp
    Source/PlateauDetector.h
    Source/PlateauDetector.cpp
    Source/AdaptiveEqEngine.h
    Source/AdaptiveEqEngine.cpp
    Source/TargetSettings.h
    Source/AnalysisSnapshot.h
)

target_include_directories(OrageBalancerDSP PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_link_libraries(OrageBalancerDSP PUBLIC
    juce::juce_core
    juce::juce_dsp
    juce::juce_audio_basics
)

target_compile_definitions(OrageBalancerDSP PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

if(MSVC)
    target_compile_options(OrageBalancerDSP PRIVATE /utf-8 /MP)
endif()

set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

juce_add_plugin(OrageBalancer
    COMPANY_NAME "Orage Audio"
    BUNDLE_ID "com.orage.balancer"
    VERSION "1.1.0"
    PLUGIN_MANUFACTURER_CODE Orag
    PLUGIN_CODE OrBl
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Orage Balancer"
    DESCRIPTION "Analizzatore Master/Mix ITU-R BS.1770 e Bilanciatore Adattivo a 8 bande"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(OrageBalancer PRIVATE
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    ../../shared/OrageTheme.h
    ../../shared/OrageLogoFont.h
    ../../shared/OrageUpdateChecker.h
)

target_include_directories(OrageBalancer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_compile_definitions(OrageBalancer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(MSVC)
    target_compile_options(OrageBalancer PRIVATE /utf-8 /MP)
endif()

target_link_libraries(OrageBalancer
    PRIVATE
        OrageBalancerDSP
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

add_executable(OrageBalancerGuiPreview
    Tests/gui_preview.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_include_directories(OrageBalancerGuiPreview PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_compile_definitions(OrageBalancerGuiPreview PRIVATE
    JucePlugin_Name="Orage Balancer"
    JucePlugin_Manufacturer="Orage Audio"
    JucePlugin_Version="1.1.0"
    JucePlugin_VersionCode=0x10100
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(MSVC)
    target_compile_options(OrageBalancerGuiPreview PRIVATE /utf-8)
endif()

target_link_libraries(OrageBalancerGuiPreview
    PRIVATE
        OrageBalancerDSP
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
)
