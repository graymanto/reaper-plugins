cmake_minimum_required(VERSION 3.22)
project(RhythmPatterns VERSION 0.3.2 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(RHYTHM_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(RHYTHM_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(rhythm_tests Tests/CoreTests.cpp)
add_test(NAME rhythm_core COMMAND rhythm_tests)
if(RHYTHM_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(RhythmPatterns
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.rhythmpatterns"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE RhPt
        FORMATS VST3
        PRODUCT_NAME "Rhythm Patterns"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(RhythmPatterns PRIVATE Source/Processor.cpp ../Shared/ProjectKey.cpp ../Shared/ProjectSong.cpp ../Shared/MidiItems.cpp Source/Editor.cpp Source/PatternGrid.cpp Source/LibraryPanel.cpp ../Shared/SavePrompt.cpp)
    target_include_directories(RhythmPatterns SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(RhythmPatterns PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(RhythmPatterns PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(RHYTHM_BUILD_SMOKE)
        add_executable(rhythm_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(rhythm_plugin_smoke PRIVATE RhythmPatterns)
        target_include_directories(rhythm_plugin_smoke PRIVATE $<TARGET_PROPERTY:RhythmPatterns,INCLUDE_DIRECTORIES>)
        target_compile_definitions(rhythm_plugin_smoke PRIVATE $<TARGET_PROPERTY:RhythmPatterns,COMPILE_DEFINITIONS>)
        add_test(NAME rhythm_plugin COMMAND rhythm_plugin_smoke)
    endif()
endif()
