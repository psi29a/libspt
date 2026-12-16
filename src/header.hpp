// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_HEADER_HPP
#define LIBSPT_HEADER_HPP

#include "bytereader.hpp"

#include <spt/treefile.hpp>

namespace Spt
{
    void readHeader(ByteReader& reader, TreeFile& tree);
}

#endif
