cmake_minimum_required(VERSION 3.22)
project(ModHub VERSION 2.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(HUB_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(HUB_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
find_package(Threads REQUIRED)
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(hub_tests Tests/CoreTests.cpp)
target_link_libraries(hub_tests PRIVATE Threads::Threads)
add_test(NAME hub_core COMMAND hub_tests)
if(HUB_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(ModHub
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.modhub"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE MdHb
        FORMATS VST3
        PRODUCT_NAME "ModHub"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(ModHub PRIVATE Source/Processor.cpp Source/Editor.cpp Source/ShapeView.cpp Source/SignalView.cpp Source/GateView.cpp Source/RouteView.cpp Source/RackView.cpp ../Shared/RangeList.cpp ../Shared/ReaperChain.cpp ../Shared/ReaperLink.cpp ../Shared/Picker.cpp)
    target_include_directories(ModHub SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(ModHub PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(ModHub PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(HUB_BUILD_SMOKE)
        add_executable(hub_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(hub_plugin_smoke PRIVATE ModHub)
        target_include_directories(hub_plugin_smoke PRIVATE $<TARGET_PROPERTY:ModHub,INCLUDE_DIRECTORIES>)
        target_compile_definitions(hub_plugin_smoke PRIVATE $<TARGET_PROPERTY:ModHub,COMPILE_DEFINITIONS>)
        add_test(NAME hub_plugin COMMAND hub_plugin_smoke)
    endif()
endif()
