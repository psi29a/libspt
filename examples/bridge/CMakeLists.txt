# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# The game is a 32-bit Windows program. Anywhere else this only builds so that the tests can check the code
if(MINGW AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    add_library(spt-bridge SHARED sptbridge.cpp)
    target_compile_definitions(spt-bridge PRIVATE SPTBRIDGE_BUILDS_DLL)
    set_target_properties(spt-bridge PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    target_link_options(spt-bridge PRIVATE -static -s)
else()
    add_library(spt-bridge STATIC sptbridge.cpp)
endif()
target_include_directories(spt-bridge INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(spt-bridge PRIVATE libspt::spt)
libspt_target_checks(spt-bridge)

if(LIBSPT_BUILD_TESTS)
    add_subdirectory(tests)
endif()
