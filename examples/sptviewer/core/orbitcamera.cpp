// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orbitcamera.hpp"

#include "renderer.hpp"
#include "vectors.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace SptViewer
{
    namespace
    {
        float toRadians(float degrees)
        {
            return degrees * std::numbers::pi_v<float> / 180;
        }
    }

    void OrbitCamera::setAngles(float yawDegrees, float pitchDegrees)
    {
        mYaw = std::remainder(yawDegrees, 360.f);
        mPitch = std::clamp(pitchDegrees, -sHighestPitch, sHighestPitch);
    }

    void OrbitCamera::turn(float yawDegrees, float pitchDegrees)
    {
        setAngles(mYaw + yawDegrees, mPitch + pitchDegrees);
    }

    void OrbitCamera::zoom(float factor)
    {
        mDistance = std::clamp(mDistance * factor, sClosest, sFurthest);
    }

    void OrbitCamera::fit(const Spt::Vector3& boxMinimum, const Spt::Vector3& boxMaximum)
    {
        const bool isEmpty = boxMinimum.mX > boxMaximum.mX;
        if (isEmpty)
            return;
        mTarget = scaled(sum(boxMinimum, boxMaximum), 0.5f);
        const float radius = getLength(difference(boxMaximum, boxMinimum)) / 2;
        const float halfHeight = toRadians(mVerticalFieldOfView) / 2;
        const float halfWidth = std::atan(std::tan(halfHeight) * mAspectRatio);
        mDistance = std::clamp(radius / std::sin(std::min(halfHeight, halfWidth)), sClosest, sFurthest);
    }

    CameraAxes OrbitCamera::getAxes() const
    {
        const float yawSine = std::sin(toRadians(mYaw));
        const float yawCosine = std::cos(toRadians(mYaw));
        const float pitchSine = std::sin(toRadians(mPitch));
        const float pitchCosine = std::cos(toRadians(mPitch));
        return { .mRight = { .mX = yawCosine, .mY = yawSine, .mZ = 0 },
            .mUp = { .mX = -yawSine * pitchSine, .mY = yawCosine * pitchSine, .mZ = pitchCosine },
            .mBackward = { .mX = yawSine * pitchCosine, .mY = -yawCosine * pitchCosine, .mZ = pitchSine } };
    }

    Spt::Vector3 OrbitCamera::getPosition() const
    {
        return sum(mTarget, scaled(getAxes().mBackward, mDistance));
    }

    Camera OrbitCamera::makeCamera(float radiusToShow) const
    {
        const auto [right, up, backward] = getAxes();
        const Spt::Vector3 position = getPosition();
        return { .mWorldToEye = { right.mX, up.mX, backward.mX, 0, //
                     right.mY, up.mY, backward.mY, 0, //
                     right.mZ, up.mZ, backward.mZ, 0, //
                     -dot(right, position), -dot(up, position), -dot(backward, position), 1 },
            .mPosition = position,
            .mVerticalFieldOfView = toRadians(mVerticalFieldOfView),
            .mAspectRatio = mAspectRatio,
            .mNear = std::max(mDistance - radiusToShow, mDistance / 100),
            .mFar = mDistance + radiusToShow };
    }
}
