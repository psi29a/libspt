// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ddswriter.hpp"
#include "distanttreescene.hpp"
#include "files.hpp"
#include "madeupblock.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "sptwriter.hpp"
#include "temporaryfolder.hpp"
#include "texturefolder.hpp"

#include <spt/game.hpp>
#include <spt/games/distanttrees.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    using SptViewer::DistantTreeScene;
    using SptViewer::Vertex;

    SptViewer::Frame drawFrom(const DistantTreeScene& scene, const SptViewer::FrameSettings& settings)
    {
        SptViewer::OrbitCamera camera;
        camera.fit(scene.getBounds().mMinimum, scene.getBounds().mMaximum);
        return scene.makeFrame(camera, {}, settings);
    }

    TEST(DistantTreeScene, DrawsEveryTreeOfTheListedTypes)
    {
        const std::unique_ptr<DistantTreeScene> scene = SptViewerTest::makeMadeUpScene();
        ASSERT_EQ(scene->getModel().mParts.size(), 1u);
        const SptViewer::Part& part = scene->getModel().mParts.front();
        EXPECT_EQ(part.mVertexCount, 3u * 8);
        EXPECT_EQ(part.mTriangles.size(), 3u * 12);
        EXPECT_EQ(std::ranges::max(part.mTriangles), part.mVertexCount - 1);

        const SptViewer::Frame frame = drawFrom(*scene, {});
        ASSERT_EQ(frame.mParts.size(), 1u);
        EXPECT_EQ(frame.mParts.front().mAlphaTest, 128);
        const std::vector<Vertex>& vertices = frame.mParts.front().mVertices;
        ASSERT_EQ(vertices.size(), part.mVertexCount);
        EXPECT_EQ(vertices.front().mPosition.mX, 1000 - 200);
        EXPECT_EQ(vertices.front().mPosition.mY, 2000);
        EXPECT_EQ(vertices.front().mPosition.mZ, 50 + 900);
        EXPECT_EQ(vertices.front().mFogAmount, 0);
        const Spt::CrossedQuads last = Spt::placeDistantTree(
            Spt::makeCrossedQuads(SptViewerTest::makeMadeUpTypes()[1]), SptViewerTest::makeMadeUpGroups()[1].mTrees[0]);
        EXPECT_EQ(vertices.back().mPosition.mX, last.mPositions.back().mX);
        EXPECT_EQ(vertices.back().mTextureCoordinates.mX, 1);
        EXPECT_EQ(scene->getBounds().mMaximum.mZ, 1.5f * 900);
    }

    TEST(DistantTreeScene, LightsAllTreesAlikeAndFogsThemByDistance)
    {
        const std::unique_ptr<DistantTreeScene> scene = SptViewerTest::makeMadeUpScene();
        SptViewer::FrameSettings settings;
        settings.mLight.mFog = { .mRange = { .mStart = 0, .mEnd = 20000 }, .mPower = 1, .mColour = {} };
        const std::vector<Vertex> vertices = drawFrom(*scene, settings).mParts.front().mVertices;
        const SptViewer::SceneLight& light = settings.mLight;
        for (const Vertex& vertex : vertices)
            EXPECT_NEAR(
                vertex.mLight.mX, light.mAmbientColour.mX + light.mUnitVectorToSun.mZ * light.mSunColour.mX, 1e-6f);
        const auto [least, most] = std::ranges::minmax(vertices, {}, &Vertex::mFogAmount);
        EXPECT_GT(least.mFogAmount, 0);
        EXPECT_GT(most.mFogAmount, least.mFogAmount);
    }

    TEST(DistantTreeScene, KnowsThePathOfTheSunInFallout3Only)
    {
        EXPECT_EQ(SptViewerTest::makeMadeUpScene()->getGameOfSun(), Spt::Game::Fallout3);
        EXPECT_FALSE(SptViewerTest::makeMadeUpScene(SptViewer::DistantTreeGame::Skyrim)->getGameOfSun().has_value());
    }

    TEST(DistantTreeScene, RefusesABlockWithNothingToDraw)
    {
        std::vector<Spt::DistantTreeGroup> groups = SptViewerTest::makeMadeUpGroups();
        EXPECT_THROW(DistantTreeScene({}, groups, SptViewer::DistantTreeGame::Fallout3, "madeup", std::nullopt),
            std::runtime_error);
        groups.front().mTrees.front().mPosition.mX = std::numeric_limits<float>::quiet_NaN();
        EXPECT_THROW(DistantTreeScene(SptViewerTest::makeMadeUpTypes(), groups, SptViewer::DistantTreeGame::Fallout3,
                         "madeup", std::nullopt),
            std::runtime_error);
    }

    TEST(DistantTreeScene, DrawsAStandInForEachTypeOfTheAtlas)
    {
        const std::unique_ptr<DistantTreeScene> scene = SptViewerTest::makeMadeUpScene();
        const SptViewer::Image& atlas = scene->getModel().mParts.front().mMaterial.mColour->front();
        const auto alphaAt = [&](float across, float down) {
            const auto x = static_cast<std::size_t>(across * static_cast<float>(atlas.mWidth));
            const auto y = static_cast<std::size_t>(down * static_cast<float>(atlas.mHeight));
            return atlas.mPixels.at(4 * (y * atlas.mWidth + x) + 3);
        };
        EXPECT_EQ(alphaAt(0.25f, 0.4f), 255);
        EXPECT_EQ(alphaAt(0.75f, 0.4f), 255);
        EXPECT_EQ(alphaAt(0.5f, 0.4f), 0);
    }

    TEST(DistantTreeScene, LightsSkyrimsTreesWithoutALimit)
    {
        SptViewer::FrameSettings settings;
        settings.mLight.mSunColour.mX = 2;
        settings.mLight.mFog = { .mRange = { .mStart = 1000, .mEnd = 9000 }, .mPower = 2, .mColour = {} };
        const auto verticesIn = [&](SptViewer::DistantTreeGame game) {
            return drawFrom(*SptViewerTest::makeMadeUpScene(game), settings).mParts.front().mVertices;
        };
        const std::vector<Vertex> skyrim = verticesIn(SptViewer::DistantTreeGame::Skyrim);
        const std::vector<Vertex> fallout3 = verticesIn(SptViewer::DistantTreeGame::Fallout3);
        ASSERT_EQ(skyrim.size(), fallout3.size());
        const SptViewer::SceneLight& light = settings.mLight;
        for (std::size_t i = 0; i < skyrim.size(); ++i)
        {
            EXPECT_EQ(fallout3[i].mLight.mX, 1);
            EXPECT_NEAR(skyrim[i].mLight.mX, light.mAmbientColour.mX + 2 * light.mUnitVectorToSun.mZ, 1e-6f);
            EXPECT_GT(skyrim[i].mFogAmount, 0);
            EXPECT_NEAR(skyrim[i].mFogAmount, fallout3[i].mFogAmount, 1e-6f);
        }
    }

    TEST(LoadDistantTreeBlock, NeedsTheListOfTypesNextToIt)
    {
        const SptViewerTest::TemporaryFolder folder;
        const std::filesystem::path block = folder.getPath() / "madeup.level8.x0.y0.dtl";
        SptViewerTest::writeMadeUpBlock(folder.getPath(), block.filename().string());
        EXPECT_EQ(SptViewer::loadDistantTreeBlock(block, std::nullopt)->getModel().mParts.front().mVertexCount, 24u);
        std::filesystem::remove(folder.getPath() / "treetypes.LST");
        EXPECT_THROW(SptViewer::loadDistantTreeBlock(block, std::nullopt), std::runtime_error);
    }

    TEST(LoadDistantTreeBlock, TakesTheAtlasOfItsWorldspaceInAnyCase)
    {
        const SptViewerTest::TemporaryFolder folder;
        const std::filesystem::path textures = folder.getPath() / "textures" / "landscape" / "trees";
        std::filesystem::create_directories(textures);
        SptTest::SptWriter dds = SptViewerTest::startDds({ .mCompression = "DXT5" });
        SptViewer::writeFile(textures / "treeswamplod.dds", dds.number(0).number(0).number(0).number(0).data());
        const auto widthOfAtlas = [&](const std::string& name) {
            SptViewerTest::writeMadeUpBlock(folder.getPath(), name);
            return SptViewer::loadDistantTreeBlock(folder.getPath() / name, SptViewer::TextureFolder(folder.getPath()))
                ->getModel()
                .mParts.front()
                .mMaterial.mColour->front()
                .mWidth;
        };
        EXPECT_EQ(widthOfAtlas("dlc4madeup.level8.x0.y0.dtl"), 4u);
        EXPECT_GT(widthOfAtlas("madeup.level8.x0.y0.dtl"), 4u);
    }

    TEST(LoadDistantTreeBlock, TakesTheListAndAtlasOfSkyrimsWorldspace)
    {
        const SptViewerTest::TemporaryFolder folder;
        const std::filesystem::path textures = folder.getPath() / "textures" / "terrain" / "madeup" / "trees";
        std::filesystem::create_directories(textures);
        SptTest::SptWriter dds = SptViewerTest::startDds({ .mCompression = "DXT5" });
        SptViewer::writeFile(textures / "madeuptreelod.dds", dds.number(0).number(0).number(0).number(0).data());
        const std::filesystem::path block = folder.getPath() / "MadeUp.4.0.-4.btt";
        SptViewerTest::writeMadeUpBlock(folder.getPath(), block.filename().string(), "madeup.lst");
        const std::unique_ptr<DistantTreeScene> scene
            = SptViewer::loadDistantTreeBlock(block, SptViewer::TextureFolder(folder.getPath()));
        EXPECT_EQ(scene->getModel().mParts.front().mMaterial.mColour->front().mWidth, 4u);
        std::filesystem::rename(folder.getPath() / "madeup.lst", folder.getPath() / "TreeTypes.lst");
        EXPECT_THROW(SptViewer::loadDistantTreeBlock(block, std::nullopt), std::runtime_error);
    }
}
