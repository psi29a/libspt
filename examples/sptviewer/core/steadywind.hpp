// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_STEADYWIND_HPP
#define SPTVIEWER_CORE_STEADYWIND_HPP

#include <spt/game.hpp>
#include <spt/games/winddriver.hpp>

namespace SptViewer
{
    // Moves the games' wind on in steps of one size, so that the same time always gives the same wind
    class SteadyWind
    {
    public:
        static constexpr int sStepsPerSecond = 60;
        static constexpr float sLongestTime = 3600;

        void advance(double seconds, float speed, Spt::Game game);

        const Spt::DrivenWind& get() const { return mWind; }

    private:
        Spt::DrivenWind mWind;
        double mWaitingSteps = 0;
    };
}

#endif
