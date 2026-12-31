// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "capsulecage.hpp"
#include "renderer.hpp"
#include "vectors.hpp"

#include <spt/games/physicsshapes.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

namespace
{
    TEST(CapsuleCage, IsOnTheCapsulesSurface)
    {
        const Spt::PhysicsCapsule capsule{ .mBottomCentre = { .mX = 0, .mY = 0, .mZ = 20 },
            .mTopCentre = { .mX = 0, .mY = 0, .mZ = 100 },
            .mRadius = 20 };
        const std::vector<SptViewer::Vertex> vertices = SptViewer::makeCapsuleCageVertices(capsule);
        for (const SptViewer::Vertex& vertex : vertices)
        {
            const float nearestHeight = std::clamp(vertex.mPosition.mZ, 20.f, 100.f);
            EXPECT_NEAR(SptViewer::getLength(
                            SptViewer::difference(vertex.mPosition, { .mX = 0, .mY = 0, .mZ = nearestHeight })),
                20, 1e-3f);
        }
        EXPECT_NEAR(vertices.front().mPosition.mZ, 0, 1e-3f);
        EXPECT_NEAR(vertices.back().mPosition.mZ, 120, 1e-3f);
        EXPECT_EQ(std::ranges::max(SptViewer::makeCapsuleCageTriangles()), vertices.size() - 1);
    }
}
