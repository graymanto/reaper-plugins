cmake_minimum_required(VERSION 3.22)
project(EnvelopeFollower VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(ENVELOPE_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(ENVELOPE_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(envelope_tests Tests/CoreTests.cpp)
add_test(NAME envelope_core COMMAND envelope_tests)
if(ENVELOPE_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(EnvelopeFollower
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.envelopefollower"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE EnvF
        FORMATS VST3
        PRODUCT_NAME "Envelope Follower"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(EnvelopeFollower PRIVATE Source/Processor.cpp Source/Editor.cpp Source/LevelView.cpp ../Shared/RangeList.cpp ../Shared/ReaperChain.cpp ../Shared/ReaperLink.cpp ../Shared/Picker.cpp)
    target_include_directories(EnvelopeFollower SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(EnvelopeFollower PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(EnvelopeFollower PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(ENVELOPE_BUILD_SMOKE)
        add_executable(envelope_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(envelope_plugin_smoke PRIVATE EnvelopeFollower)
        target_include_directories(envelope_plugin_smoke PRIVATE $<TARGET_PROPERTY:EnvelopeFollower,INCLUDE_DIRECTORIES>)
        target_compile_definitions(envelope_plugin_smoke PRIVATE $<TARGET_PROPERTY:EnvelopeFollower,COMPILE_DEFINITIONS>)
        add_test(NAME envelope_plugin COMMAND envelope_plugin_smoke)
    endif()
endif()
