// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "shippedfiles.hpp"

#include "../src/branch.hpp"
#include "../src/curvetable.hpp"
#include "../src/growth.hpp"
#include "../src/levelvalues.hpp"
#include "../src/lods.hpp"
#include "../src/randomgenerator.hpp"
#include "../src/tags.hpp"

#include <spt/game.hpp>
#include <spt/growtree.hpp>
#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
    std::string bitsOf(float value)
    {
        return std::format("{:08x}", std::bit_cast<std::uint32_t>(value));
    }

    template <class Real>
    class TraceRecorder : public Spt::DrawObserver
    {
    public:
        TraceRecorder(const Spt::Growth<Real>& growth, std::size_t branchLevelCount)
            : mLeafCurve(std::format("{} {}", branchLevelCount, +Spt::LengthCurve))
        {
            for (std::size_t i = 0; i < branchLevelCount; ++i)
            {
                Spt::Branch branch;
                branch.mStart.mLevel = i;
                const Spt::BranchLevel<Real>& level = growth.getLevel(branch);
                const auto name = [&](const Spt::CurveTable<Real>& curve, std::int32_t tag) {
                    mCurves.emplace(&curve, std::format("{} {}", i, tag));
                };
                name(level.mDisturbance, Spt::DisturbanceCurve);
                name(level.mGravity, Spt::GravityCurve);
                name(level.mFlexibility, Spt::FlexibilityCurve);
                name(level.mFlexibilityProfile, Spt::FlexibilityProfileCurve);
                name(level.mLength, Spt::LengthCurve);
                name(level.mRadius, Spt::RadiusCurve);
                name(level.mRadiusProfile, Spt::RadiusProfileCurve);
                name(level.mStartAngle, Spt::StartAngleCurve);
                name(level.mGravityProfile, Spt::GravityProfileCurve);
            }
        }

        void onDraw(float low, float high) override
        {
            if (!std::exchange(mIsDrawOfCurve, false))
                mTrace.push_back(std::format("uniform {} {}", bitsOf(low), bitsOf(high)));
        }

        void onCurveReading(const void* curveTable, float x) override { addCurve("reading", curveTable, x); }
        void onCurveSpread(const void* curveTable, float x) override { addCurve("spread", curveTable, x); }

        const std::vector<std::string>& getTrace() const { return mTrace; }

    private:
        void addCurve(const std::string& kind, const void* curveTable, float x)
        {
            const auto found = mCurves.find(curveTable);
            const std::string& curve = found == mCurves.end() ? mLeafCurve : found->second;
            mTrace.push_back(std::format("{} {} {}", kind, curve, bitsOf(x)));
            mIsDrawOfCurve = true;
        }

        std::unordered_map<const void*, std::string> mCurves;
        std::string mLeafCurve;
        std::vector<std::string> mTrace;
        bool mIsDrawOfCurve = false;
    };

    template <class Real>
    std::vector<std::string> traceGrowth(const Spt::TreeFile& file, Spt::Game game)
    {
        Spt::GrowthSettings settings;
        settings.mGame = game;
        Spt::Growth<Real> growth(file, settings);
        TraceRecorder<Real> recorder(growth, file.mProperties.mLevels.size() - 1);
        growth.getRandom().setObserver(&recorder);

        // The same steps as growTree
        growth.grow();
        Spt::makeBranchLodStrips(file, growth);
        Spt::makeLeafLods(file, settings, growth);
        Spt::chooseGuides(file, growth);
        for (std::int32_t i = 0; i < settings.mLeafGroupCount; ++i)
            growth.getRandom().drawBetween(0, 10000);
        return recorder.getTrace();
    }

    // The oracle stops here: fo3/pine01.spt goes on, obl/shrubms14boxwood.spt ends before
    constexpr std::size_t sMostRecordedDraws = 3000;

    class GrowthTrace : public SptTest::ShippedFiles, public testing::WithParamInterface<Spt::Game>
    {
    };

    INSTANTIATE_TEST_SUITE_P(Oracles, GrowthTrace, testing::Values(Spt::Game::Oblivion, Spt::Game::Fallout3),
        [](const testing::TestParamInfo<Spt::Game>& game) {
            return game.param == Spt::Game::Fallout3 ? "Fallout3" : "Oblivion";
        });

    TEST_P(GrowthTrace, EveryDrawIsTheGames)
    {
        const bool isFallout3 = GetParam() == Spt::Game::Fallout3;
        std::map<std::string, std::vector<std::string>> expected;
        for (const SptTest::OracleCase& oracle :
            SptTest::readOracle(isFallout3 ? "spt-fo3-growth-trace" : "spt-growth-trace"))
        {
            const std::string& kind = oracle.at("kind");
            expected[oracle.at("file")].push_back(kind == "uniform"
                    ? std::format("{} {} {}", kind, oracle.at("x_or_low"), oracle.at("high"))
                    : std::format("{} {} {} {}", kind, oracle.at("level"), oracle.at("tag"), oracle.at("x_or_low")));
        }
        ASSERT_EQ(expected.size(), 2u);
        for (const auto& [name, trace] : expected)
        {
            SCOPED_TRACE(name);
            std::vector<std::string> grown = isFallout3 ? traceGrowth<float>(Spt::readTree(load(name)), GetParam())
                                                        : traceGrowth<double>(Spt::readTree(load(name)), GetParam());
            if (grown.size() > sMostRecordedDraws)
                grown.resize(sMostRecordedDraws);
            const auto [ours, games] = std::ranges::mismatch(grown, trace);
            const bool isWhole = ours == grown.end() && games == trace.end();
            EXPECT_TRUE(isWhole) << "draw " << ours - grown.begin() << " of " << grown.size() << " is "
                                 << (ours == grown.end() ? "missing" : *ours) << ", the games' "
                                 << (games == trace.end() ? "missing" : *games) << " of " << trace.size();
        }
    }
}
