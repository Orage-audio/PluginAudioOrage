cmake_minimum_required(VERSION 3.22)

project(PLF_Little_Cosm VERSION 1.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# -----------------------------------------------------------------------------
# JUCE Discovery: Use local path if found, otherwise clone automatically via Git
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

# -----------------------------------------------------------------------------
# Plugin Target Definition
# -----------------------------------------------------------------------------
set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

juce_add_plugin(PLF_Little_Cosm
    COMPANY_NAME "Orage Audio"
    BUNDLE_ID "com.orage.littlecosm"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Orag
    PLUGIN_CODE PlfC
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "PLF Little Cosm"
)

# -----------------------------------------------------------------------------
# Source Files
# -----------------------------------------------------------------------------
target_sources(PLF_Little_Cosm
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/ChromaEngine.h
        Source/PresetManager.h
)

# -----------------------------------------------------------------------------
# Compile Definitions & Optimizations
# -----------------------------------------------------------------------------
target_compile_definitions(PLF_Little_Cosm
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

if(MSVC)
    target_compile_options(PLF_Little_Cosm PRIVATE /utf-8 /MP)
endif()

# -----------------------------------------------------------------------------
# Linking JUCE Modules
# -----------------------------------------------------------------------------
target_link_libraries(PLF_Little_Cosm
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
