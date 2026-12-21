cmake_minimum_required(VERSION 3.22)

project(Vox2D VERSION 1.4.1)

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
        message(FATAL_ERROR "Local JUCE not found at '${JUCE_PATH}'.")
    endif()
endif()

juce_add_plugin(Vox2D
    COMPANY_NAME "Orage Audio"
    BUNDLE_ID "com.orage.vox2d"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Orag
    PLUGIN_CODE Vx2D
    FORMATS VST3 Standalone
    PRODUCT_NAME "Vox2D"
)

target_sources(Vox2D
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/Vox2DEngine.h
        Source/VocalAlignEngine.h
        Source/OrageTheme.h
        Source/OrageLogoFont.h
)

target_compile_definitions(Vox2D
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(Vox2D
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

add_executable(Vox2DGuiPreview
    Tests/gui_preview.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)
target_compile_definitions(Vox2DGuiPreview PRIVATE
    JucePlugin_Name="Vox2D"
    JucePlugin_Manufacturer="Orage Audio"
    JucePlugin_Version="1.0.0"
    JucePlugin_VersionCode=0x10000
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)
target_link_libraries(Vox2DGuiPreview PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra)
