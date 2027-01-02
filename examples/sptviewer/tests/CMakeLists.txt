# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(GTest 1.14 CONFIG QUIET) # what tests/ found isn't visible here
include(GoogleTest)

add_library(
    sptviewer-testtrees
    STATIC
    ${PROJECT_SOURCE_DIR}/tests/madeupfile.cpp
    ${PROJECT_SOURCE_DIR}/tests/oraclefile.cpp
    ${PROJECT_SOURCE_DIR}/tests/sampletree.cpp
)
target_include_directories(sptviewer-testtrees PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_compile_definitions(sptviewer-testtrees PRIVATE LIBSPT_ORACLE_DIR="${PROJECT_SOURCE_DIR}/tests/oracles")
target_link_libraries(sptviewer-testtrees PUBLIC libspt::spt)

add_executable(
    sptviewer-tests
    test_canopyground.cpp
    test_capsulecage.cpp
    test_ddsreader.cpp
    test_distanttreescene.cpp
    test_files.cpp
    test_meshtext.cpp
    test_nifwriter.cpp
    test_options.cpp
    test_orbitcamera.cpp
    test_pngwriter.cpp
    test_texturefolder.cpp
    test_treenif.cpp
    test_treescene.cpp
    test_viewer.cpp
)
target_link_libraries(sptviewer-tests PRIVATE sptviewer-core sptviewer-testtrees GTest::gtest_main)
libspt_target_checks(sptviewer-tests)
gtest_discover_tests(sptviewer-tests)

if(LIBSPT_VIEWER_OSG AND LIBSPT_VIEWER_VSG)
    add_executable(sptviewer-comparison test_comparison.cpp)
    target_link_libraries(
        sptviewer-comparison
        PRIVATE sptviewer-core sptviewer-osg sptviewer-vsg sptviewer-testtrees GTest::gtest_main
    )
    libspt_target_checks(sptviewer-comparison)
    gtest_discover_tests(sptviewer-comparison)
endif()
