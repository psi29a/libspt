// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_MADEUPFILE_HPP
#define LIBSPT_TESTS_MADEUPFILE_HPP

#include <cstddef>
#include <string>
#include <vector>

namespace SptTest
{
    std::vector<std::byte> bytesFromHex(const std::string& hex);

    // The research side's own tree file, with changes written as "position:removed bytes:inserted bytes in
    // hexadecimal", separated by spaces
    std::vector<std::byte> madeUpFileWith(const std::string& edits);
}

#endif
