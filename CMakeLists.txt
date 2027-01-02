# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(libspt VERSION 0.5.0 DESCRIPTION "Read SpeedTree 4 .spt files and grow trees from them" LANGUAGES CXX)

option(LIBSPT_BUILD_TESTS "Build libspt's tests" ${PROJECT_IS_TOP_LEVEL})
option(LIBSPT_INSTALL "Add libspt to the install target" ${PROJECT_IS_TOP_LEVEL})
option(LIBSPT_ENGINE_EXAMPLE "Build the example of how an engine uses libspt" ${PROJECT_IS_TOP_LEVEL})
option(LIBSPT_BRIDGE "Build the bridge for a plugin that puts libspt's trees into Oblivion" ${PROJECT_IS_TOP_LEVEL})
option(LIBSPT_BENCHMARK "Build the benchmark" ${PROJECT_IS_TOP_LEVEL})
option(LIBSPT_BUILD_FUZZER "Build the fuzzers (Clang only)" OFF)
option(LIBSPT_VIEWER_CORE "Build the example viewer's shared code and its tests, without a renderer" OFF)
option(LIBSPT_VIEWER_OSG "Build the example viewer with its OpenSceneGraph renderer (downloads osgos)" OFF)
option(LIBSPT_VIEWER_VSG "Build the example viewer with its VulkanSceneGraph renderer (downloads VSG)" OFF)
option(LIBSPT_CLANG_TIDY "Run clang-tidy on every source while building" OFF)
option(LIBSPT_WERROR "Treat compiler warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(LIBSPT_CLANG_TIDY)
    # Pinned here and nowhere else, since versions disagree. In the cache for tools/preflight.py
    set(LIBSPT_CLANG_TIDY_COMMAND uvx --from clang-tidy==22.1.8 clang-tidy CACHE INTERNAL "")
    execute_process(COMMAND ${LIBSPT_CLANG_TIDY_COMMAND} --version OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
endif()

# clang-tidy runs on libspt's own targets only, not on fetched dependencies
function(libspt_target_checks target)
    target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:libspt_warnings>)
    if(LIBSPT_CLANG_TIDY)
        set_target_properties(${target} PROPERTIES CXX_CLANG_TIDY "${LIBSPT_CLANG_TIDY_COMMAND}")
    endif()
endfunction()

add_library(libspt_warnings INTERFACE)
target_compile_options(
    libspt_warnings
    INTERFACE
        $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wsign-conversion
        -Wshadow>
        $<$<CXX_COMPILER_ID:MSVC>:/W4
        /permissive->
        $<$<AND:$<BOOL:${LIBSPT_WERROR}>,$<CXX_COMPILER_ID:GNU,Clang,AppleClang>>:-Werror>
        $<$<AND:$<BOOL:${LIBSPT_WERROR}>,$<CXX_COMPILER_ID:MSVC>>:/WX>
)

# Growth matches the games bit for bit, which a fused multiply-add would break,
# and so would the x87, which 32-bit builds use otherwise
add_library(libspt_exact_arithmetic INTERFACE)
target_compile_options(libspt_exact_arithmetic INTERFACE $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-ffp-contract=off>)
if(CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(i.86|x86|x86_64|AMD64)$")
    target_compile_options(
        libspt_exact_arithmetic
        INTERFACE $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-msse2 -mfpmath=sse>
    )
endif()

configure_file(cmake/version.hpp.in ${PROJECT_BINARY_DIR}/include/spt/version.hpp @ONLY)

add_library(
    spt
    src/billboards.cpp
    src/blocks.cpp
    src/bounds.cpp
    src/branchgeometry.cpp
    src/bytereader.cpp
    src/curvetable.cpp
    src/curvetext.cpp
    src/fields.cpp
    src/flareshape.cpp
    src/fronds.cpp
    src/games/canopyshadow.cpp
    src/games/charactershadow.cpp
    src/games/distantbillboards.cpp
    src/games/distanttrees.cpp
    src/games/gamesetup.cpp
    src/games/lamps.cpp
    src/games/leafmesh.cpp
    src/games/physicsshapes.cpp
    src/games/referencerotation.cpp
    src/games/skyrimdistanttrees.cpp
    src/games/skyrimleafsway.cpp
    src/games/sunlight.cpp
    src/games/textures.cpp
    src/games/treelighting.cpp
    src/games/trunkcollision.cpp
    src/games/winddriver.cpp
    src/growth.cpp
    src/growtree.cpp
    src/header.cpp
    src/largeangle.cpp
    src/leaflighting.cpp
    src/leafmaps.cpp
    src/levelvalues.cpp
    src/lodchoice.cpp
    src/lods.cpp
    src/lodsort.cpp
    src/obstacles.cpp
    src/randomgenerator.cpp
    src/readtree.cpp
    src/seed.cpp
    src/wind.cpp
)
add_library(libspt::spt ALIAS spt)
set_target_properties(
    spt
    PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
)
target_include_directories(
    spt
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_compile_features(spt PUBLIC cxx_std_20)
libspt_target_checks(spt)
target_link_libraries(spt PRIVATE $<BUILD_INTERFACE:libspt_exact_arithmetic>)

if(LIBSPT_INSTALL)
    include(CMakePackageConfigHelpers)
    include(GNUInstallDirs)
    set(LIBSPT_PACKAGE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/libspt)
    write_basic_package_version_file(${PROJECT_BINARY_DIR}/libspt-config-version.cmake COMPATIBILITY SameMinorVersion)
    install(TARGETS spt EXPORT libspt)
    install(
        DIRECTORY include/spt ${PROJECT_BINARY_DIR}/include/spt
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING
        PATTERN "*.hpp"
    )
    install(FILES ${PROJECT_BINARY_DIR}/libspt-config-version.cmake DESTINATION ${LIBSPT_PACKAGE_DIR})
    install(EXPORT libspt FILE libspt-config.cmake NAMESPACE libspt:: DESTINATION ${LIBSPT_PACKAGE_DIR})
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR})

    foreach(dir LIBDIR INCLUDEDIR)
        if(IS_ABSOLUTE ${CMAKE_INSTALL_${dir}})
            set(LIBSPT_PC_${dir} ${CMAKE_INSTALL_${dir}})
        else()
            set(LIBSPT_PC_${dir} "\${prefix}/${CMAKE_INSTALL_${dir}}")
        endif()
    endforeach()
    configure_file(cmake/libspt.pc.in ${PROJECT_BINARY_DIR}/libspt.pc @ONLY)
    install(FILES ${PROJECT_BINARY_DIR}/libspt.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()

if(LIBSPT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(LIBSPT_ENGINE_EXAMPLE)
    add_subdirectory(examples/engine)
endif()

if(LIBSPT_BRIDGE)
    add_subdirectory(examples/bridge)
endif()

if(LIBSPT_BENCHMARK)
    add_subdirectory(examples/benchmark)
endif()

if(LIBSPT_VIEWER_CORE OR LIBSPT_VIEWER_OSG OR LIBSPT_VIEWER_VSG)
    add_subdirectory(examples/sptviewer)
endif()

if(LIBSPT_BUILD_FUZZER)
    target_compile_options(spt PRIVATE -fsanitize=fuzzer-no-link,address,undefined)
    target_link_options(spt INTERFACE -fsanitize=fuzzer-no-link,address,undefined)
    foreach(fuzzer readtree growtree)
        add_executable(spt-fuzz-${fuzzer} tests/fuzz/fuzz_${fuzzer}.cpp)
        target_compile_options(spt-fuzz-${fuzzer} PRIVATE -fsanitize=fuzzer,address,undefined)
        target_link_options(spt-fuzz-${fuzzer} PRIVATE -fsanitize=fuzzer,address,undefined)
        target_link_libraries(spt-fuzz-${fuzzer} PRIVATE libspt::spt)
        libspt_target_checks(spt-fuzz-${fuzzer})
    endforeach()
endif()
