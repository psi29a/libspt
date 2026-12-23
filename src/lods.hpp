// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LODS_HPP
#define LIBSPT_LODS_HPP

#include "arithmetic.hpp"
#include "branch.hpp"
#include "growth.hpp"

#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    // The items each LOD keeps, in the order of their strips
    using KeptItems = std::vector<std::vector<std::size_t>>;

    std::size_t checkedLodCount(std::int32_t count, std::int32_t fewest);

    template <class Real>
    float getLeafSizeFactor(const Lod& lod, std::size_t index)
    {
        return rounded(static_cast<Real>(index) * Real(lod.mLeafGrowthPerLod) + Real(1));
    }

    void joinStrip(TriangleStrip& joined, const TriangleStrip& strip);

    template <class Real>
    std::vector<TriangleStrip> makeBranchLodStrips(const TreeFile& file, Growth<Real>& growth);

    template <class Real>
    KeptItems chooseGuides(const TreeFile& file, Growth<Real>& growth);

    template <class Real>
    std::vector<std::vector<GrownLeaf>> makeLeafLods(
        const TreeFile& file, const GrowthSettings& settings, Growth<Real>& growth);
}

#endif
