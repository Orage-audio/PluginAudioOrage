cmake_minimum_required(VERSION 3.22)

project(OrageCorda VERSION 1.0.0)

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

juce_add_plugin(OrageCorda
    COMPANY_NAME "Orage Audio"
    BUNDLE_ID "com.orage.corda"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Orag
    PLUGIN_CODE OrCd
    FORMATS VST3 Standalone
    PRODUCT_NAME "Orage Corda"
)

target_sources(OrageCorda
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/GuitarChannelEngine.h
        Source/GuitarWarpEngine.h
        ../../shared/OrageTheme.h
        ../../shared/OrageLogoFont.h
        ../../shared/OrageUpdateChecker.h
)

target_compile_definitions(OrageCorda
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(OrageCorda
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

add_executable(OrageCordaGuiPreview
    Tests/gui_preview.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

target_compile_definitions(OrageCordaGuiPreview PRIVATE
    JucePlugin_Name="Orage Corda"
    JucePlugin_Manufacturer="Orage Audio"
    JucePlugin_Version="1.0.0"
    JucePlugin_VersionCode=0x10000
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(OrageCordaGuiPreview
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
)
