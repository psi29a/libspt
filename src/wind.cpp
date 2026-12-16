// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/wind.hpp>

#include "arithmetic.hpp"

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <optional>

namespace Spt
{
    namespace
    {
        template <class Real>
        Vector2 ratesOf(float strength, const Vector2& settings)
        {
            return { .mX = rounded(Real(strength) * Real(180) * Real(settings.mX)),
                .mY = rounded(Real(strength) * Real(8) * Real(settings.mY)) };
        }

        template <class Real>
        WindState makeState(const GeneralWind& wind)
        {
            WindState state;
            if (wind.mSettings.has_value())
                state.mSettings = *wind.mSettings;
            if (wind.mStrength.has_value())
                state.mStrength = *wind.mStrength;
            state.mRates = ratesOf<Real>(state.mStrength, state.mSettings);
            return state;
        }

        template <class Real>
        void setStrength(WindState& wind, float strength, float time, float previousStrength, float previousPhase)
        {
            wind.mRates = ratesOf<Real>(strength, wind.mSettings);
            const float rateBefore = rounded(Real(8) * Real(previousStrength) * Real(wind.mSettings.mY));
            wind.mPhase
                = rounded((Real(previousPhase) + Real(time) * Real(rateBefore)) - Real(time) * Real(wind.mRates.mY));
            wind.mStrength = strength;
        }

        template <class Real>
        Vector3 move(const Vector3& position, float weight, const WindMatrix& matrix)
        {
            const Real x = position.mX;
            const Real y = position.mY;
            const Real z = position.mZ;
            const Real sway = weight;
            const auto moved = [&](std::size_t row, Real first, std::size_t firstRow, Real second,
                                   std::size_t secondRow) {
                return Real(rounded(((Real(matrix[firstRow + row]) * first + Real(matrix[secondRow + row]) * second)
                                        + Real(matrix[8 + row]) * z)
                    + Real(matrix[12 + row])));
            };
            const Real movedX = moved(0, y, 4, x, 0);
            const Real movedY = moved(1, x, 0, y, 4);
            const Real movedZ = moved(2, x, 0, y, 4);
            return { .mX = rounded(sway * (movedX - x) + x),
                .mY = rounded(y + sway * (movedY - y)),
                .mZ = rounded(z + (movedZ - z) * sway) };
        }
    }

    WindState makeWindState(const TreeFile& file, Game game)
    {
        const GeneralWind wind = file.mWind.value_or(GeneralWind());
        return game == Game::Fallout3 ? makeState<float>(wind) : makeState<double>(wind);
    }

    void setWindStrength(WindState& wind, float strength, float time, Game game, std::optional<float> previousStrength,
        std::optional<float> previousPhase)
    {
        if (strength < 0)
            return;
        const float strengthBefore = previousStrength.value_or(wind.mStrength);
        const float phaseBefore = previousPhase.value_or(wind.mPhase);
        if (game == Game::Fallout3)
            setStrength<float>(wind, strength, time, strengthBefore, phaseBefore);
        else
            setStrength<double>(wind, strength, time, strengthBefore, phaseBefore);
    }

    Vector3 moveByWind(const Vector3& position, float handedOutWeight, const WindMatrix& matrix, Game game)
    {
        return game == Game::Fallout3 ? move<float>(position, handedOutWeight, matrix)
                                      : move<double>(position, handedOutWeight, matrix);
    }
}
