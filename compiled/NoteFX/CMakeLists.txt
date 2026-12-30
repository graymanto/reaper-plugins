cmake_minimum_required(VERSION 3.22)
project(NoteFX VERSION 0.2.1 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(NOTE_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(NOTE_BUILD_SMOKE "Build the plugin and editor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
enable_testing()
# The core needs neither JUCE nor REAPER.
add_executable(note_tests Tests/CoreTests.cpp)
add_test(NAME note_core COMMAND note_tests)
if(NOTE_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(NoteFX
        COMPANY_NAME "Grayman"
        BUNDLE_ID "org.grayman.notefx"
        PLUGIN_MANUFACTURER_CODE Grym
        PLUGIN_CODE NtFx
        FORMATS VST3
        PRODUCT_NAME "Note FX"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(NoteFX PRIVATE Source/Processor.cpp ../Shared/ProjectKey.cpp Source/Editor.cpp Source/StepGrid.cpp Source/ModuleView.cpp)
    target_include_directories(NoteFX SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(NoteFX PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(NoteFX PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(NOTE_BUILD_SMOKE)
        add_executable(note_plugin_smoke Tests/PluginSmoke.cpp)
        target_link_libraries(note_plugin_smoke PRIVATE NoteFX)
        target_include_directories(note_plugin_smoke PRIVATE $<TARGET_PROPERTY:NoteFX,INCLUDE_DIRECTORIES>)
        target_compile_definitions(note_plugin_smoke PRIVATE $<TARGET_PROPERTY:NoteFX,COMPILE_DEFINITIONS>)
        add_test(NAME note_plugin COMMAND note_plugin_smoke)
    endif()
endif()
