// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "curvetext.hpp"

#include "bytereader.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

namespace Spt
{
    namespace
    {
        constexpr std::string_view sWhiteSpace = " \t\r\n\v\f";
        constexpr std::size_t sNumbersPerPoint = 5;
        constexpr std::size_t sSmallestPointSize = sNumbersPerPoint * std::string_view(" 0").size();

        bool isTooLarge(std::string_view number)
        {
            const std::size_t exponentStart = std::min(number.find_first_of("eE"), number.size());
            const std::string_view digits = number.substr(0, exponentStart);
            const auto point = static_cast<std::int64_t>(std::min(digits.find('.'), digits.size()));
            const auto firstDigit = static_cast<std::int64_t>(digits.find_first_of("123456789"));
            std::string_view exponentText = number.substr(std::min(exponentStart + 1, number.size()));
            const bool isNegative = exponentText.starts_with('-');
            if (isNegative || exponentText.starts_with('+'))
                exponentText.remove_prefix(1);
            std::int64_t exponent = 0;
            if (std::from_chars(exponentText.data(), exponentText.data() + exponentText.size(), exponent).ec
                == std::errc::result_out_of_range)
                return !isNegative;
            exponent = std::min(exponent, std::numeric_limits<std::int64_t>::max() / 2);
            return point - firstDigit + (isNegative ? -exponent : exponent) > 0;
        }

        // C's atof and atol
        template <class Number>
        Number parseNumber(std::string_view token)
        {
            constexpr bool isFloat = std::is_floating_point_v<Number>;
            const bool isNegative = token.starts_with('-');
            if (isNegative || token.starts_with('+'))
                token.remove_prefix(1);
            // from_chars also takes a sign, "inf" and "nan"
            const std::string_view firstCharacters = isFloat ? "0123456789." : "0123456789";
            if (token.empty() || firstCharacters.find(token.front()) == std::string_view::npos)
                return 0;
            Number value = 0;
            const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
            if (error == std::errc::result_out_of_range)
            {
                if constexpr (isFloat)
                    value = isTooLarge(token.substr(0, static_cast<std::size_t>(end - token.data())))
                        ? std::numeric_limits<Number>::infinity()
                        : 0;
                else
                    value = std::numeric_limits<Number>::max();
            }
            return isNegative ? -value : value;
        }

        class CurveTextReader
        {
        public:
            CurveTextReader(const ByteReader& file, std::size_t textOffset, std::string_view text)
                : mFile(file)
                , mTextOffset(textOffset)
                , mText(text)
            {
                const std::size_t last = text.find_last_not_of(sWhiteSpace);
                mIsClosed = last != std::string_view::npos && text[last] == '}'
                    && (last == 0 || sWhiteSpace.find(text[last - 1]) != std::string_view::npos);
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
                const std::string_view token = readToken();
                if (token.empty() && !mIsClosed)
                    fail("the curve ends too early");
                return static_cast<float>(parseNumber<double>(token));
            }

            std::int32_t readInt() { return parseNumber<std::int32_t>(readToken()); }

            [[noreturn]] void fail(std::string_view problem) const { mFile.fail(problem, mTextOffset + mTokenStart); }

        private:
            const ByteReader& mFile;
            std::size_t mTextOffset;
            std::string_view mText;
            bool mIsClosed = false;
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

        if (textReader.readToken() != "BezierSpline")
            textReader.fail("the curve has no points");
        Curve curve;
        curve.mMinimum = textReader.readFloat();
        curve.mMaximum = textReader.readFloat();
        curve.mVariance = textReader.readFloat();
        if (textReader.readToken() != "{")
            textReader.fail("the curve has no points");

        constexpr std::size_t mostMissingPoints = 1000;
        const std::int32_t count = textReader.readInt();
        if (count <= 0)
            textReader.fail("the curve has no points");
        const auto points = static_cast<std::size_t>(count);
        if (points > textReader.getRemaining() / sSmallestPointSize + mostMissingPoints)
            textReader.fail("the curve has far fewer points than its count");
        curve.mPoints.reserve(points);
        for (std::size_t i = 0; i < points; ++i)
            curve.mPoints.push_back(readPoint(textReader));
        return curve;
    }
}
