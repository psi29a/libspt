// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_RANDOMGENERATOR_HPP
#define LIBSPT_RANDOMGENERATOR_HPP

#include <spt/game.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace Spt
{
    // Lets a test follow growth draw by draw
    class DrawObserver
    {
    public:
        DrawObserver() = default;
        DrawObserver(const DrawObserver&) = delete;
        DrawObserver& operator=(const DrawObserver&) = delete;
        virtual ~DrawObserver() = default;

        virtual void onDraw(float low, float high) = 0;
        virtual void onCurveReading(const void* curveTable, float x) = 0;
        virtual void onCurveSpread(const void* curveTable, float x) = 0;
    };

    class RandomGenerator
    {
    public:
        explicit RandomGenerator(Game game)
            : mGame(game)
        {
        }

        void seed(std::int32_t seed);
        void setState(double state) { mState = state; }

        void setObserver(DrawObserver* observer) { mObserver = observer; }
        DrawObserver* getObserver() const { return mObserver; }

        float draw();

        float drawBetween(float low, float high) { return static_cast<float>(drawUnroundedBetween(low, high)); }
        double drawUnroundedBetween(float low, float high);

    private:
        struct SeededTable
        {
            std::int32_t mSeed;
            double mState;
            std::array<float, 128> mTable;
        };

        float step();
        float drawPastTheTable();

        Game mGame;
        double mState = 1;
        std::array<float, 128> mTable{};
        std::optional<SeededTable> mLastSeeded;
        float mValueAfterTheTable = 106;
        DrawObserver* mObserver = nullptr;
    };
}

#endif
