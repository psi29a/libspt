// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/sunlight.hpp>

#include "../arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <cmath>
#include <cstdint>

namespace Spt
{
    namespace
    {
        constexpr double sHoursPerDay = 24;

        // Oblivion.esm changes the fading time of the executable, and Fallout3.esm the extremes
        constexpr Vector3 sOblivionExtremes{ .mX = -400, .mY = 25, .mZ = -100 };
        constexpr Vector3 sFallout3Extremes{ .mX = 800, .mY = -100, .mZ = -100 };
        constexpr float sOblivionFadingHours = 0.5f;
        constexpr float sFallout3FadingHours = 2;

        struct Daylight
        {
            double mRise = 0;
            double mFall = 0;
        };

        Daylight findDaylight(const ClimateTimes& climate, double fadingHours, Game game)
        {
            constexpr double unitsPerHour = 6;
            const bool isFallout3 = game == Game::Fallout3;
            const double rise
                = isFallout3 ? (climate.mSunriseBegin + climate.mSunriseEnd) / 2.0 : climate.mSunriseBegin;
            const double fall = isFallout3 ? (climate.mSunsetBegin + climate.mSunsetEnd) / 2.0 : climate.mSunsetEnd;
            return { .mRise = rise / unitsPerHour - fadingHours / 2, .mFall = fall / unitsPerHour + fadingHours / 2 };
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
        const bool isFallout3 = game == Game::Fallout3;
        const Vector3 extremes = settings.mExtremes.value_or(isFallout3 ? sFallout3Extremes : sOblivionExtremes);
        const double fadingHours
            = settings.mFadingHours.value_or(isFallout3 ? sFallout3FadingHours : sOblivionFadingHours);
        const double swing = findSwing(hourOfDay, findDaylight(climate, fadingHours, game));
        const double x = (isFallout3 ? -swing : swing) * extremes.mX;
        const double length = std::hypot(x, extremes.mY, extremes.mZ);
        if (length == 0)
            return {};
        return { .mX = rounded(x / length), .mY = rounded(extremes.mY / length), .mZ = rounded(extremes.mZ / length) };
    }
}
