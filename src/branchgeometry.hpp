// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_BRANCHGEOMETRY_HPP
#define LIBSPT_BRANCHGEOMETRY_HPP

#include "branch.hpp"
#include "flareshape.hpp"
#include "levelvalues.hpp"

#include <spt/tree.hpp>

#include <cstddef>
#include <cstdint>

namespace Spt
{
    struct BranchSurface
    {
        float mTreeSize = 0;
        float mDimming = 0;
        bool mUsesWindWeightOfStart = false;
    };

    template <class Real>
    void addBranchVertices(const Branch& branch, const BranchLevel<Real>& level, const FlareShape<Real>& flares,
        const BranchSurface& surface, Geometry& geometry);

    std::size_t getBranchStripSize(const Branch& branch, std::uint32_t segmentsAround);
    void joinBranchStrip(TriangleStrip& joined, const Branch& branch, std::uint32_t segmentsAround);
}

#endif
