cmake_minimum_required(VERSION 3.22)

project(OrageAudioStudioBundle VERSION 2.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(JUCE_PATH "C:/JUCE/JUCE" CACHE PATH "Path to local JUCE installation")
if(EXISTS "${JUCE_PATH}/CMakeLists.txt")
    add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
elseif(DEFINED ENV{JUCE_PATH} AND EXISTS "$ENV{JUCE_PATH}/CMakeLists.txt")
    add_subdirectory("$ENV{JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    find_package(JUCE CONFIG REQUIRED)
endif()

add_subdirectory(plugins/Vox2D)
add_subdirectory(plugins/PulseForge)
add_subdirectory(plugins/DrumForge)
add_subdirectory(plugins/LevelGuard)
add_subdirectory(plugins/LittleCosm)
add_subdirectory(plugins/OrageCorda)
add_subdirectory(plugins/OrageUnmask)
add_subdirectory(plugins/OrageBalancer)
