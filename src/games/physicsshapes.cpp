// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/physicsshapes.hpp>

#include "../arithmetic.hpp"

#include <spt/game.hpp>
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

        // Fallout 3 has the unit as a float, and rounds each step
        template <class Real>
        class ShapeMaker
        {
        public:
            ShapeMaker(float scale, double unit)
                : mScale(scale)
                , mUnit(static_cast<Real>(unit))
            {
            }

            PhysicsShape operator()(const CollisionSphere& sphere) const
            {
                return PhysicsSphere{ .mCentre = convert(sphere.mPosition), .mRadius = convert(sphere.mRadius) };
            }

            PhysicsShape operator()(const CollisionCapsule& capsule) const
            {
                const Vector3 foot = convert(capsule.mPosition);
                const float radius = convert(capsule.mRadius);
                const float top = rounded((Real(foot.mZ) + Real(convert(capsule.mLength))) - Real(radius));
                return PhysicsCapsule{ .mBottomCentre = raised(foot, radius),
                    .mTopCentre = { .mX = foot.mX, .mY = foot.mY, .mZ = top },
                    .mRadius = radius };
            }

            PhysicsShape operator()(const CollisionBox& box) const
            {
                const Vector3 halfSize = scaled(convert(box.mSize), 0.5f);
                return PhysicsBox{ .mCentre = raised(convert(box.mPosition), halfSize.mZ), .mHalfSize = halfSize };
            }

        private:
            float convert(float value) const { return rounded(Real(value) * mUnit) * mScale; }

            Vector3 convert(const Vector3& vector) const
            {
                return { .mX = convert(vector.mX), .mY = convert(vector.mY), .mZ = convert(vector.mZ) };
            }

            float mScale;
            Real mUnit;
        };

        template <class Real>
        std::vector<PhysicsShape> makeShapes(const TreeFile& file, const ShapeMaker<Real>& maker)
        {
            const bool onlySpheresCount = file.mCollisionObjects.size() > 1;
            std::vector<PhysicsShape> shapes;
            for (const CollisionObject& object : file.mCollisionObjects)
                if (!onlySpheresCount || std::holds_alternative<CollisionSphere>(object))
                    shapes.push_back(std::visit(maker, object));
            return shapes;
        }
    }

    std::vector<PhysicsShape> makePhysicsShapes(
        const TreeFile& file, float scale, Game game, double physicsUnitsPerGameUnit)
    {
        if (game == Game::Fallout3)
            return makeShapes(file, ShapeMaker<float>(scale, physicsUnitsPerGameUnit));
        return makeShapes(file, ShapeMaker<double>(scale, physicsUnitsPerGameUnit));
    }
}
