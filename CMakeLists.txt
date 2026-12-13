cmake_minimum_required(VERSION 3.22)
project(BroadcastProcessor VERSION 0.1.0)

# Windows: C-runtime statisch inlinken, zodat de plugin geen losse Visual C++ Redistributable nodig heeft
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(BroadcastProcessor
    COMPANY_NAME "Sander"
    PLUGIN_MANUFACTURER_CODE Sndr
    PLUGIN_CODE Bcp1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Broadcast Processor"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(BroadcastProcessor PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(BroadcastProcessor PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(BroadcastProcessor
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# End-to-end test van de hele plugin (geen host nodig):
#   cmake -B build -DBP_BUILD_TESTS=ON && cmake --build build --target BroadcastProcessorTest
option(BP_BUILD_TESTS "Build the end-to-end processor test" OFF)
if(BP_BUILD_TESTS)
    juce_add_console_app(BroadcastProcessorTest PRODUCT_NAME "BroadcastProcessorTest")
    target_sources(BroadcastProcessorTest PRIVATE
        test/test_processor.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp)
    target_compile_definitions(BroadcastProcessorTest PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(BroadcastProcessorTest PRIVATE
        juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
