// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "steadywind.hpp"

#include <spt/game.hpp>
#include <spt/games/winddriver.hpp>

namespace SptViewer
{
    void SteadyWind::advance(double seconds, float speed, Spt::Game game)
    {
        constexpr double roundingError = 1e-6;
        mWaitingSteps += seconds * sStepsPerSecond;
        for (; mWaitingSteps >= 1 - roundingError; --mWaitingSteps)
            Spt::advanceWind(mWind, speed, 1.f / sStepsPerSecond, {}, game);
    }
}
