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
    madeupfile.cpp
    oraclefile.cpp
    sampletree.cpp
    shippedfiles.cpp
    test_billboards.cpp
    test_boundary.cpp
    test_canopyshadow.cpp
    test_charactershadow.cpp
    test_curvetable.cpp
    test_distantbillboards.cpp
    test_distanttrees.cpp
    test_example.cpp
    test_growth.cpp
    test_growthtrace.cpp
    test_growtree.cpp
    test_inplay.cpp
    test_lamps.cpp
    test_leafmesh.cpp
    test_lodchoice.cpp
    test_lodsort.cpp
    test_madeupfile.cpp
    test_obstacles.cpp
    test_randomgenerator.cpp
    test_readblocks.cpp
    test_readcurve.cpp
    test_readheader.cpp
    test_referencerotation.cpp
    test_shippedfiles.cpp
    test_skyrimleafsway.cpp
    test_startingvalues.cpp
    test_sunlight.cpp
    test_threads.cpp
    test_treelighting.cpp
    test_trunkcollision.cpp
    test_version.cpp
    test_wind.cpp
    test_winddriver.cpp
)
target_compile_definitions(
    spt-tests
    PRIVATE LIBSPT_ORACLE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/oracles" LIBSPT_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
)
# MSVC warns about std::getenv
target_compile_definitions(spt-tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
target_link_libraries(spt-tests PRIVATE libspt::spt libspt_exact_arithmetic GTest::gtest_main)
libspt_target_checks(spt-tests)
gtest_discover_tests(spt-tests)

if(LIBSPT_INSTALL)
    set(LIBSPT_TEST_PREFIX ${CMAKE_CURRENT_BINARY_DIR}/installed)
    add_test(
        NAME Package.Installs
        COMMAND ${CMAKE_COMMAND} --install ${PROJECT_BINARY_DIR} --config $<CONFIG> --prefix ${LIBSPT_TEST_PREFIX}
    )
    if(CMAKE_CROSSCOMPILING)
        set(LIBSPT_CROSS_OPTIONS
            -DCMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}
            -DCMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}
            "-DCMAKE_EXE_LINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}"
        )
    endif()
    if(CMAKE_GENERATOR_PLATFORM)
        list(APPEND LIBSPT_GENERATOR_OPTIONS --build-generator-platform ${CMAKE_GENERATOR_PLATFORM})
    endif()
    if(CMAKE_GENERATOR_TOOLSET)
        list(APPEND LIBSPT_GENERATOR_OPTIONS --build-generator-toolset ${CMAKE_GENERATOR_TOOLSET})
    endif()
    add_test(
        NAME Package.IsFoundAndLinks
        COMMAND
            ${CMAKE_CTEST_COMMAND} --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/package
            ${CMAKE_CURRENT_BINARY_DIR}/package --build-generator ${CMAKE_GENERATOR} ${LIBSPT_GENERATOR_OPTIONS}
            --build-config $<CONFIG> --build-options -DCMAKE_BUILD_TYPE=$<CONFIG>
            -DCMAKE_PREFIX_PATH=${LIBSPT_TEST_PREFIX} -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS} -DLIBSPT_VERSION=${PROJECT_VERSION} ${LIBSPT_CROSS_OPTIONS}
            --test-command ${CMAKE_CROSSCOMPILING_EMULATOR} ./package${CMAKE_EXECUTABLE_SUFFIX}
    )
    set_tests_properties(Package.Installs PROPERTIES FIXTURES_SETUP InstalledPackage)
    set_tests_properties(Package.IsFoundAndLinks PROPERTIES FIXTURES_REQUIRED InstalledPackage)
endif()
