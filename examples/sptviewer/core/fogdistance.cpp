// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fogdistance.hpp"

#include "renderer.hpp"

#include <spt/treefile.hpp>

#include <cmath>
#include <cstddef>

namespace SptViewer
{
    float getFogDistance(const Spt::Vector3& position, const Camera& camera)
    {
        const auto seenAlong = [&](std::size_t axis) {
            const Matrix& matrix = camera.mWorldToEye;
            return position.mX * matrix.at(axis) + position.mY * matrix.at(4 + axis) + position.mZ * matrix.at(8 + axis)
                + matrix.at(12 + axis);
        };
        const float height = std::tan(camera.mVerticalFieldOfView / 2);
        return std::hypot(seenAlong(0) / (height * camera.mAspectRatio), seenAlong(1) / height, seenAlong(2));
    }
}
