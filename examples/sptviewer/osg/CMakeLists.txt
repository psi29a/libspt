# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

if(NOT UNIX OR APPLE)
    message(FATAL_ERROR "The viewer's OpenSceneGraph renderer only opens X11 windows")
endif()

include(osgos.cmake)

add_library(sptviewer-osg STATIC osgrenderer.cpp shaders.hpp)
target_link_libraries(sptviewer-osg PUBLIC sptviewer-interface PRIVATE sptviewer-osgos)
libspt_target_checks(sptviewer-osg)
