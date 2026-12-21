cmake_minimum_required(VERSION 3.22)

project(LevelGuard VERSION 1.2.1)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -----------------------------------------------------------------------------
# JUCE Discovery
# -----------------------------------------------------------------------------
set(JUCE_PATH "C:/JUCE/JUCE" CACHE PATH "Path to local JUCE installation")

if(NOT TARGET juce::juce_audio_utils)
    if(EXISTS "${JUCE_PATH}/CMakeLists.txt")
        message(STATUS "Using local JUCE from: ${JUCE_PATH}")
        add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
    else()
        message(STATUS "Local JUCE not found at '${JUCE_PATH}'. Fetching JUCE 7 via Git...")
        include(FetchContent)
        FetchContent_Declare(
            JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 7.0.12
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(JUCE)
    endif()
endif()

juce_add_plugin(LevelGuard
    COMPANY_NAME "Orage Audio"
    BUNDLE_ID "com.orage.levelguard"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Orag
    PLUGIN_CODE LvGd
    FORMATS VST3 Standalone
    PRODUCT_NAME "LevelGuard"
)

target_sources(LevelGuard
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/LevelGuardEngine.h
        Source/OrageTheme.h
        Source/OrageLogoFont.h
)

target_compile_definitions(LevelGuard
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(LevelGuard
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

add_executable(LevelGuardGuiPreview
    Tests/gui_preview.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)
target_compile_definitions(LevelGuardGuiPreview PRIVATE
    JucePlugin_Name="LevelGuard"
    JucePlugin_Manufacturer="Orage Audio"
    JucePlugin_Version="1.0.0"
    JucePlugin_VersionCode=0x10000
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)
target_link_libraries(LevelGuardGuiPreview PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra)
