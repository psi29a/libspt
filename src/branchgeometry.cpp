// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "branchgeometry.hpp"

#include "arithmetic.hpp"
#include "branch.hpp"
#include "colour.hpp"
#include "flareshape.hpp"
#include "levelvalues.hpp"

#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Spt
{
    namespace
    {
        template <class Real>
        float brightnessOf(const Branch& branch, const CrossSection& section, float firstChildPosition, bool isFirst)
        {
            const bool isTrunk = branch.mStart.mLevel == 0;
            float factor = branch.mStart.mPositionFactor;
            if (isTrunk && isFirst)
                factor = 0;
            else if (isTrunk)
                factor = section.mX < firstChildPosition
                    ? 1
                    : rounded(-Real(firstChildPosition) / (Real(1) - Real(firstChildPosition)));
            const float brightness = rounded((Real(1) - Real(factor)) * Real(section.mX) + Real(factor));
            return isTrunk ? brightness * brightness : brightness;
        }

        template <class Real>
        Vector3 around(const Matrix3& frame, const SineCosine& turned)
        {
            const auto component = [&](std::size_t index) {
                return rounded(
                    Real(turned.mSine) * Real(frame[6 + index]) + Real(turned.mCosine) * Real(frame[3 + index]));
            };
            return { .mX = component(0), .mY = component(1), .mZ = component(2) };
        }

        template <class Real>
        Vector3 surfacePosition(const CrossSection& section, const Vector3& outward, float scale)
        {
            const auto component = [&](float out, float centre) {
                if (scale == 1)
                    return rounded(Real(section.mRadius) * Real(out) + Real(centre));
                return rounded((Real(out) * Real(section.mRadius)) * Real(scale) + Real(centre));
            };
            return forEachComponent(outward, section.mPosition, component);
        }

        template <class Real>
        void addNormals(std::size_t firstVertex, std::size_t sectionCount, std::size_t segments, Geometry& geometry)
        {
            const auto position = [&](std::size_t ring, std::size_t vertex) {
                return geometry.mPositions[firstVertex + ring * (segments + 1) + vertex];
            };
            for (std::size_t ring = 0; ring < sectionCount; ++ring)
            {
                const std::size_t ringBefore = ring == 0 ? 0 : ring - 1;
                const std::size_t ringAfter = ring + 1 == sectionCount ? ring : ring + 1;
                for (std::size_t vertex = 0; vertex <= segments; ++vertex)
                {
                    // The games read a ring of one vertex past its end; its normals aren't numbers here
                    const std::size_t after = vertex < segments ? vertex + 1 : std::min<std::size_t>(segments, 1);
                    const std::size_t before = vertex > 0 ? vertex - 1 : std::max<std::size_t>(segments, 1) - 1;
                    const Vector3 around = normalised<Real>(position(ring, after) - position(ring, before));
                    const Vector3 along = normalised<Real>(position(ringAfter, vertex) - position(ringBefore, vertex));
                    geometry.mNormals.push_back(cross<Real>(around, along));
                }
            }
        }
    }

    void makeRing(std::size_t segments, std::pmr::vector<RingVertex>& ring)
    {
        ring.clear();
        ring.reserve(segments + 1);
        const float step = 1.f / static_cast<float>(segments);
        float turn = 0;
        for (std::size_t vertex = 0; vertex <= segments; ++vertex)
        {
            const float angle = turn * sTwoPi;
            ring.push_back({ .mTurn = turn,
                .mAngle = angle,
                .mOutward = SineCosine(angle),
                .mTangent = SineCosine(angle + sHalfPi) });
            turn += step;
        }
    }

    template <class Real>
    void addBranchVertices(const Branch& branch, const BranchLevel<Real>& level, std::span<const RingVertex> ring,
        const FlareShape<Real>& flares, const BranchSurface& surface, Geometry& geometry)
    {
        const float tilingAround = level.mTilingAroundIsAbsolute
            ? level.mTilingAround
            : rounded(Real(level.mTilingAround) * Real(branch.mRadiusBeforeCheck) * Real(sTwoPi));
        const float tilingAlong = level.mTilingAlongIsAbsolute
            ? level.mTilingAlong
            : rounded(Real(branch.mLength) / Real(surface.mTreeSize) * Real(level.mTilingAlong));
        const bool hasOddSeed = branch.mStart.mSeed % 2 != 0;
        const float twist = hasOddSeed ? -level.mTexture.mTwist : level.mTexture.mTwist;
        const float offset = level.mTexture.mHasRandomOffset
            ? rounded(Real(branch.mRotation) + Real(0.5) + Real(branch.mStart.mX))
            : 0.f;

        const std::size_t firstVertex = geometry.mPositions.size();
        for (const CrossSection& section : branch.mSections)
        {
            const bool isFirst = &section == &branch.mSections.front();
            const float brightness = brightnessOf<Real>(branch, section, level.mFirstChildPosition, isFirst);
            const float grey = rounded(Real(surface.mDimming) * Real(brightness) + (Real(1) - Real(surface.mDimming)));
            const Colour colour = packColour({ .mX = grey, .mY = grey, .mZ = grey });
            const float windWeight
                = 1.f - (surface.mUsesWindWeightOfStart ? branch.mStart.mWindWeight : section.mWindWeight);
            const float grownV = rounded(Real(tilingAlong) * (Real(section.mX) + Real(offset)));
            const float textureV = surface.mFlipsTexture ? -grownV : grownV;

            for (const RingVertex& vertex : ring)
            {
                const Vector3 outward = around<Real>(section.mFrame, vertex.mOutward);
                const Vector3 tangent = around<Real>(section.mFrame, vertex.mTangent);
                geometry.mPositions.push_back(
                    surfacePosition<Real>(section, outward, flares.getScale(vertex.mAngle, section.mX)));
                geometry.mTangents.push_back(tangent);
                geometry.mBinormals.push_back(cross<Real>(tangent, outward));
                geometry.mTextureCoordinates.push_back(
                    { .mX = rounded(Real(section.mX) * Real(twist) + Real(vertex.mTurn * tilingAround)),
                        .mY = textureV });
                geometry.mColours.push_back(colour);
                geometry.mWindWeights.push_back(windWeight);
                geometry.mWindMatrixInputs.push_back(branch.mWindMatrixInput);
            }
        }
        addNormals<Real>(firstVertex, branch.mSections.size(), ring.size() - 1, geometry);
    }

    std::size_t getBranchStripSize(const Branch& branch, std::uint32_t segmentsAround)
    {
        constexpr std::uint32_t fewestSegments = 2;
        if (segmentsAround < fewestSegments || branch.mSections.empty())
            return 0;
        const std::size_t ringSize = static_cast<std::size_t>(segmentsAround) + 1;
        return (branch.mSections.size() - 1) * (2 * ringSize + 2);
    }

    void joinBranchStrip(TriangleStrip& joined, const Branch& branch, std::uint32_t segmentsAround)
    {
        if (getBranchStripSize(branch, segmentsAround) == 0)
            return;
        const std::uint32_t ringSize = segmentsAround + 1;
        if (!joined.empty())
            joined.insert(joined.end(), { joined.back(), branch.mFirstVertex + ringSize });
        for (std::uint32_t ring = 0; ring + 1 < branch.mSections.size(); ++ring)
        {
            const std::uint32_t first = branch.mFirstVertex + ring * ringSize;
            for (std::uint32_t vertex = first; vertex < first + ringSize; ++vertex)
                joined.insert(joined.end(), { vertex + ringSize, vertex });
            joined.insert(joined.end(), { first + ringSize, first + ringSize });
        }
    }

    template void addBranchVertices(const Branch&, const BranchLevel<float>&, std::span<const RingVertex>,
        const FlareShape<float>&, const BranchSurface&, Geometry&);
    template void addBranchVertices(const Branch&, const BranchLevel<double>&, std::span<const RingVertex>,
        const FlareShape<double>&, const BranchSurface&, Geometry&);
}
