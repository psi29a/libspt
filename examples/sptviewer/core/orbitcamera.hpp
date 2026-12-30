// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_ORBITCAMERA_HPP
#define SPTVIEWER_CORE_ORBITCAMERA_HPP

#include "renderer.hpp"

#include <spt/treefile.hpp>

namespace SptViewer
{
    struct CameraAxes
    {
        Spt::Vector3 mRight;
        Spt::Vector3 mUp;
        Spt::Vector3 mBackward;
    };

    // Looks at a point from a distance. At yaw 0 it looks along +y, and a growing yaw moves it
    // counterclockwise around the tree, seen from above
    class OrbitCamera
    {
    public:
        static constexpr float sHighestPitch = 90;
        static constexpr float sClosest = 1e-3f;
        static constexpr float sFurthest = 1e7f;

        void setAngles(float yawDegrees, float pitchDegrees);
        void setVerticalFieldOfView(float degrees) { mVerticalFieldOfView = degrees; }
        void setAspectRatio(float widthOverHeight) { mAspectRatio = widthOverHeight; }
        void setTarget(const Spt::Vector3& target) { mTarget = target; }
        void setDistance(float distance) { mDistance = distance; }

        void turn(float yawDegrees, float pitchDegrees);
        void zoom(float factor);

        // Looks at the box's middle, from where a sphere around the box fills the picture
        void fit(const Spt::Vector3& boxMinimum, const Spt::Vector3& boxMaximum);

        float getDistance() const { return mDistance; }
        const Spt::Vector3& getTarget() const { return mTarget; }
        CameraAxes getAxes() const;
        Spt::Vector3 getPosition() const;

        // The near and far planes leave room for everything within the radius around the target
        Camera makeCamera(float radiusToShow) const;

    private:
        float mYaw = 30;
        float mPitch = 10;
        float mVerticalFieldOfView = 45;
        float mAspectRatio = 1;
        float mDistance = 1000;
        Spt::Vector3 mTarget;
    };
}

#endif
