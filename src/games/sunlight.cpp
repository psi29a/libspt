// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/sunlight.hpp>

#include "../arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <cmath>
#include <cstdint>
#include <optional>

namespace Spt
{
    namespace
    {
        constexpr double sHoursPerDay = 24;
        constexpr double sClimateUnitsPerHour = 6;

        // Oblivion.esm changes the times of the executable, and Fallout3.esm the extremes
        constexpr Vector3 sOblivionExtremes{ .mX = -400, .mY = 25, .mZ = -100 };
        constexpr Vector3 sFallout3Extremes{ .mX = 800, .mY = -100, .mZ = -100 };
        constexpr float sOblivionFadingHours = 0.5f;
        constexpr float sFallout3FadingHours = 2;
        constexpr float sOblivionColourExtensionHours = 1;
        constexpr float sFallout3ColourExtensionHours = 0.5f;

        struct Daylight
        {
            double mRise = 0;
            double mFall = 0;
        };

        Daylight findDaylight(const ClimateTimes& climate, double fadingHours, Game game)
        {
            const bool isFallout3 = game == Game::Fallout3;
            const double rise
                = isFallout3 ? (climate.mSunriseBegin + climate.mSunriseEnd) / 2.0 : climate.mSunriseBegin;
            const double fall = isFallout3 ? (climate.mSunsetBegin + climate.mSunsetEnd) / 2.0 : climate.mSunsetEnd;
            return { .mRise = rise / sClimateUnitsPerHour - fadingHours / 2,
                .mFall = fall / sClimateUnitsPerHour + fadingHours / 2 };
        }

        // 1 at sunrise and -1 at sunset
        double findSwing(double hour, const Daylight& daylight)
        {
            const double length = daylight.mFall - daylight.mRise;
            if (daylight.mRise < hour && hour < daylight.mFall)
                return 1 - 2 * (hour - daylight.mRise) / length;
            const double sinceFall
                = hour < daylight.mFall ? hour - daylight.mFall + sHoursPerDay : hour - daylight.mFall;
            const double night = sHoursPerDay - length;
            return night > 0 ? 2 * sinceFall / night - 1 : -1;
        }

        struct SunPlace
        {
            Vector3 mExtremes;
            double mX = 0;
        };

        SunPlace findSunPlace(float hourOfDay, const ClimateTimes& climate, const SunPathSettings& settings, Game game)
        {
            const bool isFallout3 = game == Game::Fallout3;
            const Vector3 extremes = settings.mExtremes.value_or(isFallout3 ? sFallout3Extremes : sOblivionExtremes);
            const double fadingHours
                = settings.mFadingHours.value_or(isFallout3 ? sFallout3FadingHours : sOblivionFadingHours);
            const double swing = findSwing(hourOfDay, findDaylight(climate, fadingHours, game));
            return { .mExtremes = extremes, .mX = (isFallout3 ? swing : -swing) * extremes.mX };
        }

        Vector3 mixed(const Vector3& first, const Vector3& second, double shareOfSecond)
        {
            return forEachComponent(first, second,
                [&](float one, float two) { return rounded(one * (1 - shareOfSecond) + two * shareOfSecond); });
        }

        struct Twilight
        {
            double mBegin = 0;
            double mEnd = 0;

            bool contains(double hour) const { return mBegin < hour && hour < mEnd; }

            Vector3 mix(double hour, const Vector3& before, const Vector3& middle, const Vector3& after) const
            {
                const double progress = 2 * (hour - mBegin) / (mEnd - mBegin);
                return progress < 1 ? mixed(before, middle, progress) : mixed(middle, after, progress - 1);
            }
        };
    }

    Vector3 getRoomLightDirection(std::uint32_t degreesAround, std::uint32_t degreesUp)
    {
        const SineCosine around = sineCosineOfDegrees(static_cast<float>(degreesAround));
        const SineCosine upward = sineCosineOfDegrees(static_cast<float>(degreesUp));
        return { .mX = around.mCosine * upward.mCosine, .mY = -around.mSine * upward.mCosine, .mZ = upward.mSine };
    }

    Vector3 getSunlightDirection(
        float hourOfDay, const ClimateTimes& climate, const SunPathSettings& settings, Game game)
    {
        const auto [extremes, sunX] = findSunPlace(hourOfDay, climate, settings, game);
        const double length = std::hypot(sunX, extremes.mY, extremes.mZ);
        if (length == 0)
            return {};
        return {
            .mX = rounded(-sunX / length), .mY = rounded(extremes.mY / length), .mZ = rounded(extremes.mZ / length)
        };
    }

    Vector3 getSunInSky(float hourOfDay, const ClimateTimes& climate, const SunPathSettings& settings, Game game)
    {
        const auto [extremes, sunX] = findSunPlace(hourOfDay, climate, settings, game);
        return { .mX = rounded(sunX),
            .mY = extremes.mY,
            .mZ = rounded(std::abs(static_cast<double>(extremes.mX)) - std::abs(sunX)) };
    }

    Vector3 getSunlightColour(float hourOfDay, const ClimateTimes& climate, const SunlightColours& colours, Game game,
        std::optional<float> extensionHours)
    {
        const double extension = extensionHours.value_or(
            game == Game::Fallout3 ? sFallout3ColourExtensionHours : sOblivionColourExtensionHours);
        const Twilight sunrise{ .mBegin = climate.mSunriseBegin / sClimateUnitsPerHour - extension,
            .mEnd = climate.mSunriseEnd / sClimateUnitsPerHour };
        const Twilight sunset{ .mBegin = climate.mSunsetBegin / sClimateUnitsPerHour,
            .mEnd = climate.mSunsetEnd / sClimateUnitsPerHour + extension };
        if (sunrise.contains(hourOfDay))
            return sunrise.mix(hourOfDay, colours.mNight, colours.mSunrise, colours.mDay);
        if (sunset.contains(hourOfDay))
            return sunset.mix(hourOfDay, colours.mDay, colours.mSunset, colours.mNight);
        return sunrise.mEnd <= hourOfDay && hourOfDay <= sunset.mBegin ? colours.mDay : colours.mNight;
    }

    Vector3 mixSunlightOfWeathers(const Vector3& oldColour, const Vector3& newColour, float arrivedShare)
    {
        return mixed(oldColour, newColour, arrivedShare);
    }
}
