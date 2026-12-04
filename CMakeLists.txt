cmake_minimum_required(VERSION 3.22)

project(Lyrical VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()

option(LYRICAL_BUILD_PLUGIN "Build the JUCE plugin (VST3 / AU / Standalone)" ON)
option(LYRICAL_BUILD_TESTS  "Build the engine tests and offline renderer" ON)
set(LYRICAL_JUCE_PATH "" CACHE PATH "Path to a local JUCE checkout (otherwise fetched)")

#--- DSP engine (no dependencies) ---------------------------------------------
add_library(lyrical_dsp STATIC dsp/src/Engine.cpp dsp/src/TouchRouter.cpp)
target_include_directories(lyrical_dsp PUBLIC dsp/include)
set_target_properties(lyrical_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(lyrical_dsp PRIVATE /W4 /fp:fast)
else()
    target_compile_options(lyrical_dsp PRIVATE -Wall -Wextra -O3 -ffast-math -fno-finite-math-only)
endif()

if(LYRICAL_BUILD_TESTS)
    enable_testing()
    add_executable(lyrical_render tools/render.cpp)
    target_link_libraries(lyrical_render PRIVATE lyrical_dsp)

    add_executable(lyrical_tests tests/engine_tests.cpp)
    target_link_libraries(lyrical_tests PRIVATE lyrical_dsp)
    add_test(NAME engine COMMAND lyrical_tests)

    add_executable(lyrical_touch_tests tests/touch_tests.cpp)
    target_link_libraries(lyrical_touch_tests PRIVATE lyrical_dsp)
    add_test(NAME touch COMMAND lyrical_touch_tests)
endif()

#--- Plugin -------------------------------------------------------------------
if(LYRICAL_BUILD_PLUGIN)
    if(LYRICAL_JUCE_PATH)
        add_subdirectory(${LYRICAL_JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 8.0.9
            GIT_SHALLOW ON)
        FetchContent_MakeAvailable(JUCE)
    endif()
    add_subdirectory(plugin)
endif()
