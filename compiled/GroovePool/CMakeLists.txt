cmake_minimum_required(VERSION 3.22)
project(GroovePool VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(GROOVE_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(GROOVE_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(groove_tests Tests/CoreTests.cpp)
add_test(NAME groove_core COMMAND groove_tests)
if(GROOVE_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(GroovePool
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.groovepool"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE GrPl
        FORMATS VST3
        PRODUCT_NAME "Groove Pool"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(GroovePool PRIVATE Source/Processor.cpp Source/Project.cpp Source/Editor.cpp Source/GrooveView.cpp Source/NotePicker.cpp)
    target_include_directories(GroovePool SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(GroovePool PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(GroovePool PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(GROOVE_BUILD_SMOKE)
        add_executable(groove_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(groove_plugin_smoke PRIVATE GroovePool)
        target_include_directories(groove_plugin_smoke PRIVATE $<TARGET_PROPERTY:GroovePool,INCLUDE_DIRECTORIES>)
        target_compile_definitions(groove_plugin_smoke PRIVATE $<TARGET_PROPERTY:GroovePool,COMPILE_DEFINITIONS>)
        add_test(NAME groove_plugin COMMAND groove_plugin_smoke)
    endif()
endif()
