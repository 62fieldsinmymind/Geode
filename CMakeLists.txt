cmake_minimum_required(VERSION 3.22)
project(Geode VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
    # Universal binary (Apple Silicon + Intel) unless the caller overrides it.
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()

# Use a local JUCE checkout if given (-DJUCE_DIR=/path/to/JUCE), otherwise download it.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(GEODE_FORMATS VST3 AU)
else()
    set(GEODE_FORMATS VST3)
endif()

option(GEODE_COPY_AFTER_BUILD "Copy the plugin into the system plugin folder after building" OFF)

juce_add_plugin(Geode
    COMPANY_NAME "Geode Audio"
    BUNDLE_ID "com.geodeaudio.geode"
    PLUGIN_MANUFACTURER_CODE Gdau
    PLUGIN_CODE Gde1
    FORMATS ${GEODE_FORMATS}
    PRODUCT_NAME "Geode"
    DESCRIPTION "Chord-tuned harmonic resonator"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Filter
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    COPY_PLUGIN_AFTER_BUILD ${GEODE_COPY_AFTER_BUILD})

target_sources(Geode PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Visualizer.cpp
    Source/PrismView.cpp)

target_include_directories(Geode PRIVATE Source)

target_compile_definitions(Geode PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)

target_link_libraries(Geode
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Offline DSP tests (no JUCE needed): cmake --build build --target geode_dsp_test
add_executable(geode_dsp_test EXCLUDE_FROM_ALL tests/dsp_test.cpp)
target_include_directories(geode_dsp_test PRIVATE Source)
enable_testing()
add_test(NAME geode_dsp_test COMMAND geode_dsp_test)
