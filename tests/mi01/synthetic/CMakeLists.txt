cmake_minimum_required(VERSION 3.22)
project(ChoomMI01SyntheticBaseline LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(juce
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.9
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(juce)

add_executable(mi01_synthetic_baseline
  main.cpp
  "${CMAKE_CURRENT_LIST_DIR}/../../../src/analysis/BpmAnalyzer.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/../../../src/engine/TrackData.cpp")
target_include_directories(mi01_synthetic_baseline PRIVATE
  "${CMAKE_CURRENT_LIST_DIR}/../../../src")
target_compile_definitions(mi01_synthetic_baseline PRIVATE
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
  JUCE_STRICT_REFCOUNTEDPOINTER=1)
target_link_libraries(mi01_synthetic_baseline PRIVATE
  juce::juce_audio_utils
  juce::juce_audio_formats
  juce::juce_audio_basics
  juce::juce_dsp
  juce::juce_graphics
  juce::juce_recommended_config_flags)

if(MSVC)
  target_compile_options(mi01_synthetic_baseline PRIVATE /W4 /permissive- /Gy)
  target_link_options(mi01_synthetic_baseline PRIVATE /OPT:REF)
else()
  target_compile_options(mi01_synthetic_baseline PRIVATE -Wall -Wextra -Wpedantic -Werror -Wno-error=maybe-uninitialized -ffunction-sections -fdata-sections)
  target_link_options(mi01_synthetic_baseline PRIVATE -Wl,--gc-sections)
endif()
