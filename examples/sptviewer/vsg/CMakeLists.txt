# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

include(FetchContent)

# VSG and glslang would otherwise put their install rules, cache options and warnings into libspt.
# A SOURCE_SUBDIR that doesn't exist makes FetchContent only download
FetchContent_Declare(
    vsg
    GIT_REPOSITORY https://github.com/vsg-dev/VulkanSceneGraph.git
    GIT_TAG f0110c5fc83858d662101cdcb2018d38b43a1054 # v1.1.18
    SOURCE_SUBDIR only-download
)
FetchContent_Declare(
    glslang
    GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
    GIT_TAG 168d452a4f460d24b588fed08477a81c44ee27a1 # 16.4.0
    SOURCE_SUBDIR only-download
)
FetchContent_MakeAvailable(vsg glslang)

function(sptviewer_add_vsg_libraries)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
    set(CMAKE_EXPORT_COMPILE_COMMANDS OFF)
    set(CMAKE_MESSAGE_LOG_LEVEL NOTICE)
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE Release)
    endif()

    set(BUILD_EXTERNAL OFF)
    set(ENABLE_GLSLANG_BINARIES ON)
    set(ENABLE_HLSL OFF)
    set(ENABLE_OPT OFF)
    set(ENABLE_PCH OFF)
    set(GLSLANG_ENABLE_INSTALL OFF)
    set(GLSLANG_TESTS OFF)
    add_subdirectory(${glslang_SOURCE_DIR} ${glslang_BINARY_DIR} EXCLUDE_FROM_ALL SYSTEM)

    set(no_warnings $<IF:$<CXX_COMPILER_ID:MSVC>,/W0,-w>)
    foreach(target glslang glslang-default-resource-limits glslang-standalone SPIRV)
        target_compile_options(${target} PRIVATE ${no_warnings})
    endforeach()

    set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL ON)
    if(UNIX AND NOT APPLE AND NOT ANDROID)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(xcb REQUIRED IMPORTED_TARGET GLOBAL xcb)
    endif()

    # These make targets, one of which cleans a whole source folder
    set(CLANGFORMAT OFF)
    set(CPPCHECK OFF)
    set(CMAKE_DISABLE_FIND_PACKAGE_Doxygen ON)
    set(CMAKE_DISABLE_FIND_PACKAGE_Git ON)

    set(VSG_MAX_DEVICES 4)
    set(VSG_SUPPORTS_ShaderCompiler OFF)
    set(VSG_SUPPORTS_Windowing ON)
    set(VSG_WARNING_FLAGS ${no_warnings})

    # VSG sets these for everybody, so libspt's own files would get another name
    set(postfixes CMAKE_DEBUG_POSTFIX CMAKE_RELEASE_POSTFIX CMAKE_RELWITHDEBINFO_POSTFIX CMAKE_MINSIZEREL_POSTFIX)
    foreach(postfix IN LISTS postfixes)
        if(NOT DEFINED CACHE{${postfix}})
            list(APPEND leaked ${postfix})
        endif()
    endforeach()
    add_subdirectory(${vsg_SOURCE_DIR} ${vsg_BINARY_DIR} EXCLUDE_FROM_ALL SYSTEM)
    foreach(postfix IN LISTS leaked)
        unset(${postfix} CACHE)
    endforeach()
endfunction()
sptviewer_add_vsg_libraries()

# Only Ninja makes the folder of a custom command's output
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/shaders)
set(shader_headers)
foreach(shader tree.vert branch.frag leaf.frag)
    string(REPLACE "." "_" name ${shader})
    set(header ${CMAKE_CURRENT_BINARY_DIR}/shaders/${name}.h)
    add_custom_command(
        OUTPUT ${header}
        COMMAND
            glslang-standalone --quiet --target-env vulkan1.0 --variable-name ${name} -o ${header}
            ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader}
        DEPENDS glslang-standalone shaders/${shader}
        COMMENT "Compiling ${shader}"
        VERBATIM
    )
    list(APPEND shader_headers ${header})
endforeach()

add_library(
    sptviewer-vsg
    STATIC
    drawtarget.cpp
    scene.cpp
    vsgrenderer.cpp
    windowinput.cpp
    ${shader_headers}
)
target_include_directories(sptviewer-vsg SYSTEM PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/shaders)
target_link_libraries(sptviewer-vsg PUBLIC sptviewer-interface PRIVATE vsg::vsg)
if(TARGET PkgConfig::xcb)
    target_link_libraries(sptviewer-vsg PRIVATE PkgConfig::xcb)
endif()
libspt_target_checks(sptviewer-vsg)
