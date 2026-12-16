// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_BLOCKS_HPP
#define LIBSPT_BLOCKS_HPP

#include "bytereader.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>

namespace Spt
{
    std::size_t readBlocksAfterHeader(ByteReader& reader, const ReadSettings& settings, TreeFile& tree);
}

#endif
