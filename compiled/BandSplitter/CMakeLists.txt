cmake_minimum_required(VERSION 3.22)
project(BandSplitter VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(BANDS_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(BANDS_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(bands_tests Tests/CoreTests.cpp)
add_test(NAME bands_core COMMAND bands_tests)
if(BANDS_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(BandSplitter
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.bandsplitter"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE BndS
        FORMATS VST3
        PRODUCT_NAME "Band Splitter"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(BandSplitter PRIVATE Source/Processor.cpp Source/Editor.cpp Source/BandView.cpp)
    target_include_directories(BandSplitter SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(BandSplitter PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(BandSplitter PRIVATE juce::juce_audio_processors juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(BANDS_BUILD_SMOKE)
        add_executable(bands_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(bands_plugin_smoke PRIVATE BandSplitter)
        target_include_directories(bands_plugin_smoke PRIVATE $<TARGET_PROPERTY:BandSplitter,INCLUDE_DIRECTORIES>)
        target_compile_definitions(bands_plugin_smoke PRIVATE $<TARGET_PROPERTY:BandSplitter,COMPILE_DEFINITIONS>)
        add_test(NAME bands_plugin COMMAND bands_plugin_smoke)
    endif()
endif()
