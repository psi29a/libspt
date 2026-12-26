// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_BILLBOARDS_HPP
#define LIBSPT_BILLBOARDS_HPP

#include <spt/game.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Spt
{
    // The quad can be missing: neither the file nor SpeedTree makes sure that there are enough
    struct SpeedTreeBillboard
    {
        std::array<Vector3, 4> mCorners;
        std::size_t mQuad = 0; // in CompositeMap::mBillboardQuads
        float mAlphaTest = 0;
    };

    struct BillboardViews
    {
        std::int32_t mCount = 0; // around the tree; 0 for the same picture from every side
        bool mShowsNearestOnly = false;
    };

    struct BillboardChoice
    {
        std::vector<SpeedTreeBillboard> mFacingCamera;
        std::optional<SpeedTreeBillboard> mFlat;
    };

    // The direction is of length 1, and the opposite of the way the camera looks
    BillboardChoice chooseBillboards(const TreeFile& file, const Bounds& bounds, float lodLevel,
        const Vector3& oppositeOfView, const BillboardViews& views, Game game);
}

#endif
