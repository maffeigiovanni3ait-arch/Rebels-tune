cmake_minimum_required(VERSION 3.22)
project(RebelsTune VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
option(TUNE_BUILD_TESTS "Build the headless DSP test" OFF)
include(FetchContent)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
  add_subdirectory(JUCE)
else()
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.12 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()
set(formats VST3 Standalone)
if(APPLE)
  list(APPEND formats AU)
endif()
juce_add_plugin(RebelsTune
  COMPANY_NAME "Rebels Under Rain"
  BUNDLE_ID com.rebelsunderrain.tune
  PLUGIN_MANUFACTURER_CODE Rbur
  PLUGIN_CODE Rbtu
  FORMATS ${formats}
  PRODUCT_NAME "REBELS Tune"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "Audio input for vocal pitch correction")
juce_add_binary_data(TuneAssets SOURCES Assets/logo.png)
target_sources(RebelsTune PRIVATE Source/TuneProcessor.cpp Source/TuneEditor.cpp)
target_compile_definitions(RebelsTune PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(RebelsTune
  PRIVATE TuneAssets juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(TUNE_BUILD_TESTS)
  juce_add_console_app(TuneTest PRODUCT_NAME "TuneTest")
  target_sources(TuneTest PRIVATE tests/TuneTest.cpp Source/TuneProcessor.cpp Source/TuneEditor.cpp)
  target_include_directories(TuneTest PRIVATE Source)
  target_compile_definitions(TuneTest PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(TuneTest PRIVATE TuneAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
