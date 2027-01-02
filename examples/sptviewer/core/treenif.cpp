// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "treenif.hpp"

#include "lowercase.hpp"
#include "nifwriter.hpp"
#include "options.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "treescene.hpp"
#include "vectors.hpp"

#include <spt/game.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/textures.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace SptViewer
{
    namespace
    {
        constexpr std::size_t sCornerCount = 4;

        bool isTurned(const Spt::ReferenceRotation& rotation)
        {
            const Spt::ReferenceRotation none;
            for (std::size_t i = 0; i < none.mRows.size(); ++i)
                if (getLength(rotation.mRows.at(i) - none.mRows.at(i)) > 0)
                    return true;
            return false;
        }

        Spt::Vector3 unitVectorOr(const Spt::Vector3& vector, const Spt::Vector3& replacement)
        {
            const float length = getLength(vector);
            return length > 0 && std::isfinite(length) ? vector * (1 / length) : replacement;
        }

        // Leaves have none in the tree, as the games light them without a normal map
        void findTextureDirections(std::span<Vertex> card)
        {
            const Spt::Vector3 side = card[1].mPosition - card[0].mPosition;
            const Spt::Vector3 otherSide = card[2].mPosition - card[0].mPosition;
            const auto across = [&](std::size_t corner, float Spt::Vector2::* axis) {
                return card[corner].mTextureCoordinates.*axis - card[0].mTextureCoordinates.*axis;
            };
            const float sideU = across(1, &Spt::Vector2::mX);
            const float sideV = across(1, &Spt::Vector2::mY);
            const float otherU = across(2, &Spt::Vector2::mX);
            const float otherV = across(2, &Spt::Vector2::mY);
            const float mirror = sideU * otherV - otherU * sideV < 0 ? -1.f : 1.f;
            const Spt::Vector3 tangent
                = unitVectorOr((side * otherV - otherSide * sideV) * mirror, { .mX = 1, .mY = 0, .mZ = 0 });
            const Spt::Vector3 binormal
                = unitVectorOr((otherSide * sideU - side * otherU) * mirror, { .mX = 0, .mY = 1, .mZ = 0 });
            for (Vertex& vertex : card)
            {
                vertex.mTangent = tangent;
                vertex.mBinormal = binormal;
            }
        }

        void layInPlane(
            std::span<Vertex> card, const Spt::Quad& corners, std::span<const Spt::LeafWindAndCorner> numbers)
        {
            for (std::size_t i = 0; i < card.size(); ++i)
            {
                const auto corner = static_cast<std::size_t>(numbers[i].mCornerAndColour) % sCornerCount;
                card[i].mPosition = { .mX = corners.at(corner).mX, .mY = corners.at(corner).mY, .mZ = 0 };
                card[i].mNormal = { .mX = 0, .mY = 0, .mZ = 1 };
            }
        }

        void addVertex(NifPart& part, const Vertex& vertex)
        {
            part.mPositions.push_back(vertex.mPosition);
            part.mNormals.push_back(vertex.mNormal);
            part.mDirectionsOfV.push_back(vertex.mBinormal);
            part.mDirectionsOfU.push_back(vertex.mTangent);
            part.mTextureCoordinates.push_back(vertex.mTextureCoordinates);
            part.mShades.push_back(vertex.mShade);
        }

        template <class Number>
        using Triangle = std::array<Number, 3>;

        bool continuesStrip(const std::vector<std::uint16_t>& strip, const Triangle<std::uint16_t>& triangle)
        {
            const std::size_t last = strip.size() - 1;
            const bool isNextTurned = strip.size() % 2 == 1;
            return triangle[0] == strip[isNextTurned ? last : last - 1]
                && triangle[1] == strip[isNextTurned ? last - 1 : last];
        }

        template <class Corners>
        void turnCorners(Corners& corners)
        {
            std::ranges::rotate(corners, corners.begin() + 1);
        }

        bool addToStrip(std::vector<std::uint16_t>& strip, Triangle<std::uint16_t> triangle)
        {
            const std::size_t stripTurns = strip.size() == triangle.size() ? triangle.size() : 1;
            for (std::size_t i = 0; i < stripTurns; ++i)
            {
                for (std::size_t j = 0; j < triangle.size(); ++j)
                {
                    if (continuesStrip(strip, triangle))
                    {
                        strip.push_back(triangle[2]);
                        return true;
                    }
                    turnCorners(triangle);
                }
                if (stripTurns > 1)
                    turnCorners(strip);
            }
            return false;
        }

        void addBranches(
            std::vector<NifObject>& objects, const TreeScene& scene, const DrawnPart& drawn, const Part& part)
        {
            const std::optional<Spt::BranchTextures> textures = Spt::getBranchTextures(scene.getTree().mFile);
            if (!textures.has_value())
                throw std::runtime_error("a NIF needs the name of the bark's texture, and the tree has none");
            NifPart empty;
            empty.mName = "Branches";
            empty.mTexture = toLowerCase(textures->mColour);
            for (NifPart& split : splitIntoParts(empty, drawn.mVertices, part.mTriangles))
                objects.emplace_back(std::move(split));
        }

        void addLeaves(std::vector<NifObject>& objects, const TreeScene& scene, const DrawnPart& drawn,
            const Part& part, std::size_t lodNumber, NifLeaves leaves)
        {
            NifPart empty;
            empty.mName = "Leaves";
            empty.mTexture = toLowerCase(scene.getLeafTexture());
            empty.mKeepsAlphaAbove = static_cast<std::uint8_t>(drawn.mAlphaTest);
            std::vector<Vertex> vertices = drawn.mVertices;
            const std::size_t leafCount = vertices.size() / sCornerCount;
            const auto cardOf
                = [&](std::size_t leaf) { return std::span(vertices).subspan(leaf * sCornerCount, sCornerCount); };
            if (leaves == NifLeaves::Fixed)
            {
                for (std::size_t i = 0; i < leafCount; ++i)
                    findTextureDirections(cardOf(i));
                for (NifPart& split : splitIntoParts(empty, vertices, part.mTriangles))
                    objects.emplace_back(std::move(split));
                return;
            }

            const Spt::Tree& tree = scene.getTree().mTree;
            const Spt::LeafLod& lod = tree.mLeafLods[lodNumber];
            const Spt::LeafMesh mesh
                = Spt::makeLeafMesh(tree, lodNumber, Spt::turnsLeafTextureOver(scene.getTree().mFile));
            const std::size_t numbersPerCard = part.mTriangles.size() / leafCount;
            const std::span trianglesOfFirst = std::span(part.mTriangles).first(numbersPerCard);
            for (std::size_t i = 0; i < leafCount; ++i)
            {
                const Spt::Leaf& leaf = lod.mLeaves[i];
                layInPlane(cardOf(i), lod.mCornersByMapEntry.at(static_cast<std::size_t>(leaf.mMapEntry)),
                    std::span(mesh.mWindAndCorners).subspan(i * sCornerCount, sCornerCount));
                findTextureDirections(cardOf(i));
                for (NifPart& card : splitIntoParts(empty, cardOf(i), trianglesOfFirst))
                    objects.emplace_back(NifBillboard{ .mCentre = leaf.mCentre, .mPart = std::move(card) });
            }
        }
    }

    std::vector<std::vector<std::uint16_t>> makeStrips(std::span<const std::uint16_t> triangles)
    {
        constexpr std::size_t cornerCount = 3;
        std::vector<std::vector<std::uint16_t>> strips;
        for (std::size_t i = 0; i + cornerCount <= triangles.size(); i += cornerCount)
        {
            const Triangle<std::uint16_t> triangle{ triangles[i], triangles[i + 1], triangles[i + 2] };
            if (strips.empty() || !addToStrip(strips.back(), triangle))
                strips.emplace_back(triangle.begin(), triangle.end());
        }
        return strips;
    }

    std::vector<NifPart> splitIntoParts(
        const NifPart& empty, std::span<const Vertex> vertices, std::span<const std::uint32_t> triangles)
    {
        constexpr std::size_t cornerCount = 3;
        constexpr std::size_t mostTriangles = sNifPartLimit - 2; // one strip of them has two more vertices
        std::vector<NifPart> parts;
        std::unordered_map<std::uint32_t, std::uint16_t> newNumbers;
        std::vector<std::uint16_t> renumbered;
        const auto finish = [&] {
            if (renumbered.empty())
                return;
            parts.back().mStrips = makeStrips(renumbered);
            renumbered.clear();
            newNumbers.clear();
        };
        for (std::size_t i = 0; i + cornerCount <= triangles.size(); i += cornerCount)
        {
            if (newNumbers.size() + cornerCount > sNifPartLimit || renumbered.size() == mostTriangles * cornerCount)
                finish();
            if (renumbered.empty())
                parts.push_back(empty);
            for (const std::uint32_t vertex : triangles.subspan(i, cornerCount))
            {
                const auto [found, isNew]
                    = newNumbers.try_emplace(vertex, static_cast<std::uint16_t>(newNumbers.size()));
                if (isNew)
                    addVertex(parts.back(), vertices[vertex]);
                renumbered.push_back(found->second);
            }
        }
        finish();
        return parts;
    }

    std::vector<NifObject> makeNifObjects(
        const TreeScene& scene, const OrbitCamera& camera, const FrameSettings& settings, NifLeaves leaves)
    {
        if (scene.getTree().mGame != Spt::Game::Oblivion)
            throw std::runtime_error("a NIF can only be saved with Oblivion's rules");
        if (leaves == NifLeaves::Turning && isTurned(settings.mRotation))
            throw std::runtime_error("a NIF with turning leaves can't have a rotation");
        const Frame frame = scene.makeFrame(camera, {}, settings);
        std::vector<NifObject> objects;
        for (std::size_t i = 0; i < frame.mParts.size(); ++i)
        {
            const DrawnPart& drawn = frame.mParts[i];
            const Part& part = scene.getModel().mParts[i];
            if (!drawn.mIsVisible)
                continue;
            if (scene.findBranchLod(i).has_value())
                addBranches(objects, scene, drawn, part);
            else if (const std::optional<std::size_t> lod = scene.findLeafLod(i))
                addLeaves(objects, scene, drawn, part, *lod, leaves);
        }
        if (objects.empty())
            throw std::runtime_error("there are no branches or leaves to save at this LOD");
        return objects;
    }
}
