// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LODCHOICE_HPP
#define LIBSPT_LODCHOICE_HPP

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <optional>
#include <vector>

namespace Spt
{
    struct DrawnLod
    {
        std::size_t mLod = 0;
        float mAlphaTest = 0;
    };

    bool isVisible(const DrawnLod& lod);

    struct LodChoice
    {
        std::optional<DrawnLod> mBranches;
        std::optional<DrawnLod> mFronds;
        std::vector<DrawnLod> mLeaves;
        std::optional<DrawnLod> mBillboard; // counted as the LOD after the last leaf LOD
    };

    float getLodLevel(const TreeFile& file, const Vector3& tree, const Vector3& camera);

    LodChoice chooseLods(const TreeFile& file, float lodLevel, bool countsBillboard, Game game);
}

#endif
