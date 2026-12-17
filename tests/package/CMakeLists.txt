# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(libspt-package-test LANGUAGES CXX)

find_package(libspt ${LIBSPT_VERSION} CONFIG REQUIRED)

add_executable(package main.cpp)
target_link_libraries(package PRIVATE libspt::spt)
