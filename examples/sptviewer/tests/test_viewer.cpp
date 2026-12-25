// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "files.hpp"
#include "madeupfile.hpp"
#include "options.hpp"
#include "renderer.hpp"
#include "require.hpp"
#include "temporaryfolder.hpp"
#include "treescene.hpp"
#include "viewer.hpp"

#include <spt/game.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace
{
    std::int32_t seedOf(const SptViewer::Viewer& viewer)
    {
        return SptTest::require(viewer.getScene()).getTree().mTree.mSeed;
    }

    struct Record
    {
        std::vector<SptViewer::Surface> mSurfaces;
        std::vector<SptViewer::Model> mModels;
        std::vector<SptViewer::Frame> mFrames;
        std::string mTitle;
        SptViewer::Input mNextInput;
    };

    class RecordingRenderer : public SptViewer::Renderer
    {
    public:
        RecordingRenderer(Record& record, const SptViewer::Surface& surface)
            : mRecord(record)
        {
            mRecord.mSurfaces.push_back(surface);
        }

        void setModel(const SptViewer::Model& model) override { mRecord.mModels.push_back(model); }
        void draw(const SptViewer::Frame& frame) override { mRecord.mFrames.push_back(frame); }
        SptViewer::Image capture() override { return { .mWidth = 1, .mHeight = 1, .mPixels = { 1, 2, 3, 4 } }; }
        SptViewer::Input takeInput() override { return std::exchange(mRecord.mNextInput, {}); }
        void setTitle(const std::string& title) override { mRecord.mTitle = title; }

    private:
        Record& mRecord;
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
        mOptions.mPicture = mFolder.getPath() / "picture.png";
        EXPECT_THROW(SptViewer::runBatch(mOptions, {}, mMessages), SptViewer::OptionError);
    }

    TEST_F(ViewerTest, StepsThroughTreesAlsoPastBrokenOnes)
    {
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
        ASSERT_TRUE(viewer.getScene().has_value());
        EXPECT_TRUE(press(viewer, SptViewer::Key::Right));
        EXPECT_FALSE(viewer.getScene().has_value());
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

    TEST_F(ViewerTest, KeysChangeTheSettings)
    {
        SptViewer::Viewer viewer(mOptions, mRenderers, mMessages);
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

    TEST_F(ViewerTest, RefusesAnUnknownRenderer)
    {
        mOptions.mRenderer = "third";
        EXPECT_THROW(SptViewer::Viewer(mOptions, mRenderers, mMessages), SptViewer::OptionError);
    }
}
