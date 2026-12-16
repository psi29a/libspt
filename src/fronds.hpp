// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_FRONDS_HPP
#define LIBSPT_FRONDS_HPP

#include "growth.hpp"
#include "lods.hpp"

#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

namespace Spt
{
    template <class Real>
    Geometry makeFronds(
        const TreeFile& file, const GrowthSettings& settings, const KeptItems& guides, Growth<Real>& growth);
}

#endif
