# SPDX-FileCopyrightText: 2026 The libspt contributors
#
# SPDX-License-Identifier: GPL-3.0-or-later

# CTest waits 5 seconds for a program's list of tests. Making a new Wine prefix takes longer, so that happens here
execute_process(COMMAND wine cmd /c exit OUTPUT_FILE /dev/null ERROR_FILE /dev/null COMMAND_ERROR_IS_FATAL ANY)

# Wine's server keeps the output of the program that started it open, so it starts without one
set(CMAKE_CROSSCOMPILING_EMULATOR sh -c "wine cmd /c exit >/dev/null 2>&1 && exec wine \"$0\" \"$@\"")
