cmake_minimum_required(VERSION 3.22)
project(DrowzyVCAComp VERSION 0.9.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # sin redistribuibles de VC++
option(DROWZY_BUILD_PLUGIN "Compilar el VST3 (descarga JUCE)" ON)
option(DROWZY_AVX2 "Optimizar para CPU con AVX2 (no arrancara en CPU sin AVX2)" OFF)
if(MSVC)
  add_compile_options(/utf-8)
  if(DROWZY_AVX2)
    add_compile_options(/arch:AVX2)
  endif()
else()
  add_compile_options(-fno-math-errno)
  if(DROWZY_AVX2)
    add_compile_options(-mavx2 -mfma)
  endif()
endif()

enable_testing()
add_executable(dsp_tests Tests/dsp_tests.cpp)
add_test(NAME dsp COMMAND dsp_tests)

if(DROWZY_BUILD_PLUGIN)
  include(FetchContent)
  # 9.0.1 es la version para la que se escribio el parche de automatizacion
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.1 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
  include(cmake/PatchJuce.cmake)

  juce_add_plugin(DrowzyVCAComp
    COMPANY_NAME "Drowzy The Producer"
    PLUGIN_MANUFACTURER_CODE Drwz
    PLUGIN_CODE Dvca
    FORMATS VST3
    PRODUCT_NAME "Drowzy Vintage VCA Comp"
    VST3_CATEGORIES Fx Dynamics
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)
  target_sources(DrowzyVCAComp PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
  target_compile_definitions(DrowzyVCAComp PUBLIC
    DROWZY_SAMPLE_ACCURATE=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(DrowzyVCAComp
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
endif()
