// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/physicsshapes.hpp>

#include "../arithmetic.hpp"

#include <spt/treefile.hpp>

#include <variant>
#include <vector>

namespace Spt
{
    namespace
    {
        Vector3 raised(const Vector3& position, float height)
        {
            return sum(position, { .mX = 0, .mY = 0, .mZ = height });
        }

        class ShapeMaker
        {
        public:
            explicit ShapeMaker(float scale)
                : mScale(scale)
            {
            }

            PhysicsShape operator()(const CollisionSphere& sphere) const
            {
                return PhysicsSphere{ .mCentre = scaled(sphere.mPosition, mScale), .mRadius = sphere.mRadius * mScale };
            }

            PhysicsShape operator()(const CollisionCapsule& capsule) const
            {
                const Vector3 foot = scaled(capsule.mPosition, mScale);
                const float radius = capsule.mRadius * mScale;
                return PhysicsCapsule{ .mBottomCentre = raised(foot, radius),
                    .mTopCentre = raised(foot, capsule.mLength * mScale - radius),
                    .mRadius = radius };
            }

            PhysicsShape operator()(const CollisionBox& box) const
            {
                const Vector3 halfSize = scaled(box.mSize, mScale * 0.5f);
                return PhysicsBox{ .mCentre = raised(scaled(box.mPosition, mScale), halfSize.mZ),
                    .mHalfSize = halfSize };
            }

        private:
            float mScale;
        };
    }

    std::vector<PhysicsShape> makePhysicsShapes(const TreeFile& file, float scale)
    {
        const bool onlySpheresCount = file.mCollisionObjects.size() > 1;
        std::vector<PhysicsShape> shapes;
        for (const CollisionObject& object : file.mCollisionObjects)
            if (!onlySpheresCount || std::holds_alternative<CollisionSphere>(object))
                shapes.push_back(std::visit(ShapeMaker(scale), object));
        return shapes;
    }
}
