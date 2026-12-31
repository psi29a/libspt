# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(GTest 1.14 CONFIG QUIET) # what tests/ found isn't visible here
include(GoogleTest)

add_executable(sptbenchmark-tests test_heapuse.cpp)
target_link_libraries(sptbenchmark-tests PRIVATE sptbenchmark-core GTest::gtest_main)
libspt_target_checks(sptbenchmark-tests)
gtest_discover_tests(sptbenchmark-tests)
