cmake_minimum_required(VERSION 3.20)
project(fluxsynth VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler optimization flags
if(MSVC)
    add_compile_options(/O2 /W4 /permissive- /Zc:preprocessor /MP)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-O3 -Wall -Wextra -pedantic -Wno-unused-parameter)
    if(MINGW)
        add_link_options(-static)
    endif()
endif()

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

file(GLOB_RECURSE FLUXSYNTH_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/parser/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/techmap/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/fanout/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/balancer/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/exporters/*.cpp
)

if(FLUXSYNTH_CORE_SOURCES)
    add_library(fluxsynth_core STATIC ${FLUXSYNTH_CORE_SOURCES})
    target_include_directories(fluxsynth_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/src)

    add_executable(fluxsynth-cli ${CMAKE_CURRENT_SOURCE_DIR}/src/cli/main.cpp)
    target_link_libraries(fluxsynth-cli PRIVATE fluxsynth_core)

    add_executable(test_fluxsynth ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fluxsynth.cpp)
    target_link_libraries(test_fluxsynth PRIVATE fluxsynth_core)
endif()

enable_testing()
if(TARGET test_fluxsynth)
    add_test(NAME FluxSynthTests COMMAND test_fluxsynth)
endif()

message(STATUS "FluxSynth: High-Performance Superconducting Logic Synthesis Engine configured.")
