// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "options.hpp"
#include "require.hpp"
#include "scene.hpp"

#include <spt/game.hpp>
#include <spt/games/shading.hpp>
#include <spt/growtree.hpp>

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace
{
    SptViewer::Options parse(const std::string& line)
    {
        std::istringstream stream(line);
        std::vector<std::string> words;
        for (std::string word; stream >> word;)
            words.push_back(word);
        return SptViewer::parseOptions(std::vector<std::string_view>(words.begin(), words.end()));
    }

    TEST(ParseOptions, HasDefaults)
    {
        const SptViewer::Options options = parse("tree.spt");
        EXPECT_EQ(options.mInput, "tree.spt");
        EXPECT_EQ(options.mTree.mSeed, Spt::sFileSeed);
        EXPECT_TRUE(std::holds_alternative<SptViewer::LodByDistance>(options.mFrame.mLod));
        EXPECT_FALSE(options.mPicture.has_value());
        EXPECT_FALSE(options.mFrame.mLight.mFog.has_value());
        EXPECT_EQ(options.mFrame.mGround, SptViewer::Ground::None);
        EXPECT_FALSE(options.mFrame.mShowsTrunkCapsule);
    }

    TEST(ParseOptions, ReadsEveryKindOfValue)
    {
        const SptViewer::Options options = parse(
            "--renderer vsg --game fallout3 --seed -5 --lod 2 --wind 0.5 --time 2.5 --yaw -90 --size 640x480 "
            "--sun-direction 0,0,2 --rotation 0,0,90 --fog 10,20 --fog-colour 1,0.5,0 --leaf-dimming file "
            "--billboard-size 900x1200 "
            "--ground shade --canopy-radius 640 --hour 18.5 --picture out.png trees");
        EXPECT_EQ(options.mRenderer, "vsg");
        EXPECT_EQ(options.mTree.mGame, Spt::Game::Fallout3);
        EXPECT_EQ(options.mTree.mSeed, -5);
        EXPECT_FALSE(options.mTree.mLeafDimming.has_value());
        EXPECT_EQ(std::get<SptViewer::FixedLod>(options.mFrame.mLod).mLod, 2u);
        EXPECT_EQ(options.mSeconds, 2.5f);
        EXPECT_EQ(options.mYaw, -90.f);
        EXPECT_EQ(options.mWidth, 640u);
        EXPECT_EQ(options.mHeight, 480u);
        EXPECT_EQ(options.mFrame.mLight.mUnitVectorToSun.mZ, 1.f);
        const Spt::Fog& fog = SptTest::require(options.mFrame.mLight.mFog);
        EXPECT_EQ(fog.mRange.mEnd, 20.f);
        EXPECT_EQ(fog.mColour.mY, 0.5f);
        EXPECT_EQ(SptTest::require(options.mFrame.mBillboardSize).mY, 1200.f);
        EXPECT_NEAR(options.mFrame.mRotation.mRows[0].mY, 1, 1e-6f);
        EXPECT_EQ(options.mPicture, "out.png");
        EXPECT_EQ(options.mFrame.mGround, SptViewer::Ground::WithCanopyShadow);
        EXPECT_EQ(options.mCanopyRadius, 640);
        EXPECT_TRUE(parse("a.spt --trunk-capsule show").mFrame.mShowsTrunkCapsule);
        EXPECT_FALSE(parse("a.spt --trunk-capsule hide").mFrame.mShowsTrunkCapsule);
        EXPECT_EQ(parse("a.spt --nif a.nif").mNif, "a.nif");
        EXPECT_EQ(parse("a.spt").mNifLeaves, SptViewer::NifLeaves::Fixed);
        EXPECT_EQ(parse("a.spt --nif-leaves turning").mNifLeaves, SptViewer::NifLeaves::Turning);
        EXPECT_EQ(options.mFrame.mHourOfDay, 18.5f);
        EXPECT_FALSE(options.mSunGoesByTheHour);
        EXPECT_FALSE(parse("a.spt").mSunGoesByTheHour);
        EXPECT_EQ(parse("a.spt --sunrise-colour 1,0,0").mSunriseColour.mX, 1.f);
        EXPECT_EQ(parse("a.spt --sunset-colour 0,1,0").mSunsetColour.mY, 1.f);
        EXPECT_EQ(parse("a.spt --night-colour 0,0,1").mNightColour.mZ, 1.f);
        EXPECT_TRUE(parse("a.spt --hour 9").mSunGoesByTheHour);
        EXPECT_FALSE(parse("a.spt --hour 9 --sun-direction 0,0,1").mSunGoesByTheHour);
        EXPECT_TRUE(parse("a.spt --hour 9 --textures --sun-direction").mSunGoesByTheHour);
    }

    class RefusedOptions : public testing::TestWithParam<const char*>
    {
    };

    INSTANTIATE_TEST_SUITE_P(, RefusedOptions,
        testing::Values("", "a.spt b.spt", "a.spt --nonsense 1", "a.spt --seed", "a.spt --seed 0", "a.spt --seed 1x",
            "a.spt --seed 99999999999", "a.spt --lod -1", "a.spt --lod-level 1.1", "a.spt --wind nan",
            "a.spt --time inf", "a.spt --size 640", "a.spt --size 0x5", "a.spt --size 5x6x7", "a.spt --target 1,2",
            "a.spt --sun-direction 0,0,0", "a.spt --fog 20,10", "a.spt --fog-power 2", "a.spt --game skyrim",
            "a.spt --distance 0", "a.spt --billboard-size 900", "a.spt --leaf-dimming 2", "a.spt --ground grass",
            "a.spt --hour 25", "a.spt --canopy-radius 1.5", "a.spt --trunk-capsule 1", "a.spt --nif-leaves 1"));

    TEST_P(RefusedOptions, GiveAMessage)
    {
        EXPECT_THROW(parse(GetParam()), SptViewer::OptionError);
    }

    TEST(ParseOptions, MakesEvenTheShortestSunDirectionAUnitVector)
    {
        EXPECT_EQ(parse("a.spt --sun-direction 1e-39,0,0").mFrame.mLight.mUnitVectorToSun.mX, 1);
    }

    TEST(ParseOptions, HelpNeedsNoFile)
    {
        EXPECT_TRUE(parse("--help").mWantsHelp);
        EXPECT_NE(SptViewer::getHelp().find("--picture"), std::string_view::npos);
    }
}
