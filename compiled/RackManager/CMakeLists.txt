cmake_minimum_required(VERSION 3.22)
project(RackManager VERSION 0.7.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(RACK_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(RACK_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
find_package(Threads REQUIRED)
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(rack_tests Tests/CoreTests.cpp)
target_link_libraries(rack_tests PRIVATE Threads::Threads)
add_test(NAME rack_core COMMAND rack_tests)
if(RACK_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(RackManager
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.rackmanager"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE RkMg
        FORMATS VST3
        PRODUCT_NAME "Rack Manager"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(RackManager PRIVATE Source/Processor.cpp Source/Editor.cpp Source/MacroView.cpp ../Shared/Picker.cpp ../Shared/ReaperChain.cpp ../Shared/SavePrompt.cpp Source/PatternBar.cpp Source/ChainView.cpp Source/ReaperHost.cpp)
    target_include_directories(RackManager SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(RackManager PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(RackManager PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(RACK_BUILD_SMOKE)
        add_executable(rack_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(rack_plugin_smoke PRIVATE RackManager)
        target_include_directories(rack_plugin_smoke PRIVATE $<TARGET_PROPERTY:RackManager,INCLUDE_DIRECTORIES>)
        target_compile_definitions(rack_plugin_smoke PRIVATE $<TARGET_PROPERTY:RackManager,COMPILE_DEFINITIONS>)
        add_test(NAME rack_plugin COMMAND rack_plugin_smoke)
    endif()
endif()
