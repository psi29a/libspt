// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "canopyground.hpp"
#include "ddswriter.hpp"
#include "files.hpp"
#include "loadedtree.hpp"
#include "madeupfile.hpp"
#include "oraclefile.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "sampletree.hpp"
#include "scene.hpp"
#include "sptwriter.hpp"
#include "steadywind.hpp"
#include "temporaryfolder.hpp"
#include "texturefolder.hpp"
#include "treescene.hpp"
#include "vectors.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/lodchoice.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    using SptViewer::DrawnPart;
    using SptViewer::Frame;
    using SptViewer::TreeScene;
    using SptViewer::Vertex;

    TreeScene makeSampleScene(Spt::Game game = Spt::Game::Oblivion)
    {
        return { SptViewer::growForGame(SptTest::makeSampleTree(), { .mGame = game }), {} };
    }

    SptViewer::OrbitCamera fitTo(const TreeScene& scene)
    {
        SptViewer::OrbitCamera camera;
        const Spt::Bounds& bounds = scene.getTree().mTree.mBounds;
        camera.fit(bounds.mMinimum, bounds.mMaximum);
        return camera;
    }

    SptViewer::FrameSettings atLod(const SptViewer::LodSetting& lod)
    {
        SptViewer::FrameSettings settings;
        settings.mLod = lod;
        return settings;
    }

    std::vector<std::size_t> visiblePartsOf(const Frame& frame, const TreeScene& scene, SptViewer::Shading shading)
    {
        std::vector<std::size_t> visible;
        for (std::size_t i = 0; i < frame.mParts.size(); ++i)
            if (frame.mParts[i].mIsVisible && scene.getModel().mParts[i].mMaterial.mShading == shading)
                visible.push_back(i);
        return visible;
    }

    void expectFits(const Frame& frame, const TreeScene& scene)
    {
        const std::vector<SptViewer::Part>& parts = scene.getModel().mParts;
        ASSERT_EQ(frame.mParts.size(), parts.size());
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            EXPECT_FALSE(parts[i].mTriangles.empty());
            EXPECT_EQ(parts[i].mTriangles.size() % 3, 0u);
            EXPECT_LT(std::ranges::max(parts[i].mTriangles), parts[i].mVertexCount);
            const DrawnPart& drawn = frame.mParts[i];
            EXPECT_EQ(drawn.mVertices.size(), drawn.mIsVisible ? parts[i].mVertexCount : 0u);
            for (const Vertex& vertex : drawn.mVertices)
                ASSERT_TRUE(SptViewer::isFinite(vertex.mPosition) && SptViewer::isFinite(vertex.mNormal)
                    && SptViewer::isFinite(vertex.mLight));
        }
    }

    TEST(TreeScene, DrawsTheMostDetailedLodsUpClose)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            const Frame frame = scene.makeFrame(fitTo(scene), {}, {});
            expectFits(frame, scene);
            EXPECT_EQ(visiblePartsOf(frame, scene, SptViewer::Shading::PerPixel), std::vector<std::size_t>{ 0 });
            const std::vector<std::size_t> leaves = visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex);
            ASSERT_EQ(leaves.size(), 1u);
            EXPECT_EQ(
                frame.mParts[leaves[0]].mVertices.size(), 4 * scene.getTree().mTree.mLeafLods.front().mLeaves.size());
            EXPECT_EQ(frame.mParts[leaves[0]].mAlphaTest, 84.f);
        }
    }

    TEST(TreeScene, KeepsTheTrianglesOfTheStrips)
    {
        const TreeScene scene = makeSampleScene();
        const Frame frame = scene.makeFrame(fitTo(scene), {}, {});
        const Spt::Geometry& branches = scene.getTree().mTree.mBranches;
        const Spt::TriangleStrip& strip = branches.mLodStrips.front();
        const std::vector<std::uint32_t>& triangles = scene.getModel().mParts.front().mTriangles;
        std::size_t next = 0;
        for (std::size_t i = 2; i < strip.size(); ++i)
        {
            if (strip[i] == strip[i - 1] || strip[i] == strip[i - 2] || strip[i - 1] == strip[i - 2])
                continue;
            const std::size_t first = i % 2 == 0 ? i - 2 : i - 1;
            const Spt::Vector3& drawn = frame.mParts.front().mVertices[triangles.at(next)].mPosition;
            EXPECT_EQ(drawn.mX, branches.mPositions[strip[first]].mX);
            EXPECT_EQ(drawn.mZ, branches.mPositions[strip[first]].mZ);
            next += 3;
        }
        EXPECT_EQ(next, triangles.size());
    }

    TEST(TreeScene, TurnsLeafCardsToTheCamera)
    {
        const TreeScene scene = makeSampleScene();
        SptViewer::OrbitCamera camera = fitTo(scene);
        camera.setAngles(75, 20);
        const Frame frame = scene.makeFrame(camera, {}, {});
        const std::size_t part = visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex).at(0);
        const std::vector<Vertex>& vertices = frame.mParts[part].mVertices;
        const Spt::LeafLod& lod = scene.getTree().mTree.mLeafLods.front();
        const Spt::Quad& corners = lod.mCornersByMapEntry.at(static_cast<std::size_t>(lod.mLeaves[0].mMapEntry));
        const auto [right, up, backward] = camera.getAxes();
        constexpr std::size_t cornerOfFirstVertex = 2;
        const Spt::Vector3 offset = SptViewer::difference(vertices[0].mPosition, lod.mLeaves[0].mCentre);
        EXPECT_NEAR(SptViewer::dot(offset, right), corners.at(cornerOfFirstVertex).mX, 1e-3f);
        EXPECT_NEAR(SptViewer::dot(offset, up), corners.at(cornerOfFirstVertex).mY, 1e-3f);
        EXPECT_NEAR(SptViewer::dot(offset, backward), 0, 1e-3f);
    }

    TEST(TreeScene, RustleTurnsACardAboutTheVerticalAndRockInItsPlane)
    {
        const TreeScene scene = makeSampleScene();
        SptViewer::OrbitCamera camera = fitTo(scene);
        camera.setAngles(0, 0);
        const auto offsetWith = [&](const Spt::DrivenWind& wind) {
            const Frame frame = scene.makeFrame(camera, wind, {});
            const std::size_t part = visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex).at(0);
            return SptViewer::difference(
                frame.mParts[part].mVertices[0].mPosition, scene.getTree().mTree.mLeafLods.front().mLeaves[0].mCentre);
        };
        Spt::DrivenWind rustle;
        rustle.mRustleAmount = 0.5f;
        rustle.mRustleTime = 0.5f;
        Spt::DrivenWind rock;
        rock.mRockAmount = 0.5f;
        rock.mRockTime = 0.5f;
        const Spt::Vector3 still = offsetWith({});
        const Spt::Vector3 rustled = offsetWith(rustle);
        const Spt::Vector3 rocked = offsetWith(rock);
        EXPECT_NEAR(rustled.mZ, still.mZ, 1e-3f);
        EXPECT_GT(std::abs(rustled.mY), 1e-2f);
        EXPECT_NEAR(rocked.mY, 0, 1e-3f);
        EXPECT_GT(std::abs(rocked.mZ - still.mZ), 1e-2f);
        EXPECT_NEAR(SptViewer::getLength(rocked), SptViewer::getLength(still), 1e-2f);
    }

    TEST(TreeScene, DrawsTwoLeafLodsWhileTheyFade)
    {
        const TreeScene scene = makeSampleScene();
        const Frame frame = scene.makeFrame(fitTo(scene), {}, atLod(SptViewer::LodLevel{ .mLevel = 0.74f }));
        expectFits(frame, scene);
        const std::vector<std::size_t> leaves = visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex);
        ASSERT_EQ(leaves.size(), 2u);
        const Spt::LodChoice expected = Spt::chooseLods(scene.getTree().mFile, 0.74f, true, Spt::Game::Oblivion);
        EXPECT_EQ(frame.mParts[leaves[0]].mAlphaTest, expected.mLeaves.at(0).mAlphaTest);
        EXPECT_EQ(frame.mParts[leaves[1]].mAlphaTest, expected.mLeaves.at(1).mAlphaTest);
    }

    SptViewer::FrameSettings farAway()
    {
        SptViewer::FrameSettings settings = atLod(SptViewer::LodLevel{ .mLevel = 0 });
        settings.mBillboardSize = { .mX = 900, .mY = 1200 };
        return settings;
    }

    SptViewer::OrbitCamera inDistantLand()
    {
        SptViewer::OrbitCamera camera;
        camera.setAngles(75, 0);
        camera.setDistance(12000);
        return camera;
    }

    const DrawnPart& onlyVisiblePartOf(const Frame& frame)
    {
        if (std::ranges::count_if(frame.mParts, &DrawnPart::mIsVisible) != 1)
            throw std::runtime_error("not exactly one visible part");
        return *std::ranges::find_if(frame.mParts, &DrawnPart::mIsVisible);
    }

    void expectCard(const DrawnPart& billboard, const SptViewer::OrbitCamera& camera, float side)
    {
        ASSERT_EQ(billboard.mVertices.size(), 4u);
        const Vertex& lowerCorner = billboard.mVertices.front();
        const Vertex& upperCorner = billboard.mVertices.at(2);
        const Spt::Vector3 right = camera.getAxes().mRight;
        EXPECT_EQ(lowerCorner.mPosition.mZ, 0);
        EXPECT_FLOAT_EQ(upperCorner.mPosition.mZ, side);
        EXPECT_NEAR(SptViewer::dot(lowerCorner.mPosition, right), -side / 2, 0.1f);
        EXPECT_NEAR(SptViewer::dot(upperCorner.mPosition, right), side / 2, 0.1f);
        EXPECT_EQ(lowerCorner.mTextureCoordinates.mX, 1); // the game's pictures are mirrored
        EXPECT_EQ(upperCorner.mTextureCoordinates.mX, 0);
    }

    TEST(TreeScene, ShowsAFixedLodWithoutABillboard)
    {
        const TreeScene scene = makeSampleScene();
        const Frame last = scene.makeFrame(fitTo(scene), {}, atLod(SptViewer::FixedLod{ .mLod = 99 }));
        EXPECT_TRUE(last.mParts.back().mIsVisible);
        EXPECT_FALSE(last.mParts.front().mIsVisible);
    }

    TEST(TreeScene, OnlyLeavesSmallTreesOutOfOblivionsDistantLand)
    {
        SptViewer::FrameSettings small = farAway();
        small.mBillboardSize = { .mX = 200, .mY = 350 };
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            SptViewer::OrbitCamera camera;
            camera.setDistance(3000);
            expectCard(onlyVisiblePartOf(scene.makeFrame(camera, {}, small)), camera, 350);
        }
        const Frame distant = makeSampleScene().makeFrame(inDistantLand(), {}, small);
        EXPECT_TRUE(std::ranges::none_of(distant.mParts, &DrawnPart::mIsVisible));
    }

    TEST(TreeScene, EndsTheLodsWithABillboardLitLikeFlatGround)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            SptViewer::OrbitCamera camera;
            camera.setAngles(0, 0);
            camera.setDistance(3000);
            SptViewer::FrameSettings settings = farAway();
            settings.mLight.mUnitVectorToSun = { .mX = 0.6f, .mY = 0, .mZ = 0.8f };
            const Frame frame = scene.makeFrame(camera, {}, settings);
            expectFits(frame, scene);
            const DrawnPart& billboard = onlyVisiblePartOf(frame);
            expectCard(billboard, camera, 1200);
            EXPECT_EQ(billboard.mAlphaTest, 84);
            EXPECT_EQ(billboard.mMipmapBias, game == Spt::Game::Oblivion ? -0.25f : 0);
            const float sunlightDimmer = game == Spt::Game::Oblivion ? 1.3f : 1.5f;
            const SptViewer::SceneLight& light = settings.mLight;
            EXPECT_NEAR(billboard.mVertices.front().mLight.mX,
                light.mAmbientColour.mX + 0.85f * 0.8f * sunlightDimmer * light.mSunColour.mX, 1e-3f);
            settings.mLight.mUnitVectorToSun = SptViewer::scaled(settings.mLight.mUnitVectorToSun, -1);
            const Frame atNight = scene.makeFrame(camera, {}, settings);
            EXPECT_EQ(onlyVisiblePartOf(atNight).mVertices.front().mLight.mX, light.mAmbientColour.mX);
        }
    }

    TEST(TreeScene, GivesATreeWithNothingInItABillboardOfTheDefaultSize)
    {
        for (const SptTest::OracleCase& oracle : SptTest::readOracle("spt-malformed"))
        {
            if (oracle.at("case") != "6009 = 0 in level 0")
                continue;
            const TreeScene scene(SptViewer::growForGame(SptTest::madeUpFileWith(oracle.at("edits")), {}), {});
            const SptViewer::OrbitCamera camera = fitTo(scene);
            const Frame frame = scene.makeFrame(camera, {}, atLod(SptViewer::LodLevel{ .mLevel = 0 }));
            EXPECT_TRUE(std::isfinite(frame.mCamera.mFar));
            expectCard(onlyVisiblePartOf(frame), camera, 1400);
            return;
        }
        FAIL() << "the oracle has no such case";
    }

    TEST(TreeScene, DrawsOblivionsDistantBillboardOutsideTheLoadedCells)
    {
        const TreeScene scene = makeSampleScene();
        const SptViewer::OrbitCamera camera = inDistantLand();
        const Frame frame = scene.makeFrame(camera, {}, farAway());
        expectFits(frame, scene);
        const DrawnPart& billboard = onlyVisiblePartOf(frame);
        expectCard(billboard, camera, 1200);
        EXPECT_EQ(billboard.mAlphaTest, 0.45f * 255);
        EXPECT_EQ(billboard.mOpacity, 1);
        EXPECT_EQ(billboard.mMipmapBias, -0.75f);
        const SptViewer::SceneLight light;
        EXPECT_NEAR(billboard.mVertices.front().mLight.mX,
            0.94f * light.mUnitVectorToSun.mZ * 0.97f * light.mSunColour.mX + light.mAmbientColour.mX, 1e-3f);
    }

    TEST(TreeScene, GivesABillboardTheHeightOfTheGrownTreeByDefault)
    {
        Spt::TreeFile file = SptTest::makeSampleTree();
        file.mProperties.mSize = 1000;
        const TreeScene scene(SptViewer::growForGame(file, {}), {});
        const Spt::Bounds& bounds = scene.getTree().mTree.mBounds;
        ASSERT_LT(bounds.mMinimum.mZ, 0);
        const SptViewer::OrbitCamera camera = fitTo(scene);
        const Frame frame = scene.makeFrame(camera, {}, atLod(SptViewer::LodLevel{ .mLevel = 0 }));
        const std::vector<std::size_t> visible = visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex);
        ASSERT_EQ(visible.size(), 1u);
        const std::vector<Vertex>& corners = frame.mParts[visible[0]].mVertices;
        ASSERT_EQ(corners.size(), 4u);
        const float height = bounds.mMaximum.mZ;
        const Spt::Vector3 right = camera.getAxes().mRight;
        EXPECT_EQ(corners.at(0).mPosition.mZ, 0);
        EXPECT_FLOAT_EQ(corners.at(2).mPosition.mZ, height);
        EXPECT_NEAR(SptViewer::dot(corners.at(0).mPosition, right), -height / 2, 0.1f);
        EXPECT_NEAR(SptViewer::dot(corners.at(2).mPosition, right), height / 2, 0.1f);
    }

    TEST(TreeScene, DrawsABillboardOnlyWhereTheLodsReachIt)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            const std::size_t withoutBillboard
                = visiblePartsOf(scene.makeFrame(fitTo(scene), {}, atLod(SptViewer::FixedLod{ .mLod = 0 })), scene,
                    SptViewer::Shading::PerVertex)
                      .size();
            EXPECT_EQ(withoutBillboard, 1u);
            SptViewer::FrameSettings settings = farAway();
            constexpr int steps = 100;
            for (int step = 0; step <= steps; ++step)
            {
                const float level = static_cast<float>(step) / steps;
                settings.mLod = SptViewer::LodLevel{ .mLevel = level };
                const Frame frame = scene.makeFrame(fitTo(scene), {}, settings);
                const Spt::LodChoice choice = Spt::chooseLods(scene.getTree().mFile, level, true, game);
                const bool hasCard = std::ranges::any_of(frame.mParts, [](const DrawnPart& part) {
                    return part.mIsVisible && part.mVertices.size() == 4 && part.mVertices.at(2).mPosition.mZ == 1200;
                });
                EXPECT_EQ(hasCard, choice.mBillboard.has_value() && Spt::isVisible(*choice.mBillboard))
                    << "at LOD level " << level;
            }
        }
    }

    TEST(TreeScene, FadesABillboardBetweenTheMiddleAndTheEndOfTheFog)
    {
        const TreeScene scene = makeSampleScene();
        SptViewer::OrbitCamera camera;
        camera.setAngles(0, 0);
        SptViewer::FrameSettings settings = farAway();
        settings.mLight.mFog = { .mRange = { .mStart = 12000, .mEnd = 20000 }, .mPower = 1, .mColour = {} };
        const auto opacityAt = [&](float distance) {
            camera.setDistance(distance);
            float opacity = 0;
            for (const DrawnPart& part : scene.makeFrame(camera, {}, settings).mParts)
                if (part.mIsVisible)
                    opacity = part.mOpacity;
            return opacity;
        };
        EXPECT_EQ(opacityAt(15900), 1);
        EXPECT_NEAR(opacityAt(18000), 0.5f, 1e-3f);
        EXPECT_EQ(opacityAt(20100), 0);
    }

    SptViewer::FrameSettings onGround(SptViewer::Ground ground, const SptViewer::LodSetting& lod = {})
    {
        SptViewer::FrameSettings settings = atLod(lod);
        settings.mGround = ground;
        return settings;
    }

    std::vector<Vertex> leavesOf(const Frame& frame, const TreeScene& scene)
    {
        const std::vector<std::size_t> visible = visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex);
        return visible.empty() ? std::vector<Vertex>{} : frame.mParts[visible[0]].mVertices;
    }

    std::ptrdiff_t countHiddenCards(const std::vector<Vertex>& leaves)
    {
        std::ptrdiff_t hidden = 0;
        for (std::size_t i = 0; i < leaves.size(); i += 4)
            hidden += SptViewer::getLength(SptViewer::difference(leaves[i].mPosition, leaves.at(i + 2).mPosition)) == 0
                ? 1
                : 0;
        return hidden;
    }

    SptViewer::FrameSettings turned(const Spt::Vector3& angles)
    {
        SptViewer::FrameSettings settings = atLod(SptViewer::FixedLod{ .mLod = 0 });
        settings.mRotation = Spt::makeReferenceRotation(angles);
        return settings;
    }

    TEST(TreeScene, TurnsTheTreeUnderTheSameSun)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            const SptViewer::OrbitCamera camera = fitTo(scene);
            const SptViewer::FrameSettings leaning = turned({ .mX = 0.4f, .mY = -0.3f, .mZ = 0.9f });
            SptViewer::FrameSettings upright = turned({});
            upright.mLight.mUnitVectorToSun
                = Spt::turnFromWorldToTree(leaning.mRotation, leaning.mLight.mUnitVectorToSun);
            const Frame frame = scene.makeFrame(camera, {}, leaning);
            const Frame same = scene.makeFrame(camera, {}, upright);
            expectFits(frame, scene);
            const std::vector<Vertex> leaves = leavesOf(frame, scene);
            const std::vector<Vertex> uprightLeaves = leavesOf(same, scene);
            ASSERT_FALSE(leaves.empty());
            ASSERT_EQ(leaves.size(), uprightLeaves.size());
            for (std::size_t i = 0; i < leaves.size(); ++i)
                EXPECT_NEAR(leaves[i].mLight.mX, uprightLeaves[i].mLight.mX, 1e-5f);
            const std::size_t branches = visiblePartsOf(frame, scene, SptViewer::Shading::PerPixel).at(0);
            for (std::size_t i = 0; i < frame.mParts[branches].mVertices.size(); ++i)
            {
                const Vertex& vertex = frame.mParts[branches].mVertices[i];
                const Vertex& before = same.mParts[branches].mVertices[i];
                const Spt::Vector3 place = Spt::turnFromTreeToWorld(leaning.mRotation, before.mPosition);
                EXPECT_LT(SptViewer::getLength(SptViewer::difference(vertex.mPosition, place)), 1e-2f);
                const Spt::Vector3 normal = Spt::turnFromTreeToWorld(leaning.mRotation, before.mNormal);
                EXPECT_LT(SptViewer::getLength(SptViewer::difference(vertex.mNormal, normal)), 1e-5f);
            }
        }
    }

    TEST(TreeScene, LeansTheBillboardWithTheTree)
    {
        const TreeScene scene = makeSampleScene();
        SptViewer::OrbitCamera camera;
        camera.setAngles(30, 10);
        camera.setDistance(3000);
        SptViewer::FrameSettings settings = farAway();
        const auto cardAt = [&](const Spt::Vector3& angles) {
            settings.mRotation = Spt::makeReferenceRotation(angles);
            return onlyVisiblePartOf(scene.makeFrame(camera, {}, settings)).mVertices;
        };
        const std::vector<Vertex> upright = cardAt({});
        const std::vector<Vertex> turnedOnly = cardAt({ .mX = 0, .mY = 0, .mZ = 2 });
        for (std::size_t i = 0; i < upright.size(); ++i)
            EXPECT_LT(
                SptViewer::getLength(SptViewer::difference(upright[i].mPosition, turnedOnly.at(i).mPosition)), 0.01f);

        const std::vector<Vertex> leaning = cardAt({ .mX = 0.4f, .mY = 0, .mZ = 0 });
        const Spt::Vector3 upward = Spt::turnFromTreeToWorld(settings.mRotation, { .mX = 0, .mY = 0, .mZ = 1200 });
        const Spt::Vector3 edge = SptViewer::difference(leaning.at(1).mPosition, leaning.at(0).mPosition);
        EXPECT_LT(SptViewer::getLength(SptViewer::difference(edge, upward)), 0.01f);
        const Spt::Vector3 across = SptViewer::difference(leaning.at(3).mPosition, leaning.at(0).mPosition);
        EXPECT_NEAR(SptViewer::dot(across, camera.getPosition()) / (1200.f * 3000.f), 0, 1e-5f);
    }

    TEST(TreeScene, HidesTheBacksOfLeavesOnceATreeIsTurnedTooFar)
    {
        const TreeScene scene = makeSampleScene();
        const SptViewer::OrbitCamera camera = fitTo(scene);
        const auto hiddenAt = [&](float degrees) {
            return countHiddenCards(
                leavesOf(scene.makeFrame(
                             camera, {}, turned({ .mX = 0, .mY = 0, .mZ = degrees * std::numbers::pi_v<float> / 180 })),
                    scene));
        };
        const auto cards
            = static_cast<std::ptrdiff_t>(leavesOf(scene.makeFrame(camera, {}, turned({})), scene).size() / 4);
        ASSERT_GT(cards, 0);
        EXPECT_EQ(hiddenAt(0), 0);
        EXPECT_EQ(hiddenAt(30), 0);
        EXPECT_EQ(hiddenAt(180), cards);
        EXPECT_EQ(hiddenAt(330), 0);
    }

    TEST(TreeScene, DrawsGroundOnlyWhenAsked)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            const SptViewer::OrbitCamera camera = fitTo(scene);
            const Frame none = scene.makeFrame(camera, {}, {});
            EXPECT_EQ(visiblePartsOf(none, scene, SptViewer::Shading::PerPixel).size(), 1u);
            const Frame plain = scene.makeFrame(camera, {}, onGround(SptViewer::Ground::Plain));
            expectFits(plain, scene);
            const std::vector<std::size_t> visible = visiblePartsOf(plain, scene, SptViewer::Shading::PerPixel);
            ASSERT_EQ(visible.size(), 2u);
            EXPECT_FALSE(plain.mLighting.mHasCanopyShadow);
            for (const Vertex& corner : plain.mParts[visible[1]].mVertices)
                EXPECT_GT(plain.mCamera.mFar,
                    SptViewer::dot(
                        SptViewer::difference(camera.getPosition(), corner.mPosition), camera.getAxes().mBackward));
        }
    }

    TEST(TreeScene, ShadesGroundAndBranchesByTheirPlaceAfterTheWind)
    {
        const TreeScene scene = makeSampleScene();
        SptViewer::SteadyWind wind;
        wind.advance(1, 0.8f, Spt::Game::Oblivion);
        SptViewer::FrameSettings settings = onGround(SptViewer::Ground::WithCanopyShadow);
        settings.mHourOfDay = 9.3f;
        const Frame frame = scene.makeFrame(fitTo(scene), wind.get(), settings);
        expectFits(frame, scene);
        EXPECT_TRUE(frame.mLighting.mHasCanopyShadow);
        const std::vector<std::size_t> visible = visiblePartsOf(frame, scene, SptViewer::Shading::PerPixel);
        ASSERT_EQ(visible.size(), 2u);
        const Spt::Vector2 offset = Spt::getCanopyPatternOffset(9.3f);
        for (const std::size_t part : visible)
        {
            const SptViewer::Material& material = scene.getModel().mParts[part].mMaterial;
            ASSERT_NE(material.mCanopyPattern, nullptr);
            ASSERT_NE(material.mCanopyMask, nullptr);
            for (const Vertex& vertex : frame.mParts[part].mVertices)
            {
                const Spt::CanopyCoordinates expected
                    = SptViewer::getCanopyCoordinatesAroundTree(vertex.mPosition, offset);
                ASSERT_EQ(vertex.mCanopy.mPattern.mX, expected.mPattern.mX);
                ASSERT_EQ(vertex.mCanopy.mPattern.mY, expected.mPattern.mY);
                ASSERT_EQ(vertex.mCanopy.mMask.mX, expected.mMask.mX);
                ASSERT_EQ(vertex.mCanopy.mMask.mY, expected.mMask.mY);
            }
        }
    }

    TEST(TreeScene, HasNoCanopyShadowWithoutTheGrownTree)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            const Frame frame = scene.makeFrame(
                fitTo(scene), {}, onGround(SptViewer::Ground::WithCanopyShadow, SptViewer::LodLevel{ .mLevel = 0 }));
            EXPECT_FALSE(frame.mLighting.mHasCanopyShadow);
            EXPECT_EQ(visiblePartsOf(frame, scene, SptViewer::Shading::PerPixel).size(), 1u);
        }
    }

    TEST(TreeScene, ShowsTheCapsuleOfAHighTrunk)
    {
        SptViewer::FrameSettings settings;
        settings.mShowsTrunkCapsule = true;
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const TreeScene scene = makeSampleScene(game);
            const SptViewer::OrbitCamera camera = fitTo(scene);
            const Frame shown = scene.makeFrame(camera, {}, settings);
            expectFits(shown, scene);
            const Frame hidden = scene.makeFrame(camera, {}, {});
            const auto isNew = [](const DrawnPart& before, const DrawnPart& after) {
                return !before.mIsVisible && after.mIsVisible;
            };
            const auto [before, after] = std::ranges::mismatch(hidden.mParts, shown.mParts, std::not_fn(isNew));
            ASSERT_NE(after, shown.mParts.end());
            const DrawnPart& capsule = *after;
            const auto [lowest, highest]
                = std::ranges::minmax(capsule.mVertices, {}, [](const Vertex& vertex) { return vertex.mPosition.mZ; });
            EXPECT_NEAR(lowest.mPosition.mZ, 0, 1e-3f);
            EXPECT_NEAR(highest.mPosition.mZ, scene.getTree().mTree.mTrunk.mBareHeight, 1e-3f);
        }
    }

    TEST(TreeScene, HasNoCapsuleForALowTrunk)
    {
        Spt::TreeFile file = SptTest::makeSampleTree();
        file.mProperties.mLevels.front().mFirstChildPosition = 0.05f;
        const TreeScene scene(SptViewer::growForGame(std::move(file), {}), {});
        const SptViewer::OrbitCamera camera = fitTo(scene);
        SptViewer::FrameSettings settings;
        const std::size_t partsWithout
            = visiblePartsOf(scene.makeFrame(camera, {}, settings), scene, SptViewer::Shading::PerVertex).size();
        settings.mShowsTrunkCapsule = true;
        const Frame frame = scene.makeFrame(camera, {}, settings);
        expectFits(frame, scene);
        EXPECT_EQ(visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex).size(), partsWithout);
    }

    TEST(TreeScene, DrawsFronds)
    {
        Spt::TreeFile file = SptTest::makeSampleTree();
        file.mFronds.mEnabled = true;
        const TreeScene scene(SptViewer::growForGame(file, {}), {});
        ASSERT_FALSE(scene.getTree().mTree.mFronds.mPositions.empty());
        const Frame frame = scene.makeFrame(fitTo(scene), {}, {});
        expectFits(frame, scene);
        EXPECT_EQ(visiblePartsOf(frame, scene, SptViewer::Shading::PerVertex).size(), 2u);
    }

    TEST(TreeScene, FogsVertices)
    {
        const TreeScene scene = makeSampleScene();
        SptViewer::FrameSettings settings;
        settings.mLight.mFog = { .mRange = { .mStart = 0, .mEnd = 1 }, .mPower = 1, .mColour = {} };
        const Frame frame = scene.makeFrame(fitTo(scene), {}, settings);
        EXPECT_EQ(frame.mParts.front().mVertices.front().mFogAmount, 1.f);
    }

    TEST(TreeScene, StandInLeavesHaveAShape)
    {
        const TreeScene scene = makeSampleScene();
        const SptViewer::Part& leaves = scene.getModel().mParts.back();
        ASSERT_NE(leaves.mMaterial.mColour, nullptr);
        const SptViewer::Texture& texture = *leaves.mMaterial.mColour;
        EXPECT_EQ(texture.back().mWidth, 1u);
        std::size_t solid = 0;
        for (std::size_t i = 3; i < texture.front().mPixels.size(); i += 4)
            solid += texture.front().mPixels[i] == 255 ? 1u : 0u;
        const std::size_t texels = texture.front().mPixels.size() / 4;
        EXPECT_GT(solid, texels / 10);
        EXPECT_LT(solid, texels * 9 / 10);
    }

    TEST(TreeScene, TakesTexturesFromTheFolder)
    {
        const SptViewerTest::TemporaryFolder folder;
        const auto save = [&](const std::string& place, std::string_view name, std::string_view compression) {
            const std::filesystem::path path = folder.getPath() / "Textures" / "Trees" / place;
            std::filesystem::create_directories(path);
            SptTest::SptWriter dds = SptViewerTest::startDds({ .mCompression = compression });
            SptViewer::writeFile(path / name, dds.number(0).number(0).number(0).number(0).data());
        };
        save("Branches", "bark.dds", "DXT1");
        save("Branches", "bark_n.dds", "DXT5");
        save("Leaves", "oak.dds", "DXT5");
        save("Billboards", "oak.dds", "DXT1");
        save("", "canopyshadow.dds", "DXT1");
        Spt::TreeFile file = SptTest::makeSampleTree();
        file.mProperties.mBranchTexture = R"(C:\Trees\bark.tga)";
        const SptViewer::TextureChoice textures{
            .mFolder = SptViewer::TextureFolder(folder.getPath()), .mLeafIcon = "", .mTreeName = "Oak"
        };
        const TreeScene scene(SptViewer::growForGame(file, {}), textures);
        const std::vector<SptViewer::Part>& parts = scene.getModel().mParts;
        EXPECT_EQ(parts.front().mMaterial.mColour->front().mWidth, 4u);
        ASSERT_NE(parts.front().mMaterial.mNormal, nullptr);
        EXPECT_EQ(parts.front().mMaterial.mCanopyPattern->front().mWidth, 4u);
        EXPECT_EQ(parts.back().mMaterial.mColour->front().mWidth, 4u);
        const Frame far = scene.makeFrame(fitTo(scene), {}, farAway());
        const std::vector<std::size_t> billboard = visiblePartsOf(far, scene, SptViewer::Shading::PerVertex);
        EXPECT_EQ(parts.at(billboard.at(0)).mMaterial.mColour->front().mWidth, 4u);
        EXPECT_TRUE(scene.getTextureProblems().empty());
        EXPECT_TRUE(scene.makeFrame(fitTo(scene), {}, {}).mLighting.mHasHighlights);
        SptViewer::FrameSettings night;
        night.mLight.mSunColour = {};
        EXPECT_FALSE(scene.makeFrame(fitTo(scene), {}, night).mLighting.mHasHighlights);

        const Spt::Bounds& bounds = scene.getTree().mTree.mBounds;
        const float radius = SptViewer::getLength(SptViewer::difference(bounds.mMaximum, bounds.mMinimum)) / 2;
        const auto lightingAt = [&](float distance) {
            SptViewer::OrbitCamera camera = fitTo(scene);
            camera.setDistance(radius + distance);
            return scene.makeFrame(camera, {}, {}).mLighting;
        };
        EXPECT_EQ(lightingAt(400).mSunHighlightFactor, 1);
        EXPECT_NEAR(lightingAt(650).mSunHighlightFactor, 0.5f, 1e-3f);
        EXPECT_TRUE(lightingAt(790).mHasHighlights);
        EXPECT_FALSE(lightingAt(810).mHasHighlights);
    }

    TEST(TreeScene, DrawsNanVectorsOfABranchAsNumbers)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const std::vector<SptTest::OracleCase> oracles = SptTest::readOracle(
                game == Spt::Game::Oblivion ? "spt-spoilt-branch-vertices" : "spt-fo3-spoilt-branch-vertices");
            EXPECT_EQ(oracles.size(), 9u);
            for (const SptTest::OracleCase& oracle : oracles)
            {
                const std::string& spoilt = oracle.at("nan_vector");
                SCOPED_TRACE(spoilt + " " + oracle.at("nan_component"));
                SptViewer::LoadedTree tree = SptViewer::growForGame(SptTest::makeSampleTree(), { .mGame = game });
                Spt::Geometry& branches = tree.mTree.mBranches;
                std::vector<Spt::Vector3>& vectors = spoilt == "normal" ? branches.mNormals
                    : spoilt == "tangent"                               ? branches.mTangents
                                                                        : branches.mBinormals;
                const std::size_t first = branches.mLodStrips.front().front();
                const Spt::Vector3 ownNormal = branches.mNormals.at(first);
                const Spt::Vector3 ownTangent = branches.mTangents.at(first);
                const Spt::Vector3 ownBinormal = branches.mBinormals.at(first);
                Spt::Vector3& vector = vectors.at(first);
                const std::string& component = oracle.at("nan_component");
                (component == "x"          ? vector.mX
                        : component == "y" ? vector.mY
                                           : vector.mZ) = std::numeric_limits<float>::quiet_NaN();

                const TreeScene scene(std::move(tree), {});
                const Vertex vertex = scene.makeFrame(fitTo(scene), {}, {}).mParts.front().mVertices.front();
                const auto expectVector = [](const Spt::Vector3& actual, const Spt::Vector3& expected) {
                    EXPECT_EQ(actual.mX, expected.mX);
                    EXPECT_EQ(actual.mY, expected.mY);
                    EXPECT_EQ(actual.mZ, expected.mZ);
                };
                const Spt::Vector3 gamesNormal{ .mX = SptTest::number(oracle, "normal_x"),
                    .mY = SptTest::number(oracle, "normal_y"),
                    .mZ = SptTest::number(oracle, "normal_z") };
                expectVector(vertex.mNormal, spoilt == "normal" ? gamesNormal : ownNormal);
                expectVector(
                    vertex.mTangent, spoilt == "tangent" ? Spt::Vector3{ .mX = 1, .mY = 0, .mZ = 0 } : ownTangent);
                expectVector(
                    vertex.mBinormal, spoilt == "binormal" ? Spt::Vector3{ .mX = 0, .mY = 1, .mZ = 0 } : ownBinormal);
            }
        }
    }

    TEST(SteadyWind, DependsOnlyOnTheTotalTime)
    {
        SptViewer::SteadyWind once;
        once.advance(2, 0.4f, Spt::Game::Oblivion);
        SptViewer::SteadyWind often;
        for (int i = 0; i < 200; ++i)
            often.advance(0.01, 0.4f, Spt::Game::Oblivion);
        EXPECT_GT(once.get().mRockTime, 0);
        EXPECT_EQ(once.get().mRockTime, often.get().mRockTime);
        EXPECT_EQ(once.get().mAngles[1].mYaw, often.get().mAngles[1].mYaw);
    }

    class BrokenFiles : public testing::TestWithParam<Spt::Game>
    {
    };

    INSTANTIATE_TEST_SUITE_P(, BrokenFiles, testing::Values(Spt::Game::Oblivion, Spt::Game::Fallout3),
        [](const testing::TestParamInfo<Spt::Game>& game) {
            return game.param == Spt::Game::Oblivion ? "Oblivion" : "Fallout3";
        });

    TEST_P(BrokenFiles, GiveAMessageOrAWholeFrame)
    {
        std::size_t grown = 0;
        std::size_t refused = 0;
        SptViewer::SteadyWind wind;
        wind.advance(1, 0.5f, GetParam());
        for (const SptTest::OracleCase& oracle :
            SptTest::readOracle(GetParam() == Spt::Game::Oblivion ? "spt-malformed" : "spt-fo3-malformed"))
        {
            SCOPED_TRACE(oracle.at("case"));
            try
            {
                const TreeScene scene(
                    SptViewer::growForGame(SptTest::madeUpFileWith(oracle.at("edits")), { .mGame = GetParam() }), {});
                for (const float level : { 1.f, 0.7f, 0.4f, 0.1f })
                    expectFits(scene.makeFrame(fitTo(scene), wind.get(), atLod(SptViewer::LodLevel{ .mLevel = level })),
                        scene);
                ++grown;
            }
            catch (const std::exception& error)
            {
                EXPECT_FALSE(std::string_view(error.what()).empty());
                ++refused;
            }
        }
        EXPECT_GT(grown, 100u);
        EXPECT_GT(refused, 10u);
    }
}
