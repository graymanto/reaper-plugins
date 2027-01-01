cmake_minimum_required(VERSION 3.22)
project(MidiWriter VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(WRITER_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(WRITER_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(writer_tests Tests/CoreTests.cpp)
add_test(NAME writer_core COMMAND writer_tests)
if(WRITER_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(MidiWriter
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.midiwriter"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE MdWr
        FORMATS VST3
        PRODUCT_NAME "MIDI Writer"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(MidiWriter PRIVATE Source/Processor.cpp Source/WriterLink.cpp Source/Editor.cpp ../Shared/ReaperChain.cpp)
    target_include_directories(MidiWriter SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(MidiWriter PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(MidiWriter PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(WRITER_BUILD_SMOKE)
        add_executable(writer_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(writer_plugin_smoke PRIVATE MidiWriter)
        target_include_directories(writer_plugin_smoke PRIVATE $<TARGET_PROPERTY:MidiWriter,INCLUDE_DIRECTORIES>)
        target_compile_definitions(writer_plugin_smoke PRIVATE $<TARGET_PROPERTY:MidiWriter,COMPILE_DEFINITIONS>)
        add_test(NAME writer_plugin COMMAND writer_plugin_smoke)
    endif()
endif()
