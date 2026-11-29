# Loop Lab Booster: the web app's track effect as an AU / VST3 plugin.
#
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
#
# The DSP in dsp/ is plain C++ with no dependencies. JUCE supplies only the
# plugin formats and the window. JUCE is fetched at configure time; pass
# -DLOOPLAB_JUCE_DIR=/path/to/JUCE to use a copy already on disk, or
# -DLOOPLAB_BUILD_PLUGIN=OFF to build just the DSP tests.
cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

project(LoopLabBooster VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(LOOPLAB_BUILD_PLUGIN "Build the AU / VST3 plugin (needs JUCE)" ON)
set(LOOPLAB_JUCE_DIR "" CACHE PATH "A JUCE checkout to use instead of fetching one")

# ---- DSP tests: no JUCE involved ------------------------------------------
enable_testing()
add_executable(looplab_dsp_tests tests/unit.cpp)
add_test(NAME dsp COMMAND looplab_dsp_tests)
add_executable(looplab_render tests/render.cpp)

if(NOT LOOPLAB_BUILD_PLUGIN)
  return()
endif()

# ---- the plugin -------------------------------------------------------------
if(LOOPLAB_JUCE_DIR)
  add_subdirectory(${LOOPLAB_JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
  set(LOOPLAB_FORMATS AU VST3)
else()
  # Elsewhere the standalone app is only for looking at the window while developing.
  set(LOOPLAB_FORMATS VST3 Standalone)
endif()

juce_add_plugin(LoopLabBooster
  PRODUCT_NAME "Loop Lab Booster"
  COMPANY_NAME "Loop Lab"
  BUNDLE_ID "co.dunwell.looplab.booster"
  PLUGIN_MANUFACTURER_CODE Lplb
  PLUGIN_CODE Lbst
  FORMATS ${LOOPLAB_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Fx Dynamics
  AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(LoopLabBooster PRIVATE src/PluginProcessor.cpp src/PluginEditor.cpp)
target_include_directories(LoopLabBooster PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(LoopLabBooster PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_REPORT_APP_USAGE=0)

target_link_libraries(LoopLabBooster
  PRIVATE juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
