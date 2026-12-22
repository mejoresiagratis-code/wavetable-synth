cmake_minimum_required(VERSION 3.22)
project(WavetableSynth VERSION 0.4.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(WavetableSynth
    COMPANY_NAME "Wavetable Synth Project"
    BUNDLE_ID com.wavetablesynthproject.wavetablesynth
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Wvsy
    PLUGIN_CODE Wts1
    FORMATS VST3
    PRODUCT_NAME "Wavetable Synth")

target_sources(WavetableSynth PRIVATE
    Source/Controls.cpp
    Source/Controls.h
    Source/Effects.h
    Source/FactoryPresets.cpp
    Source/FactoryPresets.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/PluginProcessor.cpp
    Source/PresetBrowser.cpp
    Source/PresetBrowser.h
    Source/PresetLibrary.cpp
    Source/PresetLibrary.h
    Source/PluginProcessor.h
    Source/Look.cpp
    Source/Look.h
    Source/OtherPages.cpp
    Source/Pages.h
    Source/PatternPage.cpp
    Source/PatternPlayer.h
    Source/SoundPage.cpp
    Source/WavetablePage.cpp
    Source/SynthEngine.h
    Source/UserWavetable.h
    Source/WavetableBank.h
    Source/WavetableFiles.cpp
    Source/WavetableFiles.h)

# Letra Archivo, con licencia abierta (Assets/Archivo-OFL.txt)
juce_add_binary_data(Assets SOURCES
    Assets/Archivo-Logo.ttf
    Assets/Archivo-Medium.ttf
    Assets/Archivo-SemiBold.ttf)

target_compile_definitions(WavetableSynth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(WavetableSynth
    PRIVATE
        Assets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Pruebas automáticas (ctest)
enable_testing()

add_executable(EngineTests Tests/EngineTests.cpp)
add_test(NAME EngineTests COMMAND EngineTests)

add_executable(PatternTests Tests/PatternTests.cpp)
add_test(NAME PatternTests COMMAND PatternTests)

add_executable(EffectsTests Tests/EffectsTests.cpp)
add_test(NAME EffectsTests COMMAND EffectsTests)

juce_add_console_app(PluginTests)
target_sources(PluginTests PRIVATE Tests/PluginTests.cpp Tests/UiTests.cpp)
target_include_directories(PluginTests PRIVATE
    $<TARGET_PROPERTY:WavetableSynth,INCLUDE_DIRECTORIES>)
target_compile_definitions(PluginTests PRIVATE
    $<TARGET_PROPERTY:WavetableSynth,COMPILE_DEFINITIONS>)
target_link_libraries(PluginTests PRIVATE WavetableSynth)
add_test(NAME PluginTests COMMAND PluginTests)
