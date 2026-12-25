# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# osgos's own CMake project puts dozens of options, a debug postfix, install rules and a "clobber"
# target into the project that adds it. So only its sources are fetched, and the parts the viewer
# needs are built here as one static library.

include(FetchContent)

set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE NEVER)
FetchContent_Declare(
    osgos
    GIT_REPOSITORY https://github.com/OpenMW/osg
    GIT_TAG f175c84c8fc994f299f8500af8b7545d94ee8765
    SOURCE_SUBDIR no-cmake-project-here
)
FetchContent_MakeAvailable(osgos)

find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)
find_package(X11 REQUIRED)

function(sptviewer_configure_osgos_headers directory)
    set(OPENSCENEGRAPH_MAJOR_VERSION 3)
    set(OPENSCENEGRAPH_MINOR_VERSION 6)
    set(OPENSCENEGRAPH_PATCH_VERSION 5)
    set(OPENSCENEGRAPH_SOVERSION 162)
    set(OSGOS_VERSION 2)
    set(OPENTHREADS_MAJOR_VERSION 3)
    set(OPENTHREADS_MINOR_VERSION 3)
    set(OPENTHREADS_PATCH_VERSION 1)
    set(OPENTHREADS_SOVERSION 21)
    set(OT_LIBRARY_STATIC ON)

    # osgos's defaults, except that environment variables can't change the picture
    set(OSG_USE_FLOAT_BOUNDINGSPHERE ON)
    set(OSG_USE_FLOAT_BOUNDINGBOX ON)
    set(OSG_USE_REF_PTR_IMPLICIT_OUTPUT_CONVERSION ON)
    set(OSG_PROVIDE_READFILE ON)
    set(OSG_USE_DEPRECATED_API ON)
    set(OSG_ENVVAR_SUPPORTED OFF)

    set(OSG_GL1_AVAILABLE ON)
    set(OSG_GL2_AVAILABLE ON)
    set(OSG_GL_DISPLAYLISTS_AVAILABLE ON)
    set(OSG_GL_MATRICES_AVAILABLE ON)
    set(OSG_GL_VERTEX_FUNCS_AVAILABLE ON)
    set(OSG_GL_VERTEX_ARRAY_FUNCS_AVAILABLE ON)
    set(OSG_GL_FIXED_FUNCTION_AVAILABLE ON)
    set(OSG_GL1_FEATURES 1)
    set(OSG_GL2_FEATURES 1)
    set(OSG_GL3_FEATURES 0)
    set(OSG_GLES1_FEATURES 0)
    set(OSG_GLES2_FEATURES 0)
    set(OSG_GLES3_FEATURES 0)
    set(OSG_GL_CONTEXT_VERSION 1.0)
    set(OPENGL_HEADER1 "#include <GL/gl.h>")
    set(GL_HEADER_HAS_GLINT64 ON)
    set(GL_HEADER_HAS_GLUINT64 ON)

    foreach(header Config GL Version)
        configure_file(${osgos_SOURCE_DIR}/src/osg/${header}.in ${directory}/osg/${header})
    endforeach()
    foreach(header Config Version)
        configure_file(${osgos_SOURCE_DIR}/src/OpenThreads/common/${header}.in ${directory}/OpenThreads/${header})
    endforeach()
endfunction()

set(sptviewer_osgos_headers ${CMAKE_CURRENT_BINARY_DIR}/osgos-include)
sptviewer_configure_osgos_headers(${sptviewer_osgos_headers})

# The commit is pinned, so the lists of files can't change behind the build's back
set(sptviewer_osgos_sources)
foreach(
    directory
    OpenThreads/common
    OpenThreads/pthreads
    osg
    osg/glu/libtess
    osg/glu/libutil
    osgDB
    osgGA
    osgUtil
    osgUtil/tristripper/src
    osgViewer
    osgViewer/config
)
    file(GLOB sptviewer_osgos_directory_sources ${osgos_SOURCE_DIR}/src/${directory}/*.cpp)
    list(APPEND sptviewer_osgos_sources ${sptviewer_osgos_directory_sources})
endforeach()
# A template that others include, the other systems' windows, and what needs osgText
list(
    FILTER sptviewer_osgos_sources
    EXCLUDE
    REGEX "/(Matrix_implementation|[A-Za-z]*(Win32|Carbon)|HelpHandler|StatsHandler)\\.cpp$"
)

add_library(sptviewer-osgos STATIC EXCLUDE_FROM_ALL ${sptviewer_osgos_sources})
target_include_directories(
    sptviewer-osgos
    SYSTEM
    PUBLIC ${sptviewer_osgos_headers} ${osgos_SOURCE_DIR}/include
    PRIVATE ${osgos_SOURCE_DIR}/src/osgUtil/tristripper/include
)
target_compile_definitions(
    sptviewer-osgos
    PUBLIC OSG_LIBRARY_STATIC
    PRIVATE
        _GNU_SOURCE
        HAVE_PTHREAD_CANCEL
        HAVE_PTHREAD_SETCANCELSTATE
        HAVE_PTHREAD_TESTCANCEL
        HAVE_SCHED_YIELD
        OSG_PLUGIN_EXTENSION=.so
)
target_compile_options(sptviewer-osgos PRIVATE -w)
set_target_properties(sptviewer-osgos PROPERTIES CXX_STANDARD 17)
target_link_libraries(sptviewer-osgos PUBLIC OpenGL::GL X11::X11 Threads::Threads ${CMAKE_DL_LIBS})
