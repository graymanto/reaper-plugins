cmake_minimum_required(VERSION 3.22)
project(ChordPads VERSION 0.3.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(CHORD_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(CHORD_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(chord_tests Tests/CoreTests.cpp)
add_test(NAME chord_core COMMAND chord_tests)
if(CHORD_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(ChordPads
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.chordpads"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE ChPd
        FORMATS VST3
        PRODUCT_NAME "Chord Pads"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(ChordPads PRIVATE Source/Processor.cpp Source/Host.cpp ../Shared/ProjectKey.cpp ../Shared/ProjectSong.cpp ../Shared/MidiItems.cpp Source/Editor.cpp Source/PadKeys.cpp Source/ChordPanel.cpp ../Shared/SavePrompt.cpp)
    target_include_directories(ChordPads SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(ChordPads PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(ChordPads PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(CHORD_BUILD_SMOKE)
        add_executable(chord_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(chord_plugin_smoke PRIVATE ChordPads)
        target_include_directories(chord_plugin_smoke PRIVATE $<TARGET_PROPERTY:ChordPads,INCLUDE_DIRECTORIES>)
        target_compile_definitions(chord_plugin_smoke PRIVATE $<TARGET_PROPERTY:ChordPads,COMPILE_DEFINITIONS>)
        add_test(NAME chord_plugin COMMAND chord_plugin_smoke)
    endif()
endif()
