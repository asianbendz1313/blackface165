cmake_minimum_required(VERSION 3.22)
project(Blackface165 VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

include(FetchContent)
if(DEFINED JUCE_PATH)
    add_subdirectory(${JUCE_PATH} JUCE)
else()
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(BF_FORMATS Standalone AU VST3)
else()
    set(BF_FORMATS Standalone VST3)
endif()

juce_add_plugin(Blackface165
    COMPANY_NAME "Home Workshop"
    PRODUCT_NAME "Blackface 165"
    BUNDLE_ID com.homeworkshop.blackface165
    PLUGIN_MANUFACTURER_CODE Hmwk
    PLUGIN_CODE Bf65
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Blackface 165 needs audio input to hear your guitar."
    COPY_PLUGIN_AFTER_BUILD FALSE
    FORMATS ${BF_FORMATS})

target_sources(Blackface165 PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)

target_compile_definitions(Blackface165 PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Blackface165
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(BF_BUILD_TESTS "Build headless test harness" OFF)
if(BF_BUILD_TESTS)
    juce_add_console_app(PluginTest)
    target_sources(PluginTest PRIVATE test/plugin_test.cpp)
    target_compile_definitions(PluginTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(PluginTest PRIVATE Blackface165 juce::juce_audio_formats juce::juce_recommended_config_flags)
endif()
