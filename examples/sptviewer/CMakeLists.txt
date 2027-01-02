# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(sptviewer-interface INTERFACE)
target_include_directories(sptviewer-interface INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(sptviewer-interface INTERFACE libspt::spt)

if(LIBSPT_VIEWER_OSG)
    add_subdirectory(osg)
endif()
if(LIBSPT_VIEWER_VSG)
    add_subdirectory(vsg)
endif()

add_library(
    sptviewer-core
    STATIC
    core/canopyground.cpp
    core/capsulecage.cpp
    core/ddsreader.cpp
    core/distanttreescene.cpp
    core/files.cpp
    core/fogdistance.cpp
    core/loadedtree.cpp
    core/meshtext.cpp
    core/mipmaps.cpp
    core/nifwriter.cpp
    core/options.cpp
    core/orbitcamera.cpp
    core/pngwriter.cpp
    core/standintextures.cpp
    core/steadywind.cpp
    core/texturefolder.cpp
    core/treenif.cpp
    core/treescene.cpp
    core/viewer.cpp
)
target_link_libraries(sptviewer-core PUBLIC sptviewer-interface)
libspt_target_checks(sptviewer-core)

add_executable(sptviewer main.cpp)
target_link_libraries(sptviewer PRIVATE sptviewer-core)
if(LIBSPT_VIEWER_OSG)
    target_compile_definitions(sptviewer PRIVATE SPTVIEWER_HAS_OSG)
    target_link_libraries(sptviewer PRIVATE sptviewer-osg)
endif()
if(LIBSPT_VIEWER_VSG)
    target_compile_definitions(sptviewer PRIVATE SPTVIEWER_HAS_VSG)
    target_link_libraries(sptviewer PRIVATE sptviewer-vsg)
endif()
libspt_target_checks(sptviewer)

if(LIBSPT_BUILD_TESTS)
    add_subdirectory(tests)
endif()
