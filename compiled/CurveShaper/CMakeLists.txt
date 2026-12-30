cmake_minimum_required(VERSION 3.22)
project(CurveShaper VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(CS_BUILD_PLUGIN "Build the JUCE VST3" ON)
option(CS_BUILD_SMOKE "Build optional GUI/processor smoke test" OFF)
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout (optional)")
find_package(Threads REQUIRED)
add_executable(curve_tests Tests/CoreTests.cpp)
target_link_libraries(curve_tests PRIVATE Threads::Threads)
enable_testing()
add_test(NAME curve_core COMMAND curve_tests)
if(CS_BUILD_PLUGIN)
    if(JUCE_DIR)
        add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.8 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
    juce_add_plugin(CurveShaper
        COMPANY_NAME "CurveShaper"
        BUNDLE_ID "org.curveshaper.plugin"
        PLUGIN_MANUFACTURER_CODE CvSh
        PLUGIN_CODE Cv01
        FORMATS VST3
        PRODUCT_NAME "CurveShaper"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(CurveShaper PRIVATE Source/Processor.cpp Source/Editor.cpp Source/Graph.cpp Source/Distant.cpp
        ../Shared/RangeList.cpp ../Shared/ReaperChain.cpp ../Shared/ReaperLink.cpp ../Shared/Picker.cpp)
    target_include_directories(CurveShaper SYSTEM PRIVATE
        "${JUCE_MODULES_DIR}/juce_audio_processors/format_types/VST3_SDK"
        "${JUCE_MODULES_DIR}/../examples/Plugins/extern")
    target_compile_definitions(CurveShaper PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(CurveShaper PRIVATE juce::juce_audio_processors
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    if(CS_BUILD_SMOKE)
        add_executable(curve_processor_smoke Tests/ProcessorSmoke.cpp)
        target_link_libraries(curve_processor_smoke PRIVATE CurveShaper)
        target_include_directories(curve_processor_smoke PRIVATE $<TARGET_PROPERTY:CurveShaper,INCLUDE_DIRECTORIES>)
        target_compile_definitions(curve_processor_smoke PRIVATE $<TARGET_PROPERTY:CurveShaper,COMPILE_DEFINITIONS>)
    endif()
endif()
