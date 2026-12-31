// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_CAPSULECAGE_HPP
#define SPTVIEWER_CORE_CAPSULECAGE_HPP

#include "renderer.hpp"

#include <spt/games/physicsshapes.hpp>

#include <cstdint>
#include <vector>

namespace SptViewer
{
    // For an upright capsule. Its texture coordinates go up by 1 from one bar of the cage to the next
    std::vector<Vertex> makeCapsuleCageVertices(const Spt::PhysicsCapsule& capsule);

    std::vector<std::uint32_t> makeCapsuleCageTriangles();
}

#endif
