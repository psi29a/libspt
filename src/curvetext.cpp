// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "curvetext.hpp"

#include "bytereader.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <system_error>

namespace Spt
{
    namespace
    {
        constexpr std::string_view sWhiteSpace = " \t\r\n\v\f";
        constexpr std::string_view sDigits = "0123456789";
        constexpr std::size_t sNumbersPerPoint = 5;
        constexpr std::size_t sSmallestPointSize = sNumbersPerPoint * std::string_view(" 0").size();

        class CurveTextReader
        {
        public:
            CurveTextReader(const ByteReader& file, std::size_t textOffset, std::string_view text)
                : mFile(file)
                , mTextOffset(textOffset)
                , mText(text)
            {
            }

            std::size_t getRemaining() const { return mText.size() - mPosition; }

            std::string_view readToken()
            {
                mTokenStart = std::min(mText.find_first_not_of(sWhiteSpace, mPosition), mText.size());
                mPosition = std::min(mText.find_first_of(sWhiteSpace, mTokenStart), mText.size());
                return mText.substr(mTokenStart, mPosition - mTokenStart);
            }

            float readFloat()
            {
                const auto number = static_cast<float>(readNumber<double>(sDigitsAndPoint));
                if (std::isinf(number))
                    fail("a number in the curve is out of range");
                return number;
            }

            std::int32_t readInt() { return readNumber<std::int32_t>(sDigits); }

            [[noreturn]] void fail(std::string_view problem) const { mFile.fail(problem, mTextOffset + mTokenStart); }

        private:
            static constexpr std::string_view sDigitsAndPoint = "0123456789.";

            template <class Number>
            Number readNumber(std::string_view firstCharacters)
            {
                std::string_view token = readToken();
                if (token.empty())
                    fail("the curve ends too early");
                const bool isNegative = token.front() == '-';
                if (isNegative || token.front() == '+')
                    token.remove_prefix(1);
                // from_chars also takes a sign, "inf" and "nan"
                if (token.empty() || firstCharacters.find(token.front()) == std::string_view::npos)
                    return 0;
                Number value = 0;
                if (std::from_chars(token.data(), token.data() + token.size(), value).ec
                    == std::errc::result_out_of_range)
                    fail("a number in the curve is out of range");
                return isNegative ? -value : value;
            }

            const ByteReader& mFile;
            std::size_t mTextOffset;
            std::string_view mText;
            std::size_t mPosition = 0;
            std::size_t mTokenStart = 0;
        };

        Vector2 readVector(CurveTextReader& reader)
        {
            const float x = reader.readFloat();
            const float y = reader.readFloat();
            return { .mX = x, .mY = y };
        }

        CurvePoint readPoint(CurveTextReader& reader)
        {
            CurvePoint point;
            point.mPosition = readVector(reader);
            point.mDirection = readVector(reader);
            point.mDirectionLength = reader.readFloat();
            return point;
        }
    }

    Curve readCurve(ByteReader& reader)
    {
        const std::string text = reader.readString();
        CurveTextReader textReader(reader, reader.getOffset() - text.size(), text);

        Curve curve;
        if (textReader.readToken() != "BezierSpline")
            return curve;
        curve.mMinimum = textReader.readFloat();
        curve.mMaximum = textReader.readFloat();
        curve.mVariance = textReader.readFloat();
        if (textReader.readToken() != "{")
            return curve;

        const std::int32_t count = textReader.readInt();
        if (count < 0)
            textReader.fail("negative number of points in the curve");
        const auto points = static_cast<std::size_t>(count);
        if (points > textReader.getRemaining() / sSmallestPointSize)
            textReader.fail("the curve has fewer points than its count");
        curve.mPoints.reserve(points);
        for (std::size_t i = 0; i < points; ++i)
            curve.mPoints.push_back(readPoint(textReader));
        return curve;
    }
}
