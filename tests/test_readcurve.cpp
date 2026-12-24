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
#include <limits>
#include <string>
#include <string_view>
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
        return require(Spt::readTree(file.data()).mProperties.mLevels.at(0).mLengthCurve);
    }

    float minimumOf(std::string_view number)
    {
        return readCurve("BezierSpline " + std::string(number) + " 0 0 { 1 0 0 0 0 0 }").mMinimum;
    }

    TEST(ReadCurve, AgreesWithTheOracle)
    {
        const std::vector<SptTest::OracleCase> cases = SptTest::readOracle("spt-curves");
        ASSERT_FALSE(cases.empty());
        for (const SptTest::OracleCase& oracle : cases)
        {
            SCOPED_TRACE(oracle.at("text"));
            const std::string text = SptTest::unescape(oracle.at("text"));
            if (oracle.at("table_size") != "500")
            {
                EXPECT_THROW(readCurve(text), ReadError);
                continue;
            }
            const Curve curve = readCurve(text);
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

    TEST(ReadCurve, TheLargestFloatIsRead)
    {
        EXPECT_EQ(minimumOf("3.40282347e38"), std::numeric_limits<float>::max());
    }

    TEST(ReadCurve, NumbersThatDontFitAreInfiniteOrZero)
    {
        constexpr float infinity = std::numeric_limits<float>::infinity();
        for (const std::string_view large :
            { "1e39", "1e999", "+1e99999999999999999999", "10e308", "10e9223372036854775807" })
            EXPECT_EQ(minimumOf(large), infinity) << large;
        EXPECT_EQ(minimumOf("-1e999"), -infinity);
        EXPECT_EQ(minimumOf("1" + std::string(400, '0')), infinity);
        for (const std::string_view small :
            { "1e-60", "1e-999", "1e-99999999999999999999", "0.001e-330", "0.001e-9223372036854775807" })
            EXPECT_EQ(minimumOf(small), 0.f) << small;
        EXPECT_EQ(minimumOf("0." + std::string(400, '0') + "1"), 0.f);
    }

    TEST(ReadCurve, WithoutPointsIsAnError)
    {
        for (const std::string_view text : { "", "bezierspline 1 2 3 { 1 1 1 1 1 1 }", "BezierSpline",
                 "BezierSpline 1 2", "BezierSpline 1 2 3", "BezierSpline 1 2 3 ( 1 1 1 1 1 1 )", "BezierSpline 1 2 3 {",
                 "BezierSpline 1 2 3 { 0 }", "BezierSpline 1 2 3 { x }", "BezierSpline 1 2 3 { -1 1 1 1 1 1 }" })
            EXPECT_THROW(readCurve(text), ReadError) << text;
    }

    TEST(ReadCurve, MissingNumbersAreZeroWhenTheTextIsClosed)
    {
        const Curve curve = readCurve("BezierSpline 1 2 3 { 2 4 5 6 7 8 9 }");
        ASSERT_EQ(curve.mPoints.size(), 2u);
        EXPECT_EQ(curve.mPoints.back().mPosition.mX, 9.f);
        EXPECT_EQ(curve.mPoints.back().mPosition.mY, 0.f);
        EXPECT_EQ(curve.mPoints.back().mDirectionLength, 0.f);
        EXPECT_THROW(readCurve("BezierSpline 1 2 3 { 2 4 5 6 7 8 9"), ReadError);
    }

    TEST(ReadCurve, FarTooManyPointsAreRefused)
    {
        for (const std::string_view count : { "2147483647", "99999999999" })
            EXPECT_THROW(readCurve("BezierSpline 1 2 3 { " + std::string(count) + " 1 1 1 1 1 }"), ReadError);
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
