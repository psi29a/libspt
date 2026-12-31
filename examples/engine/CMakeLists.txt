# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

add_library(sptengine-core STATIC enginetree.cpp report.cpp)
target_include_directories(sptengine-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sptengine-core PUBLIC libspt::spt)
libspt_target_checks(sptengine-core)

add_executable(sptengine main.cpp)
target_link_libraries(sptengine PRIVATE sptengine-core)
libspt_target_checks(sptengine)

if(LIBSPT_BUILD_TESTS)
    add_subdirectory(tests)
endif()
