// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "files.hpp"
#include "madeupblock.hpp"
#include "madeupfile.hpp"
#include "options.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "temporaryfolder.hpp"
#include "viewer.hpp"

#include <spt/game.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace
{
    std::int32_t seedOf(const SptViewer::Viewer& viewer)
    {
        return viewer.getScene()->getGrownTree()->mTree.mSeed;
    }

    struct Record
    {
        std::vector<SptViewer::Surface> mSurfaces;
        std::vector<SptViewer::Model> mModels;
        std::vector<SptViewer::Frame> mFrames;
        std::string mTitle;
        SptViewer::Input mNextInput;
        float mAspectRatio = 1;
    };

    class RecordingRenderer : public SptViewer::Renderer
    {
    public:
        RecordingRenderer(Record& record, const SptViewer::Surface& surface)
            : mRecord(record)
        {
            mRecord.mSurfaces.push_back(surface);
        }

        void setModel(const SptViewer::Model& model) override
        {
            mRecord.mModels.push_back(model);
            mHasDrawnTheModel = false;
        }

        void draw(const SptViewer::Frame& frame) override
        {
            mRecord.mFrames.push_back(frame);
            mHasDrawnTheModel = true;
        }

        SptViewer::Image capture() override
        {
            if (!mHasDrawnTheModel)
                throw std::runtime_error("there is no frame to capture");
            return { .mWidth = 1, .mHeight = 1, .mPixels = { 1, 2, 3, 4 } };
        }

        float getAspectRatio() const override { return mRecord.mAspectRatio; }
        SptViewer::Input takeInput() override { return std::exchange(mRecord.mNextInput, {}); }
        void setTitle(const std::string& title) override { mRecord.mTitle = title; }

    private:
        Record& mRecord;
        bool mHasDrawnTheModel = false;
    };

    class RendererWithoutRoom : public RecordingRenderer
    {
    public:
        using RecordingRenderer::RecordingRenderer;

        void setModel(const SptViewer::Model& /*model*/) override { throw std::runtime_error("no room"); }
    };

    class WorkingFolder
    {
    public:
        explicit WorkingFolder(const std::filesystem::path& folder) { std::filesystem::current_path(folder); }
        WorkingFolder(const WorkingFolder&) = delete;
        WorkingFolder& operator=(const WorkingFolder&) = delete;

        ~WorkingFolder()
        {
            std::error_code ignored;
            std::filesystem::current_path(mPrevious, ignored);
        }

    private:
        std::filesystem::path mPrevious = std::filesystem::current_path();
    };

    class ViewerTest : public testing::Test
    {
    protected:
        ViewerTest()
        {
            SptViewer::writeFile(mFolder.getPath() / "a.spt", SptTest::madeUpFileWith(""));
            SptViewer::writeFile(mFolder.getPath() / "b.spt", "not a tree");
            SptViewer::writeFile(mFolder.getPath() / "c.spt", SptTest::madeUpFileWith(""));
            mOptions.mInput = mFolder.getPath();
            const auto make = [this](const SptViewer::Surface& surface) {
                return std::make_unique<RecordingRenderer>(mRecord, surface);
            };
            mRenderers = { { .mName = "first", .mMake = make }, { .mName = "second", .mMake = make } };
        }

        bool press(SptViewer::Viewer& viewer, SptViewer::Key key, char letter = 0)
        {
            mRecord.mNextInput.mKeys = { { .mKey = key, .mLetter = letter } };
            return viewer.update(0.1);
        }

        bool press(SptViewer::Viewer& viewer, char letter) { return press(viewer, SptViewer::Key::Letter, letter); }

        SptViewerTest::TemporaryFolder mFolder;
        Record mRecord;
        std::vector<SptViewer::RendererChoice> mRenderers;
        SptViewer::Options mOptions;
        std::ostringstream mMessages;
    };

    TEST_F(ViewerTest, BatchSavesEveryTreeThatGrowsAndNamesTheOthers)
    {
        mOptions.mPicture = mFolder.getPath() / "pictures";
        mOptions.mMesh = mFolder.getPath() / "meshes";
        EXPECT_EQ(SptViewer::runBatch(mOptions, mRenderers, mMessages), 1u);
        EXPECT_TRUE(std::filesystem::exists(mFolder.getPath() / "pictures" / "a.png"));
        EXPECT_FALSE(std::filesystem::exists(mFolder.getPath() / "pictures" / "b.png"));
        EXPECT_TRUE(std::filesystem::exists(mFolder.getPath() / "meshes" / "c.txt"));
        EXPECT_NE(mMessages.str().find("b.spt: "), std::string::npos);
        ASSERT_EQ(mRecord.mSurfaces.size(), 1u);
        EXPECT_FALSE(mRecord.mSurfaces.front().mIsWindow);
    }

    TEST_F(ViewerTest, BatchOfMeshesNeedsNoRenderer)
    {
        mOptions.mInput = mFolder.getPath() / "a.spt";
        mOptions.mMesh = mFolder.getPath() / "mesh.txt";
        EXPECT_EQ(SptViewer::runBatch(mOptions, {}, mMessages), 0u);
        EXPECT_TRUE(std::filesystem::exists(mFolder.getPath() / "mesh.txt"));
        mOptions.mNif = mFolder.getPath() / "tree.nif";
        mOptions.mFrame.mLod = SptViewer::FixedLod{ .mLod = 0 };
        EXPECT_EQ(SptViewer::runBatch(mOptions, {}, mMessages), 0u) << mMessages.str();
        EXPECT_TRUE(std::filesystem::exists(mFolder.getPath() / "tree.nif"));
        mOptions.mPicture = mFolder.getPath() / "picture.png";
        EXPECT_THROW(SptViewer::runBatch(mOptions, {}, mMessages), SptViewer::OptionError);
    }

    TEST_F(ViewerTest, BatchNeverReplacesAFileItJustSaved)
    {
        SptViewer::writeFile(mFolder.getPath() / "a.SPT", SptTest::madeUpFileWith(""));
        if (SptViewer::listTrees(mFolder.getPath()).size() < 4)
            GTEST_SKIP() << "a.spt and a.SPT are the same file here";
        mOptions.mMesh = mFolder.getPath() / "meshes";
        EXPECT_EQ(SptViewer::runBatch(mOptions, {}, mMessages), 2u);
        EXPECT_NE(mMessages.str().find("a.txt would replace a file"), std::string::npos);
        EXPECT_EQ(SptViewer::runBatch(mOptions, {}, mMessages), 2u);
    }

    TEST_F(ViewerTest, BatchRefusesOneNameForAMeshAndAPicture)
    {
        mOptions.mInput = mFolder.getPath() / "a.spt";
        mOptions.mMesh = mFolder.getPath() / "same";
        mOptions.mPicture = mFolder.getPath() / "." / "same";
        EXPECT_EQ(SptViewer::runBatch(mOptions, mRenderers, mMessages), 1u);
    }

    TEST_F(ViewerTest, StepsThroughTreesAlsoPastBrokenOnes)
    {
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        ASSERT_NE(viewer.getScene(), nullptr);
        EXPECT_TRUE(press(viewer, SptViewer::Key::Right));
        EXPECT_EQ(viewer.getScene(), nullptr);
        EXPECT_NE(mRecord.mTitle.find("can't be grown"), std::string::npos);
        EXPECT_TRUE(mRecord.mFrames.back().mParts.empty());
        EXPECT_TRUE(press(viewer, SptViewer::Key::Right));
        EXPECT_EQ(viewer.getTreePath().filename(), "c.spt");
        EXPECT_TRUE(press(viewer, SptViewer::Key::Right));
        EXPECT_EQ(viewer.getTreePath().filename(), "a.spt");
        EXPECT_TRUE(press(viewer, SptViewer::Key::Left));
        EXPECT_EQ(viewer.getTreePath().filename(), "c.spt");
    }

    TEST_F(ViewerTest, SwitchingTheRendererKeepsTheRest)
    {
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        press(viewer, SptViewer::Key::Up);
        press(viewer, SptViewer::Key::PageDown);
        press(viewer, '+');
        press(viewer, 'p');
        mRecord.mNextInput.mDragged = { .mX = 50, .mY = 20 };
        mRecord.mNextInput.mScrolled = 2;
        viewer.update(0);
        const SptViewer::Frame before = mRecord.mFrames.back();
        const std::string rendererBefore = viewer.getRendererName();
        press(viewer, 'r');
        EXPECT_NE(viewer.getRendererName(), rendererBefore);
        EXPECT_EQ(mRecord.mSurfaces.size(), 2u);
        const SptViewer::Frame& after = mRecord.mFrames.back();
        EXPECT_EQ(after.mCamera.mWorldToEye, before.mCamera.mWorldToEye);
        ASSERT_EQ(after.mParts.size(), before.mParts.size());
        EXPECT_EQ(
            after.mParts.front().mVertices.back().mPosition.mX, before.mParts.front().mVertices.back().mPosition.mX);
    }

    TEST_F(ViewerTest, GoesBackWhenTheOtherRendererCannotDraw)
    {
        mRenderers.back().mMake = [](const SptViewer::Surface&) -> std::unique_ptr<SptViewer::Renderer> {
            throw SptViewer::NoGraphics("no graphics");
        };
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        EXPECT_TRUE(press(viewer, 'r'));
        EXPECT_EQ(viewer.getRendererName(), "first");
        EXPECT_NE(mMessages.str().find("second: no graphics"), std::string::npos);
    }

    TEST_F(ViewerTest, GoesBackWhenTheOtherRendererCannotTakeTheTree)
    {
        mRenderers.back().mMake = [this](const SptViewer::Surface& surface) {
            return std::make_unique<RendererWithoutRoom>(mRecord, surface);
        };
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        EXPECT_TRUE(press(viewer, 'r'));
        EXPECT_EQ(viewer.getRendererName(), "first");
        EXPECT_NE(mMessages.str().find("second: no room"), std::string::npos);
        EXPECT_FALSE(mRecord.mModels.back().mParts.empty());
    }

    TEST_F(ViewerTest, SavesThePictureOfATreeChosenInTheSameMoment)
    {
        const WorkingFolder working(mFolder.getPath());
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        mRecord.mNextInput.mKeys
            = { { .mKey = SptViewer::Key::Left, .mLetter = 0 }, { .mKey = SptViewer::Key::Letter, .mLetter = 's' } };
        EXPECT_TRUE(viewer.update(0.1));
        EXPECT_TRUE(std::filesystem::exists(mFolder.getPath() / "c-first.png")) << mMessages.str();
    }

    TEST_F(ViewerTest, KeysChangeTheSettings)
    {
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        for (const SptViewer::Ground expected :
            { SptViewer::Ground::Plain, SptViewer::Ground::WithCanopyShadow, SptViewer::Ground::None })
        {
            press(viewer, 'h');
            EXPECT_EQ(viewer.getOptions().mFrame.mGround, expected);
        }
        press(viewer, 'k');
        EXPECT_TRUE(viewer.getOptions().mFrame.mShowsTrunkCapsule);
        press(viewer, 'g');
        EXPECT_EQ(viewer.getOptions().mTree.mGame, Spt::Game::Fallout3);
        const std::int32_t fileSeed = seedOf(viewer);
        press(viewer, SptViewer::Key::Up);
        EXPECT_EQ(seedOf(viewer), fileSeed + 1);
        press(viewer, 'f');
        EXPECT_EQ(seedOf(viewer), fileSeed);
        press(viewer, SptViewer::Key::PageDown);
        press(viewer, SptViewer::Key::PageDown);
        EXPECT_EQ(std::get<SptViewer::FixedLod>(viewer.getOptions().mFrame.mLod).mLod, 1u);
        press(viewer, 'l');
        EXPECT_TRUE(std::holds_alternative<SptViewer::LodByDistance>(viewer.getOptions().mFrame.mLod));
        EXPECT_FALSE(press(viewer, 'q'));
        EXPECT_FALSE(press(viewer, SptViewer::Key::Escape));
    }

    TEST_F(ViewerTest, TheCameraHasTheShapeOfTheWindow)
    {
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        for (const float aspectRatio : { 0.5f, 3.f })
        {
            mRecord.mAspectRatio = aspectRatio;
            EXPECT_TRUE(viewer.update(0));
            EXPECT_EQ(mRecord.mFrames.back().mCamera.mAspectRatio, aspectRatio);
        }
    }

    TEST_F(ViewerTest, TheCanopyPatternSwaysUntilPaused)
    {
        mOptions.mInput = mFolder.getPath() / "a.spt";
        mOptions.mFrame.mGround = SptViewer::Ground::WithCanopyShadow;
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        const auto patternAfter = [&](double seconds) {
            viewer.update(seconds);
            const std::vector<SptViewer::Part>& parts = mRecord.mModels.back().mParts;
            const auto ground = std::ranges::find_if(parts, [](const SptViewer::Part& part) {
                return part.mVertexCount == 4 && part.mMaterial.mShading == SptViewer::Shading::PerPixel;
            });
            return mRecord.mFrames.back()
                .mParts.at(static_cast<std::size_t>(ground - parts.begin()))
                .mVertices.front()
                .mCanopy.mPattern.mX;
        };
        const float start = patternAfter(0);
        // A swing takes 8 seconds and goes 15 units each way
        EXPECT_NEAR(patternAfter(2) - start, 15.f / 512, 1e-3f);
        EXPECT_NEAR(patternAfter(4) - start, -15.f / 512, 1e-3f);
        press(viewer, 'p');
        const float paused = patternAfter(0);
        EXPECT_EQ(patternAfter(1), paused);
    }

    TEST_F(ViewerTest, TheSunGoesByTheHourWhenAsked)
    {
        mOptions.mFrame.mHourOfDay = 8;
        mOptions.mSunGoesByTheHour = true;
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        const auto sunAfter = [&](double seconds) {
            viewer.update(seconds);
            return mRecord.mFrames.back().mLighting.mUnitVectorToSun;
        };
        const Spt::Vector3 morning = sunAfter(0);
        EXPECT_GT(morning.mX, 0);
        EXPECT_LT(morning.mY, 0);
        constexpr double tenHours = 1200;
        EXPECT_NEAR(sunAfter(tenHours).mX, -morning.mX, 1e-5f);
        press(viewer, 'g');
        EXPECT_GT(sunAfter(0).mY, 0); // Fallout 3's comes from the north

        mOptions.mNightColour = {};
        mOptions.mFrame.mHourOfDay = 0;
        SptViewer::Viewer dark(mOptions, mRenderers, mMessages);
        dark.update(0);
        EXPECT_EQ(mRecord.mFrames.back().mLighting.mSunColour.mZ, 0);
        constexpr double untilNoon = 1440;
        dark.update(untilNoon);
        EXPECT_GT(mRecord.mFrames.back().mLighting.mSunColour.mZ, 0);

        mOptions.mSunGoesByTheHour = false;
        SptViewer::Viewer still(mOptions, mRenderers, mMessages);
        still.update(tenHours);
        EXPECT_EQ(mRecord.mFrames.back().mLighting.mUnitVectorToSun.mX, mOptions.mFrame.mLight.mUnitVectorToSun.mX);
    }

    TEST_F(ViewerTest, ShowsBlocksOfDistantTreesBetweenTheOthers)
    {
        SptViewerTest::writeMadeUpBlock(mFolder.getPath(), "d.level8.x0.y0.dtl");
        mOptions.mTextures = mFolder.getPath();
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        const std::int32_t fileSeed = seedOf(viewer);
        press(viewer, SptViewer::Key::Left);
        ASSERT_EQ(viewer.getTreePath().filename(), "d.level8.x0.y0.dtl");
        ASSERT_NE(viewer.getScene(), nullptr) << mMessages.str();
        EXPECT_EQ(viewer.getScene()->getGrownTree(), nullptr);
        EXPECT_NE(mRecord.mTitle.find("distant trees"), std::string::npos);
        press(viewer, SptViewer::Key::Up);
        press(viewer, SptViewer::Key::PageDown);
        press(viewer, 'm');
        EXPECT_NE(mMessages.str().find("only a grown tree can be saved as a mesh"), std::string::npos);
        press(viewer, 'n');
        EXPECT_NE(mMessages.str().find("only a grown tree can be saved as a NIF"), std::string::npos);
        press(viewer, SptViewer::Key::Right);
        EXPECT_EQ(seedOf(viewer), fileSeed);
    }

    TEST_F(ViewerTest, SaysWhichGameABlockIsFrom)
    {
        SptViewerTest::writeMadeUpBlock(mFolder.getPath(), "d.4.0.0.btt", "d.lst");
        mOptions.mInput = mFolder.getPath() / "d.4.0.0.btt";
        {
            const SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
            EXPECT_NE(mRecord.mTitle.find("distant trees of Skyrim"), std::string::npos);
            EXPECT_EQ(mRecord.mTitle.find("can't be shown"), std::string::npos);
        }
        std::filesystem::remove(mFolder.getPath() / "d.lst");
        const SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        EXPECT_NE(mRecord.mTitle.find("can't be shown"), std::string::npos);
    }

    TEST_F(ViewerTest, RefusesAnUnknownRenderer)
    {
        mOptions.mRenderer = "third";
        EXPECT_THROW(SptViewer::Viewer(mOptions, mRenderers, mMessages), SptViewer::OptionError);
    }
}
