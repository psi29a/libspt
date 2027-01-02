#!/bin/sh
# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# build.sh FOLDER: compiles the plugin and its stand-in bridge with MinGW-w64, 32-bit.
set -eu
here=$(dirname "$0")
mkdir -p "$1/libspt-trees"
build() {
    output=$1
    shift
    # The game's stack is aligned to four bytes only.
    i686-w64-mingw32-g++ -std=c++20 -O2 -Wall -Wextra -Werror -Wno-cast-function-type -mstackrealign \
        -static -s "$@" -o "$output"
}
build "$1/libspt-trees.dll" -shared "$here/trees_plugin.cpp"
build "$1/libspt-trees/spt-bridge.dll" -shared "$here/stand_in_bridge.cpp"
build "$1/load_without_obse.exe" "$here/load_without_obse.cpp"
cp "$here/libspt-trees.ini" "$1/"
