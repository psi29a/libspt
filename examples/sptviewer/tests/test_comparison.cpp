// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "distanttreescene.hpp"
#include "files.hpp"
#include "loadedtree.hpp"
#include "madeupblock.hpp"
#include "mipmaps.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "sampletree.hpp"
#include "scene.hpp"
#include "steadywind.hpp"
#include "treescene.hpp"

#include <spt/game.hpp>
#include <spt/tree.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <ostream>
#include <string>
#include <utility>

namespace
{
    // docs/library/viewer.md, "How the renderers are compared", explains these numbers
    constexpr int sSmallDifference = 3; // of 255
    constexpr double sShareAtEdges = 0.002; // of the tree's pixels
    constexpr std::size_t sPixelsAtEdges = 10; // or this many, for a tree that is small in the picture

    constexpr std::uint32_t sSide = 512;

    struct View
    {
        std::string mName;
        Spt::Game mGame = Spt::Game::Oblivion;
        float mYaw = 30;
        float mPitch = 10;
        float mZoom = 1;
        float mWindSpeed = 0;
        SptViewer::LodSetting mLod = SptViewer::FixedLod{};
        bool mHasFog = false;
        bool mHasNormalMap = false;
        bool mIsBillboard = false;
    };

    std::ostream& operator<<(std::ostream& stream, const View& view)
    {
        return stream << view.mName;
    }

    struct Difference
    {
        std::size_t mTreePixels = 0;
        std::size_t mDifferentPixels = 0;
        int mLargest = 0;
    };

    int differenceAt(const SptViewer::Image& left, const SptViewer::Image& right, std::size_t pixel)
    {
        int largest = 0;
        for (std::size_t channel = 0; channel < 3; ++channel)
            largest = std::max(
                largest, std::abs(left.mPixels.at(4 * pixel + channel) - right.mPixels.at(4 * pixel + channel)));
        return largest;
    }

    // The first pixel of a picture is always the background
    Difference compare(const SptViewer::Image& left, const SptViewer::Image& right)
    {
        Difference difference;
        const auto isTree = [](const SptViewer::Image& image, std::size_t pixel) {
            return !std::equal(image.mPixels.begin(), image.mPixels.begin() + 3,
                image.mPixels.begin() + static_cast<std::ptrdiff_t>(4 * pixel));
        };
        for (std::size_t pixel = 0; pixel < left.mPixels.size() / 4; ++pixel)
        {
            const int here = differenceAt(left, right, pixel);
            difference.mTreePixels += isTree(left, pixel) || isTree(right, pixel) ? 1u : 0u;
            difference.mDifferentPixels += here > sSmallDifference ? 1u : 0u;
            difference.mLargest = std::max(difference.mLargest, here);
        }
        return difference;
    }

    std::shared_ptr<const SptViewer::Texture> makeBumps()
    {
        constexpr std::uint32_t side = 64;
        SptViewer::Image image{ .mWidth = side, .mHeight = side, .mPixels = {} };
        for (std::uint32_t y = 0; y < side; ++y)
            for (std::uint32_t x = 0; x < side; ++x)
                for (const std::uint32_t value : { 64 + 2 * x, 64 + 2 * y, 230u, 128 + 2 * (x ^ y) })
                    image.mPixels.push_back(static_cast<std::uint8_t>(std::min(value, 255u)));
        SptViewer::Texture texture;
        texture.push_back(std::move(image));
        SptViewer::addMissingLevels(texture);
        return std::make_shared<const SptViewer::Texture>(std::move(texture));
    }

    SptViewer::Image drawWith(
        SptViewer::Renderer& renderer, const SptViewer::Model& model, const SptViewer::Frame& frame)
    {
        renderer.setModel(model);
        renderer.draw(frame);
        return renderer.capture();
    }

    std::shared_ptr<const SptViewer::Texture> withoutAlpha(SptViewer::Texture texture)
    {
        for (SptViewer::Image& level : texture)
            for (std::size_t alpha = 3; alpha < level.mPixels.size(); alpha += 4)
                level.mPixels[alpha] = 0;
        return std::make_shared<const SptViewer::Texture>(std::move(texture));
    }

    struct NamedRenderer
    {
        std::string mName;
        std::unique_ptr<SptViewer::Renderer> (*mMake)(const SptViewer::Surface& surface) = nullptr;
    };

    std::ostream& operator<<(std::ostream& stream, const NamedRenderer& renderer)
    {
        return stream << renderer.mName;
    }

    class EachRenderer : public testing::TestWithParam<NamedRenderer>
    {
    };

    INSTANTIATE_TEST_SUITE_P(, EachRenderer,
        testing::Values(NamedRenderer{ .mName = "Osg", .mMake = SptViewer::makeOsgRenderer },
            NamedRenderer{ .mName = "Vsg", .mMake = SptViewer::makeVsgRenderer }),
        [](const testing::TestParamInfo<NamedRenderer>& renderer) { return renderer.param.mName; });

    TEST_P(EachRenderer, DrawsBarkWithoutAnAlphaTest)
    {
        const SptViewer::TreeScene scene(SptViewer::growForGame(SptTest::makeSampleTree(), {}), {});
        SptViewer::OrbitCamera camera;
        const Spt::Bounds& bounds = scene.getTree().mTree.mBounds;
        camera.fit(bounds.mMinimum, bounds.mMaximum, 1);
        const SptViewer::Frame frame = scene.makeFrame(camera, {}, {});
        const SptViewer::Model& opaque = scene.getModel();
        SptViewer::Model transparent = opaque;
        for (SptViewer::Part& part : transparent.mParts)
            if (part.mMaterial.mShading == SptViewer::Shading::PerPixel)
                part.mMaterial.mColour = withoutAlpha(*part.mMaterial.mColour);

        const SptViewer::Surface surface{ .mWidth = sSide, .mHeight = sSide, .mIsWindow = false, .mTitle = "" };
        try
        {
            const std::unique_ptr<SptViewer::Renderer> renderer = GetParam().mMake(surface);
            const SptViewer::Image expected = drawWith(*renderer, opaque, frame);
            const Difference difference = compare(expected, drawWith(*renderer, transparent, frame));
            EXPECT_GT(difference.mTreePixels, 200u);
            EXPECT_EQ(difference.mDifferentPixels, 0u);
        }
        catch (const SptViewer::NoGraphics& reason)
        {
            GTEST_SKIP() << reason.what();
        }
    }

    TEST_P(EachRenderer, BlendsWhatIsNotOpaque)
    {
        const SptViewer::TreeScene scene(SptViewer::growForGame(SptTest::makeSampleTree(), {}), {});
        SptViewer::OrbitCamera camera;
        camera.setTarget({ .mX = 0, .mY = 0, .mZ = 500 });
        camera.setDistance(2000);
        SptViewer::FrameSettings settings;
        settings.mLod = SptViewer::LodLevel{ .mLevel = 0 };
        settings.mBillboardSize = { .mX = 1000, .mY = 1000 };
        SptViewer::Frame frame = scene.makeFrame(camera, {}, settings);
        const SptViewer::Surface surface{ .mWidth = sSide, .mHeight = sSide, .mIsWindow = false, .mTitle = "" };
        try
        {
            const std::unique_ptr<SptViewer::Renderer> renderer = GetParam().mMake(surface);
            const SptViewer::Image opaque = drawWith(*renderer, scene.getModel(), frame);
            constexpr float opacity = 0.25f;
            for (SptViewer::DrawnPart& part : frame.mParts)
                part.mOpacity = opacity;
            const SptViewer::Image faded = drawWith(*renderer, scene.getModel(), frame);
            constexpr std::size_t middle = 4 * (std::size_t{ sSide } * sSide / 2 + sSide / 2);
            for (std::size_t channel = 0; channel < 3; ++channel)
            {
                const auto background = static_cast<float>(opaque.mPixels.at(channel));
                const auto tree = static_cast<float>(opaque.mPixels.at(middle + channel));
                EXPECT_GT(std::abs(tree - background), 20);
                EXPECT_NEAR(faded.mPixels.at(middle + channel), opacity * tree + (1 - opacity) * background, 1.5f);
            }
            EXPECT_EQ(faded.mPixels.at(middle + 3), 255);
        }
        catch (const SptViewer::NoGraphics& reason)
        {
            GTEST_SKIP() << reason.what();
        }
    }

    void expectBothDrawTheSame(const SptViewer::Model& model, const SptViewer::Frame& frame)
    {
        const SptViewer::Surface surface{ .mWidth = sSide, .mHeight = sSide, .mIsWindow = false, .mTitle = "" };
        SptViewer::Image osg;
        SptViewer::Image vsg;
        try
        {
            osg = drawWith(*SptViewer::makeOsgRenderer(surface), model, frame);
            vsg = drawWith(*SptViewer::makeVsgRenderer(surface), model, frame);
        }
        catch (const SptViewer::NoGraphics& reason)
        {
            GTEST_SKIP() << reason.what();
        }

        ASSERT_EQ(osg.mPixels.size(), std::size_t{ sSide } * sSide * 4);
        ASSERT_EQ(vsg.mPixels.size(), osg.mPixels.size());
        const Difference difference = compare(osg, vsg);
        testing::Test::RecordProperty("TreePixels", std::to_string(difference.mTreePixels));
        testing::Test::RecordProperty("DifferentPixels", std::to_string(difference.mDifferentPixels));
        EXPECT_GT(difference.mTreePixels, 200u);
        const auto allowed = static_cast<std::size_t>(sShareAtEdges * static_cast<double>(difference.mTreePixels));
        EXPECT_LE(difference.mDifferentPixels, std::max(allowed, sPixelsAtEdges))
            << "of " << difference.mTreePixels << ", the most by " << difference.mLargest;
    }

    class DistantTreeComparison : public testing::TestWithParam<SptViewer::DistantTreeGame>
    {
    };

    INSTANTIATE_TEST_SUITE_P(, DistantTreeComparison,
        testing::Values(SptViewer::DistantTreeGame::Fallout3, SptViewer::DistantTreeGame::Skyrim),
        [](const testing::TestParamInfo<SptViewer::DistantTreeGame>& game) {
            return game.param == SptViewer::DistantTreeGame::Skyrim ? "Skyrim" : "Fallout3";
        });

    TEST_P(DistantTreeComparison, BothDrawTheSame)
    {
        const std::unique_ptr<SptViewer::DistantTreeScene> scene = SptViewerTest::makeMadeUpScene(GetParam());
        SptViewer::OrbitCamera camera;
        camera.fit(scene->getBounds().mMinimum, scene->getBounds().mMaximum, 1);
        SptViewer::FrameSettings settings;
        settings.mLight.mFog = { .mRange = { .mStart = 0, .mEnd = camera.getDistance() * 1.5f },
            .mPower = 1.5f,
            .mColour = { .mX = 0.8f, .mY = 0.7f, .mZ = 0.6f } };
        expectBothDrawTheSame(scene->getModel(), scene->makeFrame(camera, {}, settings));
    }

    class RendererComparison : public testing::TestWithParam<View>
    {
    };

    INSTANTIATE_TEST_SUITE_P(, RendererComparison,
        testing::Values(View{ .mName = "Plain" }, View{ .mName = "FromAbove", .mYaw = -110, .mPitch = 70 },
            View{ .mName = "UpClose", .mZoom = 0.25f }, View{ .mName = "FarAway", .mZoom = 6 },
            View{ .mName = "Fallout3InWind", .mGame = Spt::Game::Fallout3, .mWindSpeed = 0.6f },
            View{ .mName = "FadingLeaves", .mLod = SptViewer::LodLevel{ .mLevel = 0.74f } },
            View{ .mName = "Fog", .mHasFog = true },
            View{ .mName = "Billboard", .mLod = SptViewer::LodLevel{ .mLevel = 0 }, .mIsBillboard = true },
            View{ .mName = "FadingBillboard",
                .mLod = SptViewer::LodLevel{ .mLevel = 0 },
                .mHasFog = true,
                .mIsBillboard = true },
            View{ .mName = "NormalMap", .mZoom = 0.3f, .mHasNormalMap = true }),
        [](const testing::TestParamInfo<View>& view) { return view.param.mName; });

    TEST_P(RendererComparison, BothDrawTheSame)
    {
        const View& view = GetParam();
        const SptViewer::TreeScene scene(
            SptViewer::growForGame(SptTest::makeSampleTree(), { .mGame = view.mGame }), {});
        SptViewer::OrbitCamera camera;
        camera.setAngles(view.mYaw, view.mPitch);
        const Spt::Bounds& bounds = scene.getTree().mTree.mBounds;
        camera.fit(bounds.mMinimum, bounds.mMaximum, 1);
        camera.zoom(view.mZoom);
        SptViewer::SteadyWind wind;
        wind.advance(1.5, view.mWindSpeed, view.mGame);
        SptViewer::FrameSettings settings;
        settings.mLod = view.mLod;
        if (view.mIsBillboard)
        {
            settings.mBillboardSize = { .mX = 1000, .mY = 1000 };
            camera.setTarget({ .mX = 0, .mY = 0, .mZ = 500 });
            camera.setDistance(2000);
        }
        if (view.mHasFog)
            settings.mLight.mFog = { .mRange = { .mStart = 0, .mEnd = camera.getDistance() * 1.5f },
                .mPower = 1.5f,
                .mColour = { .mX = 0.8f, .mY = 0.7f, .mZ = 0.6f } };
        SptViewer::Model model = scene.getModel();
        SptViewer::Frame frame = scene.makeFrame(camera, wind.get(), settings);
        if (view.mHasNormalMap)
        {
            const std::shared_ptr<const SptViewer::Texture> bumps = makeBumps();
            for (SptViewer::Part& part : model.mParts)
                if (part.mMaterial.mShading == SptViewer::Shading::PerPixel)
                    part.mMaterial.mNormal = bumps;
            frame.mLighting.mHasHighlights = true;
        }

        expectBothDrawTheSame(model, frame);
    }
}
