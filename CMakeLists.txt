cmake_minimum_required(VERSION 3.22)

# VERSION is the single source of truth for the application and package version.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" CHOOM_VERSION LIMIT_COUNT 1)
string(STRIP "${CHOOM_VERSION}" CHOOM_VERSION)
if(NOT CHOOM_VERSION MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "VERSION must contain a SemVer numeric version (MAJOR.MINOR.PATCH); got '${CHOOM_VERSION}'")
endif()

project(ChoomMixDeck VERSION ${CHOOM_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# JUCE: bundled in extern/JUCE (git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git extern/JUCE)
# or point JUCE_DIR at an existing checkout:  cmake -DJUCE_DIR=C:/dev/JUCE ...
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/JUCE" CACHE PATH "Path to a JUCE source checkout")
if(EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.9 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
endif()

# Optional: ASIO.  Requires the Steinberg ASIO SDK, which is NOT redistributable and is NOT bundled.
# ASIO is untested in this repository; leave OFF unless you have the SDK and a driver to test with.
option(CHOOM_ENABLE_ASIO "Build with JUCE ASIO support (needs ASIO_SDK_DIR)" OFF)
set(ASIO_SDK_DIR "" CACHE PATH "Path to the Steinberg ASIO SDK")

juce_add_gui_app(ChoomMixDeck
    PRODUCT_NAME "CHOOM MIX DECK"
    COMPANY_NAME "CHOOM"
    VERSION ${PROJECT_VERSION}
    ICON_BIG "")

file(GLOB_RECURSE CHOOM_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
# Standalone audit harnesses have their own build targets and must never be globbed
# into the desktop application (they may define independent entry points).
list(FILTER CHOOM_SOURCES EXCLUDE REGEX "/tests/(cross_language|mi01)/")
target_sources(ChoomMixDeck PRIVATE ${CHOOM_SOURCES})
target_include_directories(ChoomMixDeck PRIVATE src)

target_compile_definitions(ChoomMixDeck PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="CHOOM MIX DECK"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
    JUCE_USE_MP3AUDIOFORMAT=1          # built-in MP3 decoder (no OS codec dependency)
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_ALSA=1
    JUCE_JACK=0
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

if(CHOOM_ENABLE_ASIO)
    target_compile_definitions(ChoomMixDeck PRIVATE JUCE_ASIO=1)
    target_include_directories(ChoomMixDeck PRIVATE ${ASIO_SDK_DIR}/common)
endif()

target_link_libraries(ChoomMixDeck
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_audio_devices
        juce::juce_dsp
        juce::juce_gui_basics
        juce::juce_data_structures
    PUBLIC
        juce::juce_recommended_config_flags)

option(CHOOM_LTO "Link-time optimisation (slow to build)" OFF)
if(CHOOM_LTO)
    target_link_libraries(ChoomMixDeck PUBLIC juce::juce_recommended_lto_flags)
endif()

if(MSVC)
    target_compile_options(ChoomMixDeck PRIVATE /W3 /permissive- /we4717)
endif()
