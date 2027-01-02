// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "loadedtree.hpp"
#include "nifwriter.hpp"
#include "options.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "sampletree.hpp"
#include "scene.hpp"
#include "treenif.hpp"
#include "treescene.hpp"
#include "vectors.hpp"

#include <spt/game.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace
{
    using SptViewer::NifBillboard;
    using SptViewer::NifLeaves;
    using SptViewer::NifObject;
    using SptViewer::NifPart;
    using SptViewer::TreeScene;

    using Triangle = std::array<std::uint16_t, 3>;

    Triangle withLowestFirst(Triangle triangle)
    {
        std::ranges::rotate(triangle, std::ranges::min_element(triangle));
        return triangle;
    }

    std::vector<Triangle> getTriangles(const std::vector<std::vector<std::uint16_t>>& strips)
    {
        std::vector<Triangle> triangles;
        for (const std::vector<std::uint16_t>& strip : strips)
            for (std::size_t i = 2; i < strip.size(); ++i)
                triangles.push_back(withLowestFirst(i % 2 == 0 ? Triangle{ strip[i - 2], strip[i - 1], strip[i] }
                                                               : Triangle{ strip[i - 1], strip[i - 2], strip[i] }));
        return triangles;
    }

    TEST(MakeStrips, KeepsEveryTriangleAndItsFront)
    {
        const std::vector<std::uint16_t> triangles{ 3, 1, 2, 0, 1, 3, /**/ 7, 5, 6, 4, 5, 7, /**/ 8, 9, 10, 10, 9, 11,
            10, 11, 12, /**/ 10, 12, 11 };
        const std::vector<std::vector<std::uint16_t>> strips = SptViewer::makeStrips(triangles);
        EXPECT_EQ(strips.size(), 3u);
        std::vector<Triangle> expected;
        for (std::size_t i = 0; i < triangles.size(); i += 3)
            expected.push_back(withLowestFirst({ triangles[i], triangles[i + 1], triangles[i + 2] }));
        EXPECT_EQ(getTriangles(strips), expected);
    }

    TEST(SplitIntoParts, KeepsEveryTriangleOfALargePart)
    {
        constexpr std::uint32_t triangleCount = 150'000;
        std::vector<SptViewer::Vertex> vertices(triangleCount + 2);
        for (std::size_t i = 0; i < vertices.size(); ++i)
            vertices[i].mPosition.mX = static_cast<float>(i);
        std::vector<std::uint32_t> triangles;
        for (std::uint32_t i = 0; i < triangleCount; ++i)
            triangles.insert(triangles.end(), { i, i + 1, i + 2 });

        NifPart empty;
        empty.mName = "Large";
        std::vector<std::uint32_t> found;
        const std::vector<NifPart> parts = SptViewer::splitIntoParts(empty, vertices, triangles);
        EXPECT_EQ(parts.size(), 3u);
        for (const NifPart& part : parts)
        {
            EXPECT_EQ(part.mName, "Large");
            EXPECT_NO_THROW(SptViewer::makeNif(std::vector<NifObject>{ part }));
            for (const Triangle& triangle : getTriangles(part.mStrips))
                for (const std::uint16_t vertex : triangle)
                    found.push_back(static_cast<std::uint32_t>(part.mPositions.at(vertex).mX));
        }
        EXPECT_EQ(found, triangles);
    }

    TreeScene makeScene(Spt::Game game = Spt::Game::Oblivion)
    {
        Spt::TreeFile file = SptTest::makeSampleTree();
        file.mProperties.mBranchTexture = R"(C:\Trees\Bark.tga)";
        return { SptViewer::growForGame(file, { .mGame = game }),
            { .mFolder = {}, .mLeafIcon = "Oak.dds", .mTreeName = "tree" } };
    }

    SptViewer::OrbitCamera fitTo(const TreeScene& scene)
    {
        SptViewer::OrbitCamera camera;
        camera.fit(scene.getBounds().mMinimum, scene.getBounds().mMaximum);
        return camera;
    }

    SptViewer::FrameSettings atLod(const SptViewer::LodSetting& lod)
    {
        SptViewer::FrameSettings settings;
        settings.mLod = lod;
        return settings;
    }

    void expectNear(const Spt::Vector3& found, const Spt::Vector3& expected, float tolerance)
    {
        EXPECT_LE(SptViewer::getLength(found - expected), tolerance);
    }

    TEST(MakeNifObjects, TakesWhatTheCameraSees)
    {
        const TreeScene scene = makeScene();
        const SptViewer::FrameSettings settings = atLod(SptViewer::FixedLod{ .mLod = 0 });
        const std::vector<NifObject> objects
            = SptViewer::makeNifObjects(scene, fitTo(scene), settings, NifLeaves::Fixed);
        ASSERT_EQ(objects.size(), 2u);
        const auto& branches = std::get<NifPart>(objects[0]);
        EXPECT_EQ(branches.mTexture, R"(textures\trees\branches\bark.dds)");
        EXPECT_FALSE(branches.mKeepsAlphaAbove.has_value());
        const auto& leaves = std::get<NifPart>(objects[1]);
        EXPECT_EQ(leaves.mTexture, R"(textures\trees\leaves\oak.dds)");
        EXPECT_EQ(leaves.mKeepsAlphaAbove, 84);

        const SptViewer::Frame frame = scene.makeFrame(fitTo(scene), {}, settings);
        for (std::size_t i = 0; i < frame.mParts.size(); ++i)
        {
            const bool isBranch = scene.findBranchLod(i).has_value();
            if (!frame.mParts[i].mIsVisible || (!isBranch && !scene.findLeafLod(i).has_value()))
                continue;
            const NifPart& saved = isBranch ? branches : leaves;
            std::vector<float> expected;
            for (const std::uint32_t vertex : scene.getModel().mParts[i].mTriangles)
                expected.push_back(SptViewer::getLength(frame.mParts[i].mVertices[vertex].mPosition));
            std::vector<float> found;
            for (const Triangle& triangle : getTriangles(saved.mStrips))
                for (const std::uint16_t vertex : triangle)
                    found.push_back(SptViewer::getLength(saved.mPositions[vertex]));
            std::ranges::sort(expected);
            std::ranges::sort(found);
            EXPECT_EQ(found, expected);
        }
        EXPECT_LT(std::ranges::min(branches.mShades), 1);
        EXPECT_LT(std::ranges::min(leaves.mShades), 1);
    }

    TEST(MakeNifObjects, SavesTheTreeAtRestAsItGrew)
    {
        const TreeScene scene = makeScene();
        const std::vector<NifObject> objects
            = SptViewer::makeNifObjects(scene, fitTo(scene), atLod(SptViewer::FixedLod{ .mLod = 0 }), NifLeaves::Fixed);
        const auto& branches = std::get<NifPart>(objects.at(0));
        const Spt::Geometry& grown = scene.getTree().mTree.mBranches;
        for (std::size_t i = 0; i < branches.mPositions.size(); ++i)
        {
            const Spt::Vector3& position = branches.mPositions[i];
            const auto isSame = [&](std::size_t vertex) {
                return SptViewer::getLength(grown.mPositions[vertex] - position) == 0
                    && grown.mTextureCoordinates[vertex].mY == branches.mTextureCoordinates[i].mY
                    && SptViewer::getLength(grown.mBinormals[vertex] - branches.mDirectionsOfV[i]) == 0
                    && SptViewer::getLength(grown.mTangents[vertex] - branches.mDirectionsOfU[i]) == 0;
            };
            bool isFound = false;
            for (std::size_t vertex = 0; vertex < grown.mPositions.size(); ++vertex)
                isFound = isFound || isSame(vertex);
            EXPECT_TRUE(isFound) << i;
        }
    }

    TEST(MakeNifObjects, TurningLeavesLookTheSameFromThisCamera)
    {
        const TreeScene scene = makeScene();
        const SptViewer::OrbitCamera camera = fitTo(scene);
        const SptViewer::FrameSettings settings = atLod(SptViewer::FixedLod{ .mLod = 0 });
        const std::vector<NifObject> fixed = SptViewer::makeNifObjects(scene, camera, settings, NifLeaves::Fixed);
        const std::vector<NifObject> turning = SptViewer::makeNifObjects(scene, camera, settings, NifLeaves::Turning);
        const auto& expected = std::get<NifPart>(fixed.back());
        const SptViewer::CameraAxes axes = camera.getAxes();

        ASSERT_EQ(turning.size(), 1 + scene.getTree().mTree.mLeafLods.front().mLeaves.size());
        std::size_t vertex = 0;
        for (const NifObject& object : std::span(turning).subspan(1))
        {
            const auto& [centre, card] = std::get<NifBillboard>(object);
            EXPECT_EQ(card.mStrips.size(), 1u);
            EXPECT_EQ(card.mKeepsAlphaAbove, 84);
            const auto inWorld = [&](const Spt::Vector3& vector) {
                return axes.mRight * vector.mX + axes.mUp * vector.mY + axes.mBackward * vector.mZ;
            };
            for (std::size_t i = 0; i < card.mPositions.size(); ++i, ++vertex)
            {
                expectNear(centre + inWorld(card.mPositions[i]), expected.mPositions.at(vertex), 1e-2f);
                expectNear(inWorld(card.mDirectionsOfU[i]), expected.mDirectionsOfU[vertex], 1e-2f);
                expectNear(inWorld(card.mDirectionsOfV[i]), expected.mDirectionsOfV[vertex], 1e-2f);
                EXPECT_EQ(card.mTextureCoordinates[i].mY, expected.mTextureCoordinates[vertex].mY);
                EXPECT_EQ(card.mShades[i], expected.mShades[vertex]);
            }
        }
        EXPECT_EQ(vertex, expected.mPositions.size());
    }

    TEST(MakeNifObjects, LeavesKnowWhereTheirTextureRuns)
    {
        const TreeScene scene = makeScene();
        const std::vector<NifObject> objects
            = SptViewer::makeNifObjects(scene, fitTo(scene), atLod(SptViewer::FixedLod{ .mLod = 0 }), NifLeaves::Fixed);
        const auto& leaves = std::get<NifPart>(objects.back());
        ASSERT_FALSE(leaves.mPositions.empty());
        for (std::size_t i = 1; i < leaves.mPositions.size(); ++i)
        {
            if (i % 4 == 0)
                continue;
            const Spt::Vector3 edge = leaves.mPositions[i] - leaves.mPositions[i - 1];
            const float acrossU = leaves.mTextureCoordinates[i].mX - leaves.mTextureCoordinates[i - 1].mX;
            const float acrossV = leaves.mTextureCoordinates[i].mY - leaves.mTextureCoordinates[i - 1].mY;
            if (acrossV == 0 && acrossU != 0)
            {
                EXPECT_GT(SptViewer::dot(edge, leaves.mDirectionsOfU[i]) * acrossU, 0);
            }
            if (acrossU == 0 && acrossV != 0)
            {
                EXPECT_GT(SptViewer::dot(edge, leaves.mDirectionsOfV[i]) * acrossV, 0);
            }
        }
    }

    TEST(MakeNifObjects, RefusesWhatANifCannotShow)
    {
        const TreeScene scene = makeScene();
        const SptViewer::OrbitCamera camera = fitTo(scene);
        SptViewer::FrameSettings turned;
        turned.mRotation = Spt::makeReferenceRotation({ .mX = 0, .mY = 0, .mZ = 1 });
        EXPECT_NO_THROW(SptViewer::makeNifObjects(scene, camera, turned, NifLeaves::Fixed));
        EXPECT_THROW(SptViewer::makeNifObjects(scene, camera, turned, NifLeaves::Turning), std::runtime_error);

        const SptViewer::FrameSettings onlyBillboard = atLod(SptViewer::LodLevel{ .mLevel = 0 });
        EXPECT_THROW(SptViewer::makeNifObjects(scene, camera, onlyBillboard, NifLeaves::Fixed), std::runtime_error);

        const TreeScene otherGame = makeScene(Spt::Game::Fallout3);
        EXPECT_THROW(SptViewer::makeNifObjects(otherGame, camera, {}, NifLeaves::Fixed), std::runtime_error);

        const TreeScene withoutBark(SptViewer::growForGame(SptTest::makeSampleTree(), {}), {});
        EXPECT_THROW(SptViewer::makeNifObjects(withoutBark, camera, {}, NifLeaves::Fixed), std::runtime_error);
    }
}
