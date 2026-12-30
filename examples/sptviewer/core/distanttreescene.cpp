// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "distanttreescene.hpp"

#include "ddsreader.hpp"
#include "files.hpp"
#include "lowercase.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "standintextures.hpp"
#include "texturefolder.hpp"
#include "vectors.hpp"

#include <spt/games/distanttrees.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/skyrimdistanttrees.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace SptViewer
{
    namespace
    {
        Spt::Bounds findBounds(std::span<const Vertex> vertices)
        {
            Spt::Vector3 lowest = vertices.front().mPosition;
            Spt::Vector3 highest = lowest;
            for (const Vertex& vertex : vertices)
                for (float Spt::Vector3::* const axis : { &Spt::Vector3::mX, &Spt::Vector3::mY, &Spt::Vector3::mZ })
                {
                    lowest.*axis = std::min(lowest.*axis, vertex.mPosition.*axis);
                    highest.*axis = std::max(highest.*axis, vertex.mPosition.*axis);
                }
            return { .mMinimum = lowest, .mMaximum = highest, .mRadius = getLength(difference(highest, lowest)) / 2 };
        }

        Texture makeStandInAtlas(std::span<const Spt::DistantTreeType> types)
        {
            std::vector<Spt::Quad> rectangles;
            for (const Spt::DistantTreeType& type : types)
            {
                const std::array<Spt::Vector2, 8> corners = Spt::makeCrossedQuads(type).mTextureCoordinates;
                rectangles.push_back({ corners[0], corners[1], corners[2], corners[3] });
            }
            return makeStandInTrees(rectangles);
        }

        // The game compares capitals only, and archives keep their file names in lower case
        std::string withCapitalsOfDlc4(const std::string& worldspace)
        {
            return toLowerCase(worldspace).starts_with("dlc4") ? "DLC4" + worldspace.substr(4) : worldspace;
        }

        std::string getAtlas(DistantTreeGame game, std::string_view worldspace)
        {
            return game == DistantTreeGame::Skyrim ? Spt::getSkyrimDistantTreeAtlas(worldspace)
                                                   : Spt::getDistantTreeAtlas(worldspace);
        }

        Spt::Vector3 getLight(DistantTreeGame game, const SceneLight& light)
        {
            if (game == DistantTreeGame::Skyrim)
                return Spt::lightSkyrimDistantTrees(light.mUnitVectorToSun.mZ, light.mSunColour, light.mAmbientColour);
            return Spt::lightCrossedQuads({ .mTravelDirection = scaled(light.mUnitVectorToSun, -1),
                .mColour = light.mSunColour,
                .mAmbientColour = light.mAmbientColour });
        }

        float getFogAmount(DistantTreeGame game, float distance, const Spt::Fog& fog)
        {
            const Spt::FogRange& range = fog.mRange;
            if (game == DistantTreeGame::Fallout3)
                return Spt::getDistantTreeFogAmount(distance, range.mStart, range.mEnd, fog.mPower);
            const float length = range.mEnd - range.mStart;
            return Spt::getSkyrimFogAmount(distance,
                { .mScale = 1 / length,
                    .mOffset = range.mStart / length,
                    .mPower = fog.mPower,
                    .mNearColour = fog.mColour,
                    .mFarColour = fog.mColour });
        }
    }

    DistantTreeScene::DistantTreeScene(std::span<const Spt::DistantTreeType> types,
        std::span<const Spt::DistantTreeGroup> groups, DistantTreeGame game, std::string_view worldspace,
        const std::optional<TextureFolder>& textures)
        : mGame(game)
    {
        std::vector<std::uint32_t> triangles;
        for (const Spt::DistantTreeGroup& group : groups)
        {
            if (group.mType < 0 || static_cast<std::size_t>(group.mType) >= types.size())
                continue;
            const Spt::CrossedQuads quads = Spt::makeCrossedQuads(types[static_cast<std::size_t>(group.mType)]);
            for (const Spt::DistantTree& tree : group.mTrees)
            {
                const Spt::CrossedQuads placed = Spt::placeDistantTree(quads, tree);
                const auto firstVertex = static_cast<std::uint32_t>(mVertices.size());
                for (std::size_t i = 0; i < placed.mPositions.size(); ++i)
                {
                    Vertex vertex;
                    vertex.mPosition = placed.mPositions.at(i);
                    vertex.mTextureCoordinates = placed.mTextureCoordinates.at(i);
                    if (!isFinite(vertex.mPosition))
                        throw std::runtime_error("the block has corners that aren't numbers");
                    mVertices.push_back(vertex);
                }
                for (const std::uint16_t corner : Spt::sCrossedQuadsTriangles)
                    triangles.push_back(firstVertex + corner);
            }
        }
        if (mVertices.empty())
            throw std::runtime_error("the block has no trees");
        mBounds = findBounds(mVertices);

        Material material{ .mShading = Shading::PerVertex, .mColour = nullptr, .mNormal = nullptr };
        if (textures.has_value())
            if (std::optional<DdsTexture> atlas = textures->load(getAtlas(game, worldspace), mTextureProblems))
                material.mColour = std::make_shared<const Texture>(std::move(atlas->mLevels));
        if (material.mColour == nullptr)
            material.mColour = std::make_shared<const Texture>(makeStandInAtlas(types));
        mModel.mParts.push_back(
            { .mMaterial = std::move(material), .mVertexCount = mVertices.size(), .mTriangles = std::move(triangles) });
    }

    Frame DistantTreeScene::makeFrame(
        const OrbitCamera& camera, const Spt::DrivenWind& /*wind*/, const FrameSettings& settings) const
    {
        const SceneLight& light = settings.mLight;
        const Spt::Vector3 middle = scaled(sum(mBounds.mMinimum, mBounds.mMaximum), 0.5f);
        const float shift = getLength(difference(middle, camera.getTarget()));
        Frame frame{ .mCamera = camera.makeCamera(mBounds.mRadius + shift + 1),
            .mLighting = { .mAmbientColour = light.mAmbientColour,
                .mUnitVectorToSun = light.mUnitVectorToSun,
                .mSunColour = light.mSunColour,
                .mFog = light.mFog,
                .mHasHighlights = false },
            .mBackground = light.mBackground,
            .mParts = {} };

        DrawnPart part{ .mAlphaTest = Spt::sCrossedQuadsKeepAlphaAbove, .mVertices = mVertices };
        const Spt::Vector3 shownLight = getLight(mGame, light);
        for (Vertex& vertex : part.mVertices)
        {
            vertex.mLight = shownLight;
            if (light.mFog.has_value())
                vertex.mFogAmount = getFogAmount(
                    mGame, getLength(difference(vertex.mPosition, frame.mCamera.mPosition)), *light.mFog);
        }
        frame.mParts.push_back(std::move(part));
        return frame;
    }

    std::unique_ptr<DistantTreeScene> loadDistantTreeBlock(
        const std::filesystem::path& block, const std::optional<TextureFolder>& textures)
    {
        const std::vector<Spt::DistantTreeGroup> groups = Spt::readDistantTreeBlock(readFile(block));
        const DistantTreeGame game = getDistantTreeGame(block).value_or(DistantTreeGame::Fallout3);
        const std::string name = block.filename().string();
        const std::string worldspace = name.substr(0, name.find('.'));
        const std::string listName = game == DistantTreeGame::Skyrim ? worldspace + ".lst" : "TreeTypes.lst";
        const std::filesystem::path folder = block.has_parent_path() ? block.parent_path() : ".";
        const std::optional<std::filesystem::path> list = TextureFolder(folder).find(listName);
        if (!list.has_value())
            throw std::runtime_error("there is no " + listName + " next to it");
        return std::make_unique<DistantTreeScene>(Spt::readDistantTreeTypes(readFile(*list)), groups, game,
            game == DistantTreeGame::Fallout3 ? withCapitalsOfDlc4(worldspace) : worldspace, textures);
    }
}
