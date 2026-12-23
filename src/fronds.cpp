// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fronds.hpp"

#include "arithmetic.hpp"
#include "branch.hpp"
#include "curvetable.hpp"
#include "growth.hpp"
#include "lods.hpp"
#include "randomgenerator.hpp"
#include "tags.hpp"

#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <utility>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr float sHighestTextureV = 0.999000012874603f;

        Matrix3 turnAroundGuide(float degrees)
        {
            const SineCosine angle = sineCosineOfDegrees(degrees);
            return { 1, 0, 0, 0, angle.mCosine, angle.mSine, 0, -angle.mSine, angle.mCosine };
        }

        void addVertex(Geometry& geometry, const Vector3& position, const Vector3& normal, const Vector3& binormal,
            const Vector3& tangent)
        {
            geometry.mPositions.push_back(position);
            geometry.mNormals.push_back(normal);
            geometry.mBinormals.push_back(binormal);
            geometry.mTangents.push_back(tangent);
            geometry.mColours.push_back({ 255, 255, 255, 255 });
        }

        struct Profile
        {
            std::vector<Vector3> mPoints;
            std::vector<Vector3> mNormals;
        };

        template <class Real>
        Profile makeProfile(const CurveTable<Real>& curve, float size, std::size_t halfPoints, RandomGenerator& random)
        {
            Profile profile;
            const float base = curve.read(0, random) * size;
            for (std::size_t i = 0; i < halfPoints; ++i)
            {
                // A single point divides 0 by 0, as in the games
                const float t = rounded(Real(1) - static_cast<Real>(i) / static_cast<Real>(halfPoints - 1));
                const float height = curve.read(t, random);
                // Fallout 3 computes this in double precision too
                profile.mPoints.push_back({ .mX = 0,
                    .mY = -t * size,
                    .mZ
                    = rounded(static_cast<double>(height) * static_cast<double>(size) - static_cast<double>(base)) });
            }
            // The oracles' NaNs are positive; the sign of a computed one depends on the compiler
            if (halfPoints == 1)
                profile.mPoints.front() = { .mX = 0, .mY = -sNotANumber, .mZ = -sNotANumber };
            for (std::size_t i = halfPoints - 1; i-- > 0;)
            {
                Vector3 point = profile.mPoints[i];
                point.mY = -point.mY;
                profile.mPoints.push_back(point);
            }

            std::vector<float> angles;
            for (std::size_t i = 0; i + 1 < profile.mPoints.size(); ++i)
            {
                const Vector3 step = difference(profile.mPoints[i + 1], profile.mPoints[i]);
                angles.push_back(rounded(std::atan2(static_cast<double>(step.mZ), static_cast<double>(step.mY))));
            }
            for (std::size_t i = 0; i < profile.mPoints.size(); ++i)
            {
                float angle = sHalfPi;
                if (i + 1 == halfPoints)
                    angle = sHalfPi;
                else if (i == 0)
                    angle = angles.front() + sHalfPi;
                else if (i + 1 == profile.mPoints.size())
                    angle = angles.back() + sHalfPi;
                else
                    angle = rounded((Real(angles[i - 1]) + Real(angles[i])) * Real(0.5) + Real(sHalfPi));
                const SineCosine turned(angle);
                profile.mNormals.push_back(normalised<Real>({ .mX = 0, .mY = turned.mCosine, .mZ = turned.mSine }));
            }
            return profile;
        }

        // A row vector times the matrix, summed in the order y, x, z
        template <class Real>
        Vector3 profileToGuide(const Vector3& vector, const Matrix3& matrix)
        {
            const auto component = [&](std::size_t column) {
                return rounded((Real(matrix[3 + column]) * Real(vector.mY) + Real(matrix[column]) * Real(vector.mX))
                    + Real(matrix[6 + column]) * Real(vector.mZ));
            };
            return { .mX = component(0), .mY = component(1), .mZ = component(2) };
        }

        void addWind(
            const Branch& branch, const CrossSection& section, bool usesStart, std::size_t count, Geometry& geometry)
        {
            const float weight = 1.f - (usesStart ? branch.mStart.mWindWeight : section.mWindWeight);
            geometry.mWindWeights.insert(geometry.mWindWeights.end(), count, weight);
            geometry.mWindMatrixInputs.insert(geometry.mWindMatrixInputs.end(), count, branch.mWindMatrixInput);
        }

        template <class Real>
        void addExtrusion(const Branch& branch, const Guide& guide, const Profile& profile, Geometry& geometry)
        {
            const std::size_t width = profile.mPoints.size();
            const std::size_t length = branch.mSections.size();
            const std::size_t firstVertex = geometry.mPositions.size();
            const Matrix3 offset = turnAroundGuide(guide.mOffset);
            for (std::size_t row = 0; row < length; ++row)
            {
                const CrossSection& section = branch.mSections[row];
                const Matrix3 frame = multiplied<Real>(offset, section.mFrame);
                const Matrix3 frameBefore = multiplied<Real>(offset, branch.mSections[row == 0 ? 0 : row - 1].mFrame);
                for (std::size_t column = 0; column < width; ++column)
                {
                    const Vector3& point = profile.mPoints[column];
                    const Vector3& outward = profile.mNormals[column];
                    const Vector3 across
                        = sum(profileToGuide<Real>(point, frameBefore), profileToGuide<Real>(point, frame));
                    const Vector3 tangent = normalised<Real>(across);
                    const Vector3 normal = normalised<Real>(scaled(
                        sum(profileToGuide<Real>(outward, frameBefore), profileToGuide<Real>(outward, frame)), 0.5f));
                    addVertex(geometry, sum(section.mPosition, scaled(across, 0.5f)), normal,
                        normalised<Real>(cross<Real>(normal, tangent)), tangent);
                    geometry.mTextureCoordinates.push_back(
                        { .mX = static_cast<float>(column) / static_cast<float>(width - 1),
                            .mY = static_cast<float>(row) / static_cast<float>(length - 1) });
                }
            }
            for (std::size_t column = 0; column < width; ++column)
            {
                std::vector<float> distances{ 0 };
                for (std::size_t row = 1; row < length; ++row)
                {
                    const std::size_t vertex = firstVertex + row * width + column;
                    distances.push_back(
                        approximateDistance<Real>(geometry.mPositions[vertex - width], geometry.mPositions[vertex])
                        + distances.back());
                }
                for (std::size_t row = 1; row < length; ++row)
                    geometry.mTextureCoordinates[firstVertex + row * width + column].mY
                        = rounded(Real(distances[row]) / Real(distances.back()) * Real(sHighestTextureV));
            }
        }

        template <class Real>
        Vector3 bladeSide(const Branch& branch, std::size_t row, const Matrix3& turned)
        {
            const std::size_t last = branch.mSections.size() - 1;
            return rowOf(multiplied<Real>(turned, branch.mSections[row == last ? row - 1 : row].mFrame), 1);
        }

        template <class Real>
        void addBlade(const Branch& branch, const Guide& guide, float degrees, Geometry& geometry)
        {
            const Matrix3 turned = turnAroundGuide(degrees);
            const std::size_t length = branch.mSections.size();
            const Vector3& start = branch.mSections.front().mPosition;
            for (std::size_t row = 0; row < length; ++row)
            {
                const Vector3& point = branch.mSections[row].mPosition;
                const Vector3 side = bladeSide<Real>(branch, row, turned);
                const Vector3 reach = scaled(side, guide.mSize);
                Vector3 left = sum(reach, point);
                Vector3 right = difference(point, reach);
                if (row > 0)
                {
                    const Vector3 reachBefore = scaled(bladeSide<Real>(branch, row - 1, turned), guide.mSize);
                    left = scaled(sum(left, sum(reachBefore, point)), 0.5f);
                    right = scaled(sum(right, difference(point, reachBefore)), 0.5f);
                }
                const Vector3 normal
                    = normalised<Real>(difference(row == 0 ? branch.mSections[1].mPosition : point, start));
                const Vector3 across = cross<Real>(side, normal);
                const float length2 = approximateSquareRoot(dot<Real>(across, across));
                const Vector3 binormal = length2 >= 0.1f ? normalised<Real>(across) : normal;
                const float textureV = static_cast<float>(row) / static_cast<float>(length - 1);
                addVertex(geometry, left, normal, binormal, side);
                geometry.mTextureCoordinates.push_back({ .mX = 1, .mY = textureV });
                addVertex(geometry, right, normal, binormal, side);
                geometry.mTextureCoordinates.push_back({ .mX = 0, .mY = textureV });
            }
        }

        // Every blade of a guide takes its texture's v from the guide's first blade
        template <class Real>
        void spaceBladeTextures(std::size_t firstVertex, std::size_t length, Geometry& geometry)
        {
            for (std::size_t edge = 0; edge < 2; ++edge)
            {
                std::vector<float> distances{ 0 };
                for (std::size_t row = 1; row < length; ++row)
                {
                    const std::size_t vertex = firstVertex + 2 * row + edge;
                    distances.push_back(approximateDistance<Real>(geometry.mPositions[vertex - 2],
                                            geometry.mPositions[vertex], FirstSquares::ZThenY)
                        + distances.back());
                }
                for (std::size_t vertex = firstVertex + edge; vertex < geometry.mPositions.size(); vertex += 2)
                {
                    const std::size_t row = (vertex - firstVertex) / 2 % length;
                    if (row > 0 && row + 1 < length)
                        geometry.mTextureCoordinates[vertex].mY
                            = rounded(Real(distances[row]) / Real(distances.back()) * Real(sHighestTextureV));
                }
            }
        }

        struct ExtrusionGrid
        {
            std::size_t mRows;
            std::size_t mColumns;
        };

        template <class Real>
        std::size_t reducedCount(std::size_t count, std::int32_t fewest, std::int32_t fewestAllowed, float detail)
        {
            const std::int32_t reduced = truncated(rounded(
                (static_cast<Real>(count) - static_cast<Real>(fewest)) * Real(detail) + static_cast<Real>(fewest)));
            if (reduced < fewestAllowed)
                throw GrowthError("a frond LOD has no valid number of rows or columns");
            return static_cast<std::size_t>(reduced);
        }

        template <class Real>
        TriangleStrip makeExtrusionStrip(
            std::uint32_t firstVertex, const ExtrusionGrid& full, const ExtrusionGrid& reduced)
        {
            const float rowStep = static_cast<float>(full.mRows) / static_cast<float>(reduced.mRows - 1);
            const float columnStep = static_cast<float>(full.mColumns) / static_cast<float>(reduced.mColumns - 1);
            const auto stepped = [](float step, std::size_t index) {
                return static_cast<std::size_t>(truncated(Real(step) * static_cast<Real>(index)));
            };
            TriangleStrip strip;
            const auto add = [&](std::size_t row, std::size_t column) {
                strip.push_back(firstVertex + static_cast<std::uint32_t>(row * full.mColumns + column));
            };
            for (std::size_t row = 0; row + 1 < reduced.mRows; ++row)
            {
                const bool isLast = row + 2 == reduced.mRows;
                const std::size_t from = std::min(stepped(rowStep, row), full.mRows - 1);
                const std::size_t upTo = isLast ? full.mRows - 1 : std::min(stepped(rowStep, row + 1), full.mRows - 1);
                for (std::size_t i = 0; i < reduced.mColumns; ++i)
                {
                    const std::size_t step = row % 2 == 0 ? i : reduced.mColumns - 1 - i;
                    const std::size_t column = step + 1 == reduced.mColumns
                        ? full.mColumns - 1
                        : std::min(stepped(columnStep, step), full.mColumns - 1);
                    add(from, column);
                    add(upTo, column);
                }
                if (!isLast)
                    strip.push_back(strip.back());
            }
            return strip;
        }

        template <class Real>
        void placeTextures(const TreeFile& file, const Guide& guide, bool isFlipped, std::span<Vector2> coordinates)
        {
            const std::vector<Quad>& quads = file.mCompositeMap.mFrondQuads;
            for (Vector2& coordinate : coordinates)
            {
                if (guide.mTexture < quads.size())
                    coordinate = mappedInto<Real>(quads[guide.mTexture], coordinate);
                if (isFlipped)
                    coordinate.mY = -coordinate.mY;
            }
        }

        TriangleStrip makeBladeStrips(std::uint32_t firstVertex, std::size_t length, std::size_t bladeCount)
        {
            TriangleStrip strips;
            for (std::size_t blade = 0; blade < bladeCount; ++blade)
            {
                TriangleStrip strip;
                for (std::size_t i = 0; i < 2 * length; ++i)
                    strip.push_back(firstVertex + static_cast<std::uint32_t>(2 * length * blade + i));
                joinStrip(strips, strip);
            }
            return strips;
        }
    }

    template <class Real>
    Geometry makeFronds(
        const TreeFile& file, const GrowthSettings& settings, const KeptItems& guides, Growth<Real>& growth)
    {
        constexpr std::int32_t bladeType = 0;
        constexpr std::int32_t extrusionType = 1;
        Geometry geometry;
        if (guides.empty() || guides.front().empty())
            return geometry;
        const Fronds& fronds = file.mFronds;
        const bool isExtrusion = fronds.mType == extrusionType;
        if (!isExtrusion && fronds.mType != bladeType)
            throw GrowthError("the fronds have an unknown type");
        const std::int32_t pieces = isExtrusion ? fronds.mHalfProfilePoints : fronds.mBladeCount;
        if (pieces < 0 || std::cmp_greater(pieces, settings.mLimits.mVertices))
            throw GrowthError("the fronds have no valid number of blades or profile points");
        if (pieces == 0)
            return geometry;
        const auto pieceCount = static_cast<std::size_t>(pieces);
        const std::size_t width = isExtrusion ? 2 * pieceCount - 1 : 2 * pieceCount;
        if (isExtrusion)
            requireUsablePoints(fronds.mProfileCurve, FrondProfileCurve);
        const CurveTable<Real> profileCurve(fronds.mProfileCurve, FrondProfileCurve, MissingCurve::IsAnError);

        std::vector<std::uint32_t> firstVertices(growth.getGuides().size());
        for (const std::size_t index : guides.front())
        {
            const Guide& guide = growth.getGuides()[index];
            const Branch& branch = growth.getBranches()[guide.mBranch];
            const std::size_t length = branch.mSections.size();
            const std::size_t firstVertex = geometry.mPositions.size();
            if (length > (settings.mLimits.mVertices - firstVertex) / width)
                throw GrowthError("the tree has more vertices than the limit");
            firstVertices[index] = static_cast<std::uint32_t>(firstVertex);
            const bool usesStart
                = std::cmp_greater(branch.mStart.mLevel, file.mWindLevel) && !file.mBranchesAboveWindLevelSway;
            if (isExtrusion)
            {
                addExtrusion<Real>(
                    branch, guide, makeProfile(profileCurve, guide.mSize, pieceCount, growth.getRandom()), geometry);
                for (const CrossSection& section : branch.mSections)
                    addWind(branch, section, usesStart, width, geometry);
            }
            else
            {
                const float step = 180.f / static_cast<float>(pieceCount);
                for (std::size_t blade = 0; blade < pieceCount; ++blade)
                {
                    addBlade<Real>(branch, guide, guide.mOffset + static_cast<float>(blade) * step, geometry);
                    for (const CrossSection& section : branch.mSections)
                        addWind(branch, section, usesStart, 2, geometry);
                }
                spaceBladeTextures<Real>(firstVertex, length, geometry);
            }
            placeTextures<Real>(
                file, guide, settings.mFlipTextures, std::span(geometry.mTextureCoordinates).subspan(firstVertex));
        }

        std::vector<bool> hasVertices(growth.getGuides().size());
        for (const std::size_t index : guides.front())
            hasVertices[index] = true;

        for (std::size_t lod = 0; lod < guides.size(); ++lod)
        {
            TriangleStrip& joined = geometry.mLodStrips.emplace_back();
            const float detail = guides.size() == 1
                ? 1.f
                : rounded(Real(1) - static_cast<Real>(lod) / static_cast<Real>(guides.size() - 1));
            std::size_t gridPointsLeft = settings.mLimits.mVertices;
            // A LOD keeps the first guides of LOD 0's order, unless its share is larger
            for (const std::size_t index : guides[lod])
            {
                if (!hasVertices[index])
                    throw GrowthError("a frond LOD keeps more fronds than the first");
                const Branch& branch = growth.getBranches()[growth.getGuides()[index].mBranch];
                const std::size_t length = branch.mSections.size();
                if (!isExtrusion)
                {
                    joinStrip(joined, makeBladeStrips(firstVertices[index], length, pieceCount));
                    continue;
                }
                constexpr std::int32_t most = std::numeric_limits<std::int16_t>::max();
                const std::int32_t rows = fronds.mFewestRows;
                const std::int32_t columns = fronds.mFewestColumns;
                if (rows < 1 || rows > most || columns < 0 || columns > most)
                    throw GrowthError("the fronds have no valid number of rows or columns");
                const ExtrusionGrid reduced{ .mRows = reducedCount<Real>(length, rows + 1, 2, detail),
                    .mColumns = reducedCount<Real>(width, 2 * columns + 1, 1, detail) };
                if (reduced.mRows > gridPointsLeft / reduced.mColumns)
                    throw GrowthError("a frond LOD has more vertices than the limit");
                gridPointsLeft -= reduced.mRows * reduced.mColumns;
                joinStrip(joined,
                    makeExtrusionStrip<Real>(firstVertices[index], { .mRows = length, .mColumns = width }, reduced));
            }
        }
        return geometry;
    }

    template Geometry makeFronds(const TreeFile&, const GrowthSettings&, const KeptItems&, Growth<float>&);
    template Geometry makeFronds(const TreeFile&, const GrowthSettings&, const KeptItems&, Growth<double>&);
}
