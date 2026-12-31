// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "capsulecage.hpp"

#include "renderer.hpp"
#include "vectors.hpp"

#include <spt/games/physicsshapes.hpp>
#include <spt/treefile.hpp>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace SptViewer
{
    namespace
    {
        constexpr std::uint32_t sColumns = 16;
        constexpr std::uint32_t sRowsPerHalfSphere = 4;
        constexpr std::uint32_t sRowsBetween = 8;
        constexpr std::uint32_t sRows = 2 * sRowsPerHalfSphere + sRowsBetween;

        struct Ring
        {
            Spt::Vector3 mSphereCentre;
            float mLatitude = 0;
        };

        Ring getRing(const Spt::PhysicsCapsule& capsule, std::uint32_t row)
        {
            constexpr float rightAngle = std::numbers::pi_v<float> / 2;
            const auto shareOfHalfSphere
                = [](std::uint32_t rows) { return static_cast<float>(rows) / static_cast<float>(sRowsPerHalfSphere); };
            if (row <= sRowsPerHalfSphere)
                return { .mSphereCentre = capsule.mBottomCentre,
                    .mLatitude = (shareOfHalfSphere(row) - 1) * rightAngle };
            if (row >= sRowsPerHalfSphere + sRowsBetween)
                return { .mSphereCentre = capsule.mTopCentre,
                    .mLatitude = shareOfHalfSphere(row - sRowsPerHalfSphere - sRowsBetween) * rightAngle };
            const float share = static_cast<float>(row - sRowsPerHalfSphere) / static_cast<float>(sRowsBetween);
            const Spt::Vector3 upwards = difference(capsule.mTopCentre, capsule.mBottomCentre);
            return { .mSphereCentre = sum(capsule.mBottomCentre, scaled(upwards, share)), .mLatitude = 0 };
        }
    }

    std::vector<Vertex> makeCapsuleCageVertices(const Spt::PhysicsCapsule& capsule)
    {
        std::vector<Vertex> vertices;
        for (std::uint32_t row = 0; row <= sRows; ++row)
        {
            const Ring ring = getRing(capsule, row);
            for (std::uint32_t column = 0; column <= sColumns; ++column)
            {
                const float longitude
                    = 2 * std::numbers::pi_v<float> * static_cast<float>(column) / static_cast<float>(sColumns);
                Vertex vertex;
                vertex.mNormal = { .mX = std::cos(ring.mLatitude) * std::cos(longitude),
                    .mY = std::cos(ring.mLatitude) * std::sin(longitude),
                    .mZ = std::sin(ring.mLatitude) };
                vertex.mPosition = sum(ring.mSphereCentre, scaled(vertex.mNormal, capsule.mRadius));
                vertex.mTextureCoordinates = { .mX = static_cast<float>(column), .mY = static_cast<float>(row) };
                vertices.push_back(vertex);
            }
        }
        return vertices;
    }

    std::vector<std::uint32_t> makeCapsuleCageTriangles()
    {
        constexpr std::uint32_t verticesPerRing = sColumns + 1;
        std::vector<std::uint32_t> triangles;
        for (std::uint32_t row = 0; row < sRows; ++row)
            for (std::uint32_t column = 0; column < sColumns; ++column)
            {
                const std::uint32_t corner = row * verticesPerRing + column;
                const std::uint32_t above = corner + verticesPerRing;
                triangles.insert(triangles.end(), { corner, corner + 1, above + 1, corner, above + 1, above });
            }
        return triangles;
    }
}
