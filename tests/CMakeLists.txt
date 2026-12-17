# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(GTest 1.14 CONFIG QUIET)
if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
        URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
        DOWNLOAD_EXTRACT_TIMESTAMP ON
        SYSTEM
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()
include(GoogleTest)

add_executable(
    spt-tests
    digest.cpp
    oraclefile.cpp
    sampletree.cpp
    shippedfiles.cpp
    test_curvetable.cpp
    test_distanttrees.cpp
    test_example.cpp
    test_growth.cpp
    test_growthtrace.cpp
    test_growtree.cpp
    test_inplay.cpp
    test_randomgenerator.cpp
    test_readblocks.cpp
    test_readcurve.cpp
    test_readheader.cpp
    test_shippedfiles.cpp
    test_version.cpp
)
target_compile_definitions(spt-tests PRIVATE LIBSPT_ORACLE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/oracles")
target_link_libraries(spt-tests PRIVATE libspt::spt GTest::gtest_main)
libspt_target_checks(spt-tests)
gtest_discover_tests(spt-tests)
