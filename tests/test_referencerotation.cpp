// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/referencerotation.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <numbers>

namespace
{
    using Spt::Vector3;

    constexpr float sQuarterTurn = std::numbers::pi_v<float> / 2;

    void expectNear(const Vector3& actual, const Vector3& expected)
    {
        constexpr float tolerance = 1e-6f;
        EXPECT_NEAR(actual.mX, expected.mX, tolerance);
        EXPECT_NEAR(actual.mY, expected.mY, tolerance);
        EXPECT_NEAR(actual.mZ, expected.mZ, tolerance);
    }

    TEST(ReferenceRotation, TurnsClockwiseAboutEachAxis)
    {
        const Vector3 point{ .mX = 1, .mY = 2, .mZ = 3 };
        const auto turnedBy = [&](const Vector3& angles) {
            return Spt::turnFromTreeToWorld(Spt::makeReferenceRotation(angles), point);
        };
        expectNear(turnedBy({}), point);
        expectNear(turnedBy({ .mX = sQuarterTurn, .mY = 0, .mZ = 0 }), { .mX = 1, .mY = 3, .mZ = -2 });
        expectNear(turnedBy({ .mX = 0, .mY = sQuarterTurn, .mZ = 0 }), { .mX = -3, .mY = 2, .mZ = 1 });
        expectNear(turnedBy({ .mX = 0, .mY = 0, .mZ = sQuarterTurn }), { .mX = 2, .mY = -1, .mZ = 3 });
    }

    TEST(ReferenceRotation, TurnsAboutTheVerticalFirstAndAboutXLast)
    {
        const Spt::ReferenceRotation rotation
            = Spt::makeReferenceRotation({ .mX = sQuarterTurn, .mY = sQuarterTurn, .mZ = sQuarterTurn });
        // z: (2, -1, 3), then y: (-3, -1, 2), then x
        expectNear(Spt::turnFromTreeToWorld(rotation, { .mX = 1, .mY = 2, .mZ = 3 }), { .mX = -3, .mY = 2, .mZ = 1 });
    }

    TEST(ReferenceRotation, IsUndoneOnTheWayBack)
    {
        const Spt::ReferenceRotation rotation = Spt::makeReferenceRotation({ .mX = 0.3f, .mY = -1.1f, .mZ = 2.5f });
        const Vector3 point{ .mX = 0.5f, .mY = -0.25f, .mZ = 0.75f };
        expectNear(Spt::turnFromWorldToTree(rotation, Spt::turnFromTreeToWorld(rotation, point)), point);
    }
}
