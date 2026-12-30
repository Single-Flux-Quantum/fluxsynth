cmake_minimum_required(VERSION 3.20)
project(fluxsynth VERSION 2.0.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/O2 /W4 /permissive- /Zc:preprocessor /MP)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-O3 -Wall -Wextra -pedantic -Wno-unused-parameter)
endif()

set(FLUXSYNTH_CORE_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core/circuit_graph.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/parser/verilog_parser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/parser/yosys_json_reader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/techmap/pdk.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/balancer/exact_retimer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/balancer/timing_legalizer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/exporters/spice_exporter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/exporters/verilog_exporter.cpp
)

add_library(fluxsynth_core STATIC ${FLUXSYNTH_CORE_SOURCES})
target_include_directories(fluxsynth_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

add_executable(fluxsynth-cli ${CMAKE_CURRENT_SOURCE_DIR}/src/cli/main.cpp)
target_link_libraries(fluxsynth-cli PRIVATE fluxsynth_core)

add_executable(test_fluxsynth ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_fluxsynth.cpp)
target_link_libraries(test_fluxsynth PRIVATE fluxsynth_core)

enable_testing()
add_test(NAME FluxSynthTests COMMAND test_fluxsynth)

message(STATUS "FluxSynth v2.0: Exact Network-Flow Retiming & Dual-Constraint SFQ Legalizer configured.")
