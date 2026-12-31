# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Also a project of its own, so that compare.py can measure any commit's library with this benchmark
cmake_minimum_required(VERSION 3.25)

project(sptbenchmark LANGUAGES CXX)

set(SPTBENCHMARK_TESTS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../tests)

if(NOT TARGET libspt::spt)
    set(LIBSPT_SOURCE "" CACHE PATH "The libspt checkout to measure")
    set(CMAKE_CXX_STANDARD 20)
    add_subdirectory(${LIBSPT_SOURCE} libspt)
endif()

add_library(
    sptbenchmark-core
    STATIC
    heapcount.cpp
    instructioncounter.cpp
    measure.cpp
    ${SPTBENCHMARK_TESTS_DIR}/madeupfile.cpp
    ${SPTBENCHMARK_TESTS_DIR}/oraclefile.cpp
)
target_include_directories(sptbenchmark-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${SPTBENCHMARK_TESTS_DIR})
target_compile_definitions(sptbenchmark-core PRIVATE LIBSPT_ORACLE_DIR="${SPTBENCHMARK_TESTS_DIR}/oracles")
target_link_libraries(sptbenchmark-core PUBLIC libspt::spt)

add_executable(sptbenchmark main.cpp)
target_link_libraries(sptbenchmark PRIVATE sptbenchmark-core)

if(NOT PROJECT_IS_TOP_LEVEL)
    libspt_target_checks(sptbenchmark-core)
    libspt_target_checks(sptbenchmark)
    if(LIBSPT_BUILD_TESTS)
        add_subdirectory(tests)
    endif()
endif()
