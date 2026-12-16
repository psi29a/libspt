// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_SEED_HPP
#define LIBSPT_SEED_HPP

#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <cstdint>

namespace Spt
{
    std::int32_t chooseSeed(const TreeFile& file, const GrowthSettings& settings);
}

#endif
