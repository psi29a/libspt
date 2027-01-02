# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(GTest 1.14 CONFIG QUIET) # what tests/ found isn't visible here
include(GoogleTest)

add_executable(
    sptbridge-tests
    ${PROJECT_SOURCE_DIR}/tests/madeupfile.cpp
    ${PROJECT_SOURCE_DIR}/tests/oraclefile.cpp
    ${PROJECT_SOURCE_DIR}/tests/shippedfiles.cpp
    comparison.cpp
    test_sptbridge.cpp
)
target_include_directories(sptbridge-tests PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_compile_definitions(sptbridge-tests PRIVATE LIBSPT_ORACLE_DIR="${PROJECT_SOURCE_DIR}/tests/oracles")
# MSVC warns about std::getenv
target_compile_definitions(sptbridge-tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
target_link_libraries(sptbridge-tests PRIVATE spt-bridge libspt::spt GTest::gtest_main)
libspt_target_checks(sptbridge-tests)
if(MINGW AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_sources(sptbridge-tests PRIVATE test_dll.cpp)
    target_compile_options(sptbridge-tests PRIVATE -msse2)
    # Windows looks for a DLL next to the program
    set_target_properties(
        sptbridge-tests
        PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<TARGET_PROPERTY:spt-bridge,RUNTIME_OUTPUT_DIRECTORY>
    )
endif()
gtest_discover_tests(sptbridge-tests)
