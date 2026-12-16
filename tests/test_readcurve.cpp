// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"
#include "require.hpp"
#include "sptwriter.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    using Spt::Curve;
    using Spt::ReadError;
    using SptTest::require;
    using SptTest::SptWriter;

    Curve readCurve(std::string_view text)
    {
        SptWriter file;
        file.number(1000).string("__IdvSpt_02_").number(1002).number(1014).number(1).number(1016);
        file.number(6004).string(text).number(1017).number(1015).number(1003).number(1001);
        return require(require(Spt::readTree(file.data()).mProperties).mLevels.at(0).mLengthCurve);
    }

    std::string unescape(std::string text)
    {
        for (const auto& [escaped, character] : { std::pair{ "\\t", "\t" }, { "\\n", "\n" }, { "\\r", "\r" } })
        {
            for (std::size_t at = text.find(escaped); at != std::string::npos; at = text.find(escaped, at))
                text.replace(at, 2, character);
        }
        return text;
    }

    float minimumOf(std::string_view number)
    {
        return readCurve("BezierSpline " + std::string(number) + " 0 0").mMinimum;
    }

    TEST(ReadCurve, AgreesWithTheOracle)
    {
        const std::vector<SptTest::OracleCase> cases = SptTest::readOracle("spt-curves");
        ASSERT_FALSE(cases.empty());
        for (const SptTest::OracleCase& oracle : cases)
        {
            SCOPED_TRACE(oracle.at("text"));
            const Curve curve = readCurve(unescape(oracle.at("text")));
            const bool hasTable = oracle.at("table_size") == "500";
            EXPECT_EQ(!curve.mPoints.empty(), hasTable);
            if (!hasTable)
                continue;
            EXPECT_EQ(curve.mMinimum, SptTest::floatFromBits(oracle.at("min")));
            EXPECT_EQ(curve.mMaximum, SptTest::floatFromBits(oracle.at("max")));
            EXPECT_EQ(curve.mVariance, SptTest::floatFromBits(oracle.at("variance")));
        }
    }

    TEST(ReadCurve, Points)
    {
        const Curve curve = readCurve("BezierSpline 1 2 3 { 2 4 5 6 7 8 9 10 11 12 13 } 14");
        ASSERT_EQ(curve.mPoints.size(), 2u);
        const Spt::CurvePoint& first = curve.mPoints.front();
        EXPECT_EQ(first.mPosition.mX, 4.f);
        EXPECT_EQ(first.mPosition.mY, 5.f);
        EXPECT_EQ(first.mDirection.mX, 6.f);
        EXPECT_EQ(first.mDirection.mY, 7.f);
        EXPECT_EQ(first.mDirectionLength, 8.f);
        EXPECT_EQ(curve.mPoints.back().mPosition.mX, 9.f);
        EXPECT_EQ(curve.mPoints.back().mDirectionLength, 13.f);
    }

    TEST(ReadCurve, AllWhiteSpaceSeparates)
    {
        const Curve curve = readCurve(" \v\fBezierSpline\t1\r2\n3\v{\f1 4 5 6 7 8");
        ASSERT_EQ(curve.mPoints.size(), 1u);
        EXPECT_EQ(curve.mPoints.front().mDirectionLength, 8.f);
    }

    TEST(ReadCurve, NumbersReadAsAtof)
    {
        EXPECT_EQ(minimumOf("-1.5e2"), -150.f);
        EXPECT_EQ(minimumOf("+.5"), 0.5f);
        EXPECT_EQ(minimumOf("5."), 5.f);
        EXPECT_EQ(minimumOf("2.5abc"), 2.5f);
        EXPECT_EQ(minimumOf("3e"), 3.f);
        EXPECT_EQ(minimumOf("abc"), 0.f);
        EXPECT_EQ(minimumOf("-"), 0.f);
        EXPECT_EQ(minimumOf("+-4"), 0.f);
        EXPECT_EQ(minimumOf("inf"), 0.f);
    }

    TEST(ReadCurve, NumbersAreRoundedToDoubleThenToFloat)
    {
        // just above halfway between 1 and the next float, by less than a double can hold
        EXPECT_EQ(minimumOf("1.00000005960464477539062500001"), 1.f);
    }

    TEST(ReadCurve, WithoutPoints)
    {
        for (const std::string_view text : { "", "bezierspline 1 2 3 { 1 1 1 1 1 1 }", "BezierSpline 1 2 3",
                 "BezierSpline 1 2 3 ( 1 1 1 1 1 1 )", "BezierSpline 1 2 3 { 0 }", "BezierSpline 1 2 3 { x }" })
            EXPECT_TRUE(readCurve(text).mPoints.empty()) << text;
    }

    TEST(ReadCurve, CasesTheSpecificationLeavesOpenAreRefused)
    {
        for (const std::string_view text : { "BezierSpline", "BezierSpline 1 2", "BezierSpline 1 2 3 {",
                 "BezierSpline 1 2 3 { -1 1 1 1 1 1 }", "BezierSpline 1 2 3 { 2 1 1 1 1 1 }",
                 "BezierSpline 1 2 3 { 1 1111111 1 1 1", "BezierSpline 1 2 3 { 2147483647 1 1 1 1 1 }",
                 "BezierSpline 1 2 3 { 99999999999 1 1 1 1 1 }", "BezierSpline 1e999 2 3" })
            EXPECT_THROW(readCurve(text), ReadError) << text;
    }

    TEST(ReadCurve, ErrorsPointIntoTheText)
    {
        const std::string text = "BezierSpline 1 2 3 { -1 }";
        try
        {
            readCurve(text);
            FAIL() << "a negative number of points was read";
        }
        catch (const ReadError& error)
        {
            constexpr std::size_t textOffset = 4 + 16 + 4 + 4 + 4 + 4 + 4 + 4;
            EXPECT_EQ(error.getOffset(), textOffset + text.find("-1"));
        }
    }
}
