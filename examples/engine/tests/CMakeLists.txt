# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(GTest 1.14 CONFIG QUIET) # what tests/ found isn't visible here
include(GoogleTest)

add_executable(
    sptengine-tests
    ${PROJECT_SOURCE_DIR}/tests/madeupfile.cpp
    ${PROJECT_SOURCE_DIR}/tests/oraclefile.cpp
    test_enginetree.cpp
)
target_include_directories(sptengine-tests PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_compile_definitions(sptengine-tests PRIVATE LIBSPT_ORACLE_DIR="${PROJECT_SOURCE_DIR}/tests/oracles")
target_link_libraries(sptengine-tests PRIVATE sptengine-core GTest::gtest_main)
libspt_target_checks(sptengine-tests)
gtest_discover_tests(sptengine-tests)
