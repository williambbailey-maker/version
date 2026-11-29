# Pressing Plant: a suite of AU / VST3 plugins sharing one DSP library and one JUCE shell.
#
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
#
# dsp/ is plain C++17 with no dependencies; JUCE supplies only the plugin formats and the window.
# JUCE is fetched at configure time. -DPP_JUCE_DIR=/path/to/JUCE uses a copy on disk,
# -DPP_BUILD_PLUGINS=OFF builds just the DSP tests.
cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

project(PressingPlant VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PP_BUILD_PLUGINS "Build the AU / VST3 plugins (needs JUCE)" ON)
set(PP_JUCE_DIR "" CACHE PATH "A JUCE checkout to use instead of fetching one")

# ---- DSP tests: no JUCE involved ------------------------------------------------------
enable_testing()
add_executable(pp_dsp_tests tests/unit.cpp)
add_test(NAME dsp COMMAND pp_dsp_tests)
add_executable(pp_render tests/render.cpp)

if(NOT PP_BUILD_PLUGINS)
  return()
endif()

if(PP_JUCE_DIR)
  add_subdirectory(${PP_JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
  set(PP_FORMATS AU VST3)
else()
  # Elsewhere the standalone app is only for looking at the window while developing.
  set(PP_FORMATS VST3 Standalone)
endif()

# One manufacturer for the whole suite, so the plugins group together in hosts.
# Plugin codes are permanent once released: see the table in README.md before adding one.
function(pp_plugin target product code folder categories)
  juce_add_plugin(${target}
    PRODUCT_NAME "${product}"
    COMPANY_NAME "Pressing Plant"
    BUNDLE_ID "co.dunwell.pressingplant.${folder}"
    PLUGIN_MANUFACTURER_CODE Prpl
    PLUGIN_CODE ${code}
    FORMATS ${PP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES ${categories}
    AU_MAIN_TYPE kAudioUnitType_Effect)
  target_sources(${target} PRIVATE plugins/${folder}/Plugin.cpp)
  target_compile_definitions(${target} PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0)
  target_link_libraries(${target}
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
endfunction()

pp_plugin(Seesaw    "Seesaw"       Sesw seesaw     "Fx;EQ")
pp_plugin(Iron      "Iron"         Iron iron       "Fx;Dynamics")
# "Valve and Reel" on disk and in host lists: an ampersand breaks JUCE's VST3 packaging step.
pp_plugin(ValveReel "Valve and Reel" Vlrl valve-reel "Fx;Distortion")
pp_plugin(Throw     "Throw"        Thrw throw      "Fx;Delay")
