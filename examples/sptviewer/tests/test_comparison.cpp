// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "distanttreescene.hpp"
#include "files.hpp"
#include "fogdistance.hpp"
#include "loadedtree.hpp"
#include "madeupblock.hpp"
#include "madeupfile.hpp"
#include "mipmaps.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "sampletree.hpp"
#include "scene.hpp"
#include "steadywind.hpp"
#include "treescene.hpp"
#include "vectors.hpp"

#include <spt/game.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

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
        std::optional<float> mBillboardDistance = std::nullopt;
        SptViewer::Ground mGround = SptViewer::Ground::None;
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
        camera.fit(bounds.mMinimum, bounds.mMaximum);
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
        settings.mLight.mBackground = {};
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

    std::shared_ptr<const SptViewer::Texture> makePixel(
        std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha = 255)
    {
        return std::make_shared<const SptViewer::Texture>(
            SptViewer::Texture{ { .mWidth = 1, .mHeight = 1, .mPixels = { red, green, blue, alpha } } });
    }

    Spt::ColourWithAlpha readPixel(const SptViewer::Texture& texture)
    {
        const std::vector<std::uint8_t>& pixels = texture.front().mPixels;
        const auto share = [&](std::size_t channel) { return static_cast<float>(pixels.at(channel)) / 255; };
        return { .mColour = { .mX = share(0), .mY = share(1), .mZ = share(2) }, .mAlpha = share(3) };
    }

    TEST_P(EachRenderer, ShadesTheSunAsTheLibraryDoes)
    {
        const SptViewer::TreeScene scene(SptViewer::growForGame(SptTest::makeSampleTree(), {}), {});
        SptViewer::Model model = scene.getModel();
        const SptViewer::Material material{ .mColour = makePixel(120, 110, 100),
            .mNormal = makePixel(140, 120, 250, 204),
            .mCanopyPattern = makePixel(40, 90, 140),
            .mCanopyMask = makePixel(180, 180, 180) };
        for (SptViewer::Part& part : model.mParts)
            if (part.mMaterial.mShading == SptViewer::Shading::PerPixel)
                part.mMaterial = material;

        const Spt::Vector3 target{ .mX = 1500, .mY = -1500, .mZ = 0 }; // on the ground, away from the tree
        SptViewer::OrbitCamera camera;
        camera.setAngles(30, 60);
        camera.setTarget(target);
        camera.setDistance(300);
        const SptViewer::Surface surface{ .mWidth = sSide, .mHeight = sSide, .mIsWindow = false, .mTitle = "" };
        try
        {
            const std::unique_ptr<SptViewer::Renderer> renderer = GetParam().mMake(surface);
            for (const bool hasShadow : { false, true })
            {
                SptViewer::FrameSettings settings;
                settings.mLod = SptViewer::FixedLod{};
                settings.mGround = hasShadow ? SptViewer::Ground::WithCanopyShadow : SptViewer::Ground::Plain;
                SptViewer::Frame frame = scene.makeFrame(camera, {}, settings);
                frame.mLighting.mHasHighlights = true;
                frame.mLighting.mSunHighlightFactor = 0.2f;
                const SptViewer::Image drawn = drawWith(*renderer, model, frame);

                Spt::BranchTexels texels{ .mTexture = readPixel(*material.mColour),
                    .mNormalMap = readPixel(*material.mNormal) };
                if (hasShadow)
                {
                    texels.mShadowMap = readPixel(*material.mCanopyPattern).mColour;
                    texels.mShadowMask = readPixel(*material.mCanopyMask).mColour.mX;
                }
                const Spt::ColourWithAlpha expected = Spt::shadeBranch({ .mPosition = target,
                                                                           .mTangent = { .mX = 1, .mY = 0, .mZ = 0 },
                                                                           .mBinormal = { .mX = 0, .mY = 1, .mZ = 0 },
                                                                           .mNormal = { .mX = 0, .mY = 0, .mZ = 1 } },
                    texels,
                    { .mAmbientColour = frame.mLighting.mAmbientColour,
                        .mUnitVectorToSun = frame.mLighting.mUnitVectorToSun,
                        .mSunColour = frame.mLighting.mSunColour,
                        .mNearby = {} },
                    frame.mCamera.mPosition, std::nullopt, { .mSunHighlightFactor = 0.2f });
                constexpr std::size_t middle = 4 * (std::size_t{ sSide } * sSide / 2 + sSide / 2);
                EXPECT_NEAR(drawn.mPixels.at(middle), 255 * expected.mColour.mX, 1.5f);
                EXPECT_NEAR(drawn.mPixels.at(middle + 1), 255 * expected.mColour.mY, 1.5f);
                EXPECT_NEAR(drawn.mPixels.at(middle + 2), 255 * expected.mColour.mZ, 1.5f);
                EXPECT_LT(expected.mColour.mX, 1);
            }
        }
        catch (const SptViewer::NoGraphics& reason)
        {
            GTEST_SKIP() << reason.what();
        }
    }

    TEST_P(EachRenderer, FogsTheGroundByItsClipSpaceLength)
    {
        const SptViewer::TreeScene scene(SptViewer::growForGame(SptTest::makeSampleTree(), {}), {});
        constexpr std::uint32_t width = 2 * sSide;
        SptViewer::OrbitCamera camera;
        camera.setAngles(30, 40);
        camera.setTarget({ .mX = 1500, .mY = -1500, .mZ = 0 }); // on the ground, away from the tree
        camera.setDistance(300);
        camera.setVerticalFieldOfView(30);
        camera.setAspectRatio(static_cast<float>(width) / sSide);
        SptViewer::FrameSettings settings;
        settings.mLod = SptViewer::FixedLod{};
        settings.mGround = SptViewer::Ground::Plain;
        settings.mLight.mAmbientColour = {};
        settings.mLight.mSunColour = {};
        settings.mLight.mFog
            = { .mRange = { .mStart = 100, .mEnd = 1500 }, .mPower = 1.5f, .mColour = { .mX = 1, .mY = 1, .mZ = 1 } };
        const SptViewer::Frame frame = scene.makeFrame(camera, {}, settings);
        const SptViewer::Surface surface{ .mWidth = width, .mHeight = sSide, .mIsWindow = false, .mTitle = "" };
        try
        {
            const std::unique_ptr<SptViewer::Renderer> renderer = GetParam().mMake(surface);
            EXPECT_EQ(renderer->getAspectRatio(), frame.mCamera.mAspectRatio);
            const SptViewer::Image drawn = drawWith(*renderer, scene.getModel(), frame);
            const SptViewer::CameraAxes axes = camera.getAxes();
            const float halfHeight = std::tan(frame.mCamera.mVerticalFieldOfView / 2);
            const float halfWidth = halfHeight * frame.mCamera.mAspectRatio;
            for (const std::uint32_t column : { 5u, width / 2, width - 5 })
                for (const std::uint32_t row : { 5u, sSide / 2, sSide - 5 })
                {
                    SCOPED_TRACE(std::to_string(column) + ", " + std::to_string(row));
                    const float across = 2 * (static_cast<float>(column) + 0.5f) / width - 1;
                    const float upward = 1 - 2 * (static_cast<float>(row) + 0.5f) / sSide;
                    const Spt::Vector3 ray
                        = SptViewer::difference(SptViewer::sum(SptViewer::scaled(axes.mRight, across * halfWidth),
                                                    SptViewer::scaled(axes.mUp, upward * halfHeight)),
                            axes.mBackward);
                    const Spt::Vector3& eye = frame.mCamera.mPosition;
                    const Spt::Vector3 ground = SptViewer::sum(eye, SptViewer::scaled(ray, -eye.mZ / ray.mZ));
                    const float expected
                        = Spt::getFogAmount(SptViewer::getFogDistance(ground, frame.mCamera), *settings.mLight.mFog);
                    EXPECT_GT(expected, 0);
                    EXPECT_LT(expected, 1);
                    EXPECT_NEAR(drawn.mPixels.at(4 * (std::size_t{ row } * width + column)), 255 * expected, 1.5f);
                }
        }
        catch (const SptViewer::NoGraphics& reason)
        {
            GTEST_SKIP() << reason.what();
        }
    }

    TEST_P(EachRenderer, DoesNotRepeatTheCanopyMask)
    {
        const SptViewer::TreeScene scene(SptViewer::growForGame(SptTest::makeSampleTree(), {}), {});
        SptViewer::Model model = scene.getModel();
        SptViewer::Image darkAtTheEdges{ .mWidth = 4, .mHeight = 1, .mPixels = {} };
        for (const std::uint8_t texel :
            { std::uint8_t{ 255 }, std::uint8_t{ 0 }, std::uint8_t{ 0 }, std::uint8_t{ 255 } })
            darkAtTheEdges.mPixels.insert(darkAtTheEdges.mPixels.end(), 4, texel);
        for (SptViewer::Part& part : model.mParts)
        {
            part.mMaterial.mCanopyPattern = makePixel(0, 0, 0);
            part.mMaterial.mCanopyMask
                = std::make_shared<const SptViewer::Texture>(SptViewer::Texture{ darkAtTheEdges });
        }
        SptViewer::OrbitCamera camera;
        camera.setAngles(30, 60);
        camera.setTarget({ .mX = 1500, .mY = -1500, .mZ = 0 }); // on the ground, away from the tree
        camera.setDistance(300);
        SptViewer::FrameSettings settings;
        settings.mLod = SptViewer::FixedLod{};
        settings.mGround = SptViewer::Ground::WithCanopyShadow;
        SptViewer::Frame frame = scene.makeFrame(camera, {}, settings);
        const SptViewer::Surface surface{ .mWidth = sSide, .mHeight = sSide, .mIsWindow = false, .mTitle = "" };
        try
        {
            const std::unique_ptr<SptViewer::Renderer> renderer = GetParam().mMake(surface);
            const auto drawAt = [&](float across) {
                for (SptViewer::DrawnPart& part : frame.mParts)
                    for (SptViewer::Vertex& vertex : part.mVertices)
                        vertex.mCanopy.mMask = { .mX = across, .mY = 0.5f };
                return drawWith(*renderer, model, frame);
            };
            const SptViewer::Image edge = drawAt(1);
            constexpr std::size_t middle = std::size_t{ sSide } * sSide / 2 + sSide / 2;
            EXPECT_GT(differenceAt(edge, drawAt(0.5f), middle), 50);
            EXPECT_EQ(differenceAt(edge, drawAt(1.5f), middle), 0);
            EXPECT_EQ(differenceAt(edge, drawAt(-0.5f), middle), 0);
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
        camera.fit(scene->getBounds().mMinimum, scene->getBounds().mMaximum);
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
            View{ .mName = "Billboard", .mLod = SptViewer::LodLevel{ .mLevel = 0 }, .mBillboardDistance = 2000 },
            View{ .mName = "FadingBillboard",
                .mLod = SptViewer::LodLevel{ .mLevel = 0 },
                .mHasFog = true,
                .mBillboardDistance = 12000 },
            View{ .mName = "NormalMap", .mZoom = 0.3f, .mHasNormalMap = true },
            View{ .mName = "PlainGround", .mPitch = 15, .mZoom = 3, .mGround = SptViewer::Ground::Plain },
            View{ .mName = "CanopyShadow", .mPitch = 15, .mZoom = 3, .mGround = SptViewer::Ground::WithCanopyShadow },
            View{ .mName = "CanopyShadowInWindAndFog",
                .mGame = Spt::Game::Fallout3,
                .mPitch = 15,
                .mZoom = 2,
                .mWindSpeed = 0.6f,
                .mHasFog = true,
                .mGround = SptViewer::Ground::WithCanopyShadow },
            View{ .mName = "CanopyShadowOnANormalMap",
                .mZoom = 0.3f,
                .mHasNormalMap = true,
                .mGround = SptViewer::Ground::WithCanopyShadow }),
        [](const testing::TestParamInfo<View>& view) { return view.param.mName; });

    TEST_P(RendererComparison, BothDrawTheSame)
    {
        const View& view = GetParam();
        // The sample tree grows down, below the ground
        const SptViewer::TreeSettings rules{ .mGame = view.mGame };
        const SptViewer::TreeScene scene(view.mGround == SptViewer::Ground::None
                ? SptViewer::growForGame(SptTest::makeSampleTree(), rules)
                : SptViewer::growForGame(SptTest::madeUpFileWith(""), rules),
            {}, { .mBillboardSize = Spt::Vector2{ .mX = 900, .mY = 1200 } });
        SptViewer::OrbitCamera camera;
        camera.setAngles(view.mYaw, view.mPitch);
        const Spt::Bounds& bounds = scene.getTree().mTree.mBounds;
        camera.fit(bounds.mMinimum, bounds.mMaximum);
        camera.zoom(view.mZoom);
        SptViewer::SteadyWind wind;
        wind.advance(1.5, view.mWindSpeed, view.mGame);
        SptViewer::FrameSettings settings;
        settings.mLod = view.mLod;
        settings.mGround = view.mGround;
        if (view.mBillboardDistance.has_value())
        {
            const float side = *view.mBillboardDistance / 2;
            settings.mBillboardSize = { .mX = side, .mY = side };
            camera.setTarget({ .mX = 0, .mY = 0, .mZ = side / 2 });
            camera.setDistance(*view.mBillboardDistance);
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
