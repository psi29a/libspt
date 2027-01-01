// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../src/obstacles.hpp"

#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <random>
#include <vector>

namespace
{
    using Spt::Vector3;

    template <class Real>
    bool isNear(float other, float own, float reach)
    {
        return Real(other) - Real(reach) < Real(own) && Real(own) < Real(other) + Real(reach);
    }

    template <class Real>
    bool isAnyNear(const std::vector<Vector3>& others, const Vector3& own, float reach)
    {
        return std::ranges::any_of(others, [&](const Vector3& other) {
            return isNear<Real>(other.mX, own.mX, reach) && isNear<Real>(other.mY, own.mY, reach)
                && isNear<Real>(other.mZ, own.mZ, reach);
        });
    }

    struct Found
    {
        int mNear = 0;
        int mFree = 0;
    };

    template <class Real>
    Found compareWithEveryObstacle(const std::vector<Vector3>& places, float longestReach)
    {
        Spt::Obstacles<Real> obstacles(longestReach);
        std::vector<Vector3> added;
        Found found;
        for (const Vector3& place : places)
        {
            for (const float share : { 1.f, 0.99f, 0.3f })
            {
                const float reach = longestReach * share;
                const bool isExpected = isAnyNear<Real>(added, place, reach);
                EXPECT_EQ(obstacles.hasOneNear(place, reach), isExpected)
                    << place.mX << " " << place.mY << " " << place.mZ << " reach " << reach;
                ++(isExpected ? found.mNear : found.mFree);
            }
            obstacles.add(place);
            added.push_back(place);
        }
        obstacles.clear();
        EXPECT_FALSE(obstacles.hasOneNear(places.front(), longestReach));
        return found;
    }

    template <class Real>
    class Obstacles : public testing::Test
    {
    };

    using Reals = testing::Types<float, double>;
    TYPED_TEST_SUITE(Obstacles, Reals);

    TYPED_TEST(Obstacles, AreFoundAsIfEachWasChecked)
    {
        std::mt19937 random(1); // NOLINT(bugprone-random-generator-seed)
        for (const float farAway : { 0.f, 1000.f, -3e5f, 1.6e7f })
        {
            std::uniform_real_distribution<float> spread(farAway - 10, farAway + 10);
            std::vector<Vector3> places(300);
            for (Vector3& place : places)
                place = { .mX = spread(random), .mY = spread(random), .mZ = spread(random) };
            for (const float reach : { 0.7f, 1.f, 2.5f })
            {
                const Found found = compareWithEveryObstacle<TypeParam>(places, reach);
                EXPECT_GT(found.mNear, 0);
                EXPECT_GT(found.mFree, 0);
            }
        }
    }

    TYPED_TEST(Obstacles, OnTheEdgeOfTheReachAreFree)
    {
        Spt::Obstacles<TypeParam> obstacles(2);
        obstacles.add({ .mX = 8, .mY = 8, .mZ = 8 });
        EXPECT_FALSE(obstacles.hasOneNear({ .mX = 10, .mY = 8, .mZ = 8 }, 2));
        EXPECT_FALSE(obstacles.hasOneNear({ .mX = 8, .mY = 6, .mZ = 8 }, 2));
        EXPECT_TRUE(obstacles.hasOneNear({ .mX = 8, .mY = 8, .mZ = std::nextafter(10.f, 0.f) }, 2));
        EXPECT_TRUE(obstacles.hasOneNear({ .mX = std::nextafter(6.f, 7.f), .mY = 8, .mZ = 8 }, 2));
    }

    TYPED_TEST(Obstacles, TakeAnyNumber)
    {
        constexpr float infinity = std::numeric_limits<float>::infinity();
        constexpr float largest = std::numeric_limits<float>::max();
        constexpr float smallest = std::numeric_limits<float>::denorm_min();
        const std::array numbers{ 0.f, -0.f, 1.f, -1.f, smallest, 1e20f, largest, -largest, infinity, -infinity,
            std::numeric_limits<float>::quiet_NaN() };
        std::vector<Vector3> places;
        for (const float x : numbers)
            for (const float y : numbers)
                places.push_back({ .mX = x, .mY = y, .mZ = x });
        for (const float reach : { 0.f, -1.f, smallest, 1.f, 1e20f, largest, infinity })
            compareWithEveryObstacle<TypeParam>(places, reach);
    }
}
