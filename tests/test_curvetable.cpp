// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "digest.hpp"
#include "oraclefile.hpp"
#include "shippedfiles.hpp"
#include "sptwriter.hpp"

#include "../src/bytereader.hpp"
#include "../src/curvetable.hpp"
#include "../src/curvetext.hpp"
#include "../src/randomgenerator.hpp"

#include <spt/game.hpp>
#include <spt/growtherror.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <type_traits>

namespace
{
    using Spt::Curve;
    using Spt::CurveTable;
    using Spt::MissingCurve;
    using Spt::RandomGenerator;
    using SptTest::OracleCase;
    using SptTest::ShippedFiles;

    constexpr std::int32_t sTag = 6004;

    Curve parse(const std::string& text)
    {
        const SptTest::SptWriter data = SptTest::SptWriter().string(text);
        Spt::ByteReader reader(data.data());
        return Spt::readCurve(reader);
    }

    // Found by trying: the oracle doesn't say where it reads the curves. A match on every curve confirms it.
    constexpr std::array sReadPositions{ 0.f, 0.1f, 0.25f, 0.333f, 0.5f, 0.77f, 0.999f, 1.f };
    constexpr std::int32_t sReadSeed = 12345;

    std::string bitsOf(float value)
    {
        // The oracle's NaNs come from the x87 in two forms
        return value != value ? "nan" : std::format("{:08x}", std::bit_cast<std::uint32_t>(value));
    }

    std::string withoutNanForms(std::string bits)
    {
        for (const char* const nan : { "ffc00000", "7fc00000" })
            for (std::size_t at = bits.find(nan); at != std::string::npos; at = bits.find(nan, at))
                bits.replace(at, 8, "nan");
        return bits;
    }

    template <class Read>
    std::string joined(std::size_t count, Read&& read)
    {
        std::string text;
        for (std::size_t i = 0; i < count; ++i)
            text += (i == 0 ? "" : ",") + bitsOf(read(i));
        return text;
    }

    void compareWithOracle(const Curve& curve, const OracleCase& oracle)
    {
        const CurveTable<double> table(curve, sTag, MissingCurve::IsAnError);
        SptTest::Digest digest;
        for (std::size_t i = 0; i < CurveTable<double>::sSize; ++i)
        {
            const Spt::Vector2 entry = table.getEntries().at(i);
            digest.add(entry.mX).add(entry.mY);
        }
        EXPECT_EQ(digest.get(), oracle.at("table_sha256"));
        EXPECT_EQ(joined(10, [&](std::size_t index) { return table.getEntries().at(50 * index).mY; }),
            withoutNanForms(oracle.at("every_50th_y")));

        RandomGenerator random(Spt::Game::Oblivion);
        random.seed(sReadSeed);
        EXPECT_EQ(joined(sReadPositions.size(),
                      [&](std::size_t index) { return table.read(sReadPositions.at(index), random); }),
            withoutNanForms(oracle.at("evaluations")));
        EXPECT_EQ(joined(sReadPositions.size(),
                      [&](std::size_t index) { return table.readSpread(sReadPositions.at(index), random); }),
            withoutNanForms(oracle.at("spreads")));
    }

    TEST(CurveTable, AgreesWithTheOracle)
    {
        for (const OracleCase& oracle : SptTest::readOracle("spt-curves"))
        {
            SCOPED_TRACE(oracle.at("text"));
            if (oracle.at("table_size") == "500")
                compareWithOracle(parse(SptTest::unescape(oracle.at("text"))), oracle);
        }
    }

    TEST_F(ShippedFiles, CurvesAreTheOracles)
    {
        for (const OracleCase& oracle : SptTest::readOracle("spt-file-curves"))
        {
            SCOPED_TRACE(oracle.at("file") + " " + oracle.at("offset"));
            const std::span<const std::byte> data = load(oracle.at("file"));
            Spt::ByteReader reader(data.subspan(std::stoul(oracle.at("offset"))));
            compareWithOracle(Spt::readCurve(reader), oracle);
        }
    }

    TEST(SharedCurves, GiveOneTableToEqualPointsOnly)
    {
        const auto makeCurve = [](float firstY) {
            return Curve{ .mMinimum = 0,
                .mMaximum = 1,
                .mVariance = 0,
                .mPoints = { { .mPosition = { .mX = 0, .mY = firstY }, .mDirection = { .mX = 1, .mY = 0 } },
                    { .mPosition = { .mX = 1, .mY = 1 }, .mDirection = { .mX = 1, .mY = 0 } } } };
        };
        const std::optional<Curve> curve = makeCurve(0);
        std::optional<Curve> equalPoints = makeCurve(0);
        equalPoints->mMaximum = 5;
        const Curve negativeZero = makeCurve(-0.f);

        Spt::SharedCurves<double> shared;
        const auto entries = shared.getEntries(curve->mPoints);
        EXPECT_EQ(shared.getEntries(equalPoints->mPoints), entries);
        const auto others = shared.getEntries(negativeZero.mPoints);
        EXPECT_NE(others, entries);
        EXPECT_TRUE(std::signbit(others->mY.front()));
        EXPECT_FALSE(std::signbit(entries->mY.front()));

        static_assert(!std::is_constructible_v<CurveTable<double>, const Curve&, std::int32_t, MissingCurve,
            Spt::SharedCurves<double>&>);
        RandomGenerator random(Spt::Game::Oblivion);
        EXPECT_EQ(CurveTable<double>(equalPoints, sTag, MissingCurve::IsAnError, shared).read(1, random), 5.f);
        EXPECT_EQ(CurveTable<double>(curve, sTag, MissingCurve::IsAnError, shared).read(1, random), 1.f);
    }

    TEST(CurveTable, CantBeReadWithoutPointsOrOutside0To1)
    {
        RandomGenerator random(Spt::Game::Oblivion);
        EXPECT_THROW(CurveTable<double>(std::nullopt, sTag, MissingCurve::IsAnError).read(0, random), Spt::GrowthError);
        EXPECT_THROW(
            CurveTable<double>(Curve(), sTag, MissingCurve::IsAnError).readSpread(0, random), Spt::GrowthError);
        const CurveTable<double> table(
            parse("BezierSpline 0 1 0 { 2 0 0 1 1 0.3 1 1 1 1 0.3 }"), sTag, MissingCurve::IsAnError);
        EXPECT_THROW(table.read(1.1f, random), Spt::GrowthError);
        EXPECT_THROW(table.read(-0.1f, random), Spt::GrowthError);
    }

    TEST(CurveTable, OneThatMayBeMissingReadsAsZeroWithoutADraw)
    {
        const CurveTable<double> table(std::nullopt, sTag, MissingCurve::ReadsAsZero);
        RandomGenerator random(Spt::Game::Oblivion);
        random.seed(sReadSeed);
        RandomGenerator expected = random;
        EXPECT_EQ(table.read(0.5f, random), 0.f);
        EXPECT_EQ(random.draw(), expected.draw());
    }

    TEST(CurveTable, ReadingTakesADrawEvenWithoutVariance)
    {
        const CurveTable<double> table(
            parse("BezierSpline 0 1 0 { 2 0 0 1 1 0.3 1 1 1 1 0.3 }"), sTag, MissingCurve::IsAnError);
        RandomGenerator random(Spt::Game::Oblivion);
        random.seed(sReadSeed);
        RandomGenerator expected = random;
        table.read(0.5f, random);
        expected.draw();
        EXPECT_EQ(random.draw(), expected.draw());
    }
}
