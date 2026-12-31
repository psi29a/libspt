// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_STANDINTEXTURES_HPP
#define SPTVIEWER_CORE_STANDINTEXTURES_HPP

#include "renderer.hpp"

#include <spt/treefile.hpp>

#include <span>

namespace SptViewer
{
    Texture makeStandInBark();

    Texture makeStandInGround();

    // Dark spots with light between them, in the place of the games' canopy pattern
    Texture makeStandInLeafShade();

    // Opaque along its edges, and one hole
    Texture makeCageBars();

    // A leaf shape in the part of the texture that each quad shows, and holes everywhere else
    Texture makeStandInLeaves(std::span<const Spt::Quad> quads);

    // In each quad's part of the texture, a round crown on a trunk that reaches the part's lower edge
    Texture makeStandInTrees(std::span<const Spt::Quad> quads);
}

#endif
