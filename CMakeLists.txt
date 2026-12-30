cmake_minimum_required(VERSION 3.22)
# These two must come before project(). They let one build run on Apple silicon and Intel Macs, macOS 12 and later.
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Oldest macOS the plugin runs on")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac chips to build for")
project(DinoEQ VERSION 0.4.2 LANGUAGES C CXX)
# The one place the plugin's name is set. The codes and bundle ID below stay the same
# if the name changes, because Logic uses them to find the plugin in saved songs.
set(EQ_NAME "DINO")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(formats VST3 Standalone)
if(APPLE)
  set(formats AU VST3 Standalone)
  enable_language(OBJC OBJCXX)
endif()

juce_add_plugin(DinoEQ
  COMPANY_NAME "Lighthouse Soundz"
  BUNDLE_ID "com.elijahtenta.dinoeq"
  PLUGIN_MANUFACTURER_CODE Eltn
  PLUGIN_CODE Dino
  FORMATS ${formats}
  PRODUCT_NAME "${EQ_NAME}"
  DESCRIPTION "Six band dynamic EQ"
  AU_MAIN_TYPE kAudioUnitType_Effect
  VST3_CATEGORIES Fx EQ Dynamics
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  COPY_PLUGIN_AFTER_BUILD ${APPLE})

juce_add_binary_data(DinoEQAssets SOURCES
  Assets/background.jpg Assets/keys-lit.jpg Assets/top-keys-lit.jpg Assets/ribs.jpg Assets/Oswald-Medium.ttf)

target_sources(DinoEQ PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(DinoEQ PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DinoEQ
  PRIVATE DinoEQAssets juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(DINOEQ_TESTS "Build the offline tests" OFF)
if(DINOEQ_TESTS)
  add_executable(EngineTests Tests/EngineTests.cpp)
  juce_add_console_app(PluginTests PRODUCT_NAME "PluginTests")
  target_sources(PluginTests PRIVATE Tests/PluginTests.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
  target_compile_definitions(PluginTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1 JucePlugin_Name="${EQ_NAME}")
  target_link_libraries(PluginTests PRIVATE DinoEQAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
