// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fogdistance.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "vectors.hpp"

#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>

namespace
{
    Spt::Vector3 toEye(const SptViewer::Camera& camera, const Spt::Vector3& point)
    {
        const SptViewer::Matrix& matrix = camera.mWorldToEye;
        const auto row = [&](std::size_t number) {
            return matrix.at(number) * point.mX + matrix.at(4 + number) * point.mY + matrix.at(8 + number) * point.mZ
                + matrix.at(12 + number);
        };
        return { .mX = row(0), .mY = row(1), .mZ = row(2) };
    }

    void expectNear(const Spt::Vector3& actual, const Spt::Vector3& expected)
    {
        EXPECT_LT(SptViewer::getLength(SptViewer::difference(actual, expected)), 1e-3f)
            << actual.mX << " " << actual.mY << " " << actual.mZ;
    }

    TEST(OrbitCamera, LooksAlongYAtYaw0)
    {
        SptViewer::OrbitCamera orbit;
        orbit.setAngles(0, 0);
        orbit.setTarget({ .mX = 1, .mY = 2, .mZ = 3 });
        orbit.setDistance(10);
        const SptViewer::Camera camera = orbit.makeCamera(5);
        expectNear(camera.mPosition, { .mX = 1, .mY = -8, .mZ = 3 });
        expectNear(toEye(camera, { .mX = 1, .mY = 2, .mZ = 3 }), { .mX = 0, .mY = 0, .mZ = -10 });
        expectNear(toEye(camera, { .mX = 2, .mY = 2, .mZ = 5 }), { .mX = 1, .mY = 2, .mZ = -10 });
    }

    TEST(OrbitCamera, KeepsItsAxesAtRightAnglesEvenStraightAbove)
    {
        for (const float pitch : { -90.f, -30.f, 0.f, 45.f, 90.f })
        {
            SptViewer::OrbitCamera orbit;
            orbit.setAngles(130, pitch);
            const auto [right, up, backward] = orbit.getAxes();
            EXPECT_NEAR(SptViewer::getLength(right), 1, 1e-6f);
            EXPECT_NEAR(SptViewer::getLength(up), 1, 1e-6f);
            EXPECT_NEAR(SptViewer::dot(right, up), 0, 1e-6f);
            const Spt::Vector3 cross{ .mX = right.mY * up.mZ - right.mZ * up.mY,
                .mY = right.mZ * up.mX - right.mX * up.mZ,
                .mZ = right.mX * up.mY - right.mY * up.mX };
            expectNear(cross, backward);
        }
    }

    TEST(OrbitCamera, FitsTheWholeBox)
    {
        const Spt::Vector3 low{ .mX = -100, .mY = -80, .mZ = 0 };
        const Spt::Vector3 high{ .mX = 120, .mY = 90, .mZ = 600 };
        for (const float aspectRatio : { 0.5f, 1.f, 2.f })
        {
            SptViewer::OrbitCamera orbit;
            orbit.setAspectRatio(aspectRatio);
            orbit.fit(low, high);
            const SptViewer::Camera camera = orbit.makeCamera(1000);
            const float halfHeight = std::tan(camera.mVerticalFieldOfView / 2);
            for (const float x : { low.mX, high.mX })
                for (const float y : { low.mY, high.mY })
                    for (const float z : { low.mZ, high.mZ })
                    {
                        const Spt::Vector3 corner = toEye(camera, { .mX = x, .mY = y, .mZ = z });
                        EXPECT_LE(std::abs(corner.mY / corner.mZ), halfHeight);
                        EXPECT_LE(std::abs(corner.mX / corner.mZ), halfHeight * aspectRatio);
                        EXPECT_GT(-corner.mZ, camera.mNear);
                        EXPECT_LT(-corner.mZ, camera.mFar);
                    }
        }
    }

    TEST(FogDistance, IsTheDistanceStraightAheadAndLongerToTheSidesOfANarrowView)
    {
        constexpr float distance = 1000;
        constexpr float side = 300;
        const auto measure = [](float degrees, float aspectRatio, float rightward, float upward) {
            SptViewer::OrbitCamera orbit;
            orbit.setVerticalFieldOfView(degrees);
            orbit.setAspectRatio(aspectRatio);
            orbit.setDistance(distance);
            const SptViewer::CameraAxes axes = orbit.getAxes();
            return SptViewer::getFogDistance(
                SptViewer::sum(SptViewer::scaled(axes.mRight, rightward), SptViewer::scaled(axes.mUp, upward)),
                orbit.makeCamera(1));
        };
        constexpr float tolerance = 0.01f;
        EXPECT_NEAR(measure(20, 2, 0, 0), distance, tolerance);
        EXPECT_NEAR(measure(90, 1, side, 0), std::hypot(distance, side), tolerance);
        EXPECT_NEAR(measure(90, 2, side, 0), std::hypot(distance, side / 2), tolerance);
        EXPECT_NEAR(measure(90, 2, 0, side), std::hypot(distance, side), tolerance);
        EXPECT_NEAR(measure(60, 1, 0, side), std::hypot(distance, side * std::sqrt(3.f)), tolerance);
    }

    TEST(OrbitCamera, KeepsEveryAllowedDistanceWithoutZoom)
    {
        for (const float distance : { SptViewer::OrbitCamera::sClosest, SptViewer::OrbitCamera::sFurthest })
        {
            SptViewer::OrbitCamera orbit;
            orbit.setDistance(distance);
            orbit.zoom(1);
            EXPECT_EQ(orbit.getDistance(), distance);
        }
    }

    TEST(OrbitCamera, StaysUsableAtItsLimits)
    {
        SptViewer::OrbitCamera orbit;
        orbit.fit({}, {});
        orbit.turn(1000, 1000);
        for (int i = 0; i < 1000; ++i)
            orbit.zoom(0.5f);
        const SptViewer::Camera camera = orbit.makeCamera(0);
        EXPECT_GT(camera.mNear, 0);
        EXPECT_GE(camera.mFar, camera.mNear);
        EXPECT_TRUE(SptViewer::isFinite(camera.mPosition));
    }
}
