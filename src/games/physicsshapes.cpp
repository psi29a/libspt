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

        template <class Real>
        class ShapeMaker
        {
        public:
            explicit ShapeMaker(float scale)
                : mScale(scale)
            {
            }

            PhysicsShape operator()(const CollisionSphere& sphere) const
            {
                return PhysicsSphere{ .mCentre = inPhysicsUnits(sphere.mPosition),
                    .mRadius = inPhysicsUnits(sphere.mRadius) };
            }

            PhysicsShape operator()(const CollisionCapsule& capsule) const
            {
                const Vector3 foot = inPhysicsUnits(capsule.mPosition);
                const float radius = inPhysicsUnits(capsule.mRadius);
                const float length = inPhysicsUnits(capsule.mLength);
                const float top = rounded((Real(foot.mZ) + Real(length)) - Real(radius));
                return PhysicsCapsule{ .mBottomCentre = raised(foot, radius),
                    .mTopCentre = { .mX = foot.mX, .mY = foot.mY, .mZ = top },
                    .mRadius = radius };
            }

            PhysicsShape operator()(const CollisionBox& box) const
            {
                const Vector3 halfSize = scaled(inPhysicsUnits(box.mSize), 0.5f);
                return PhysicsBox{ .mCentre = raised(inPhysicsUnits(box.mPosition), halfSize.mZ),
                    .mHalfSize = halfSize };
            }

        private:
            float inPhysicsUnits(float length) const
            {
                constexpr Real unit = static_cast<Real>(0.14287672936916351);
                return rounded(Real(length) * unit) * mScale;
            }

            Vector3 inPhysicsUnits(const Vector3& vector) const
            {
                return {
                    .mX = inPhysicsUnits(vector.mX), .mY = inPhysicsUnits(vector.mY), .mZ = inPhysicsUnits(vector.mZ)
                };
            }

            float mScale;
        };

        template <class Real>
        std::vector<PhysicsShape> makeShapes(const std::vector<CollisionObject>& objects, float scale)
        {
            const bool onlySpheresCount = objects.size() > 1;
            std::vector<PhysicsShape> shapes;
            for (const CollisionObject& object : objects)
                if (!onlySpheresCount || std::holds_alternative<CollisionSphere>(object))
                    shapes.push_back(std::visit(ShapeMaker<Real>(scale), object));
            return shapes;
        }
    }

    std::vector<PhysicsShape> makePhysicsShapes(
        const TreeFile& file, float referenceScale, Game game, float treeSizeConversion)
    {
        const float scale = treeSizeConversion * referenceScale;
        return game == Game::Fallout3 ? makeShapes<float>(file.mCollisionObjects, scale)
                                      : makeShapes<double>(file.mCollisionObjects, scale);
    }
}
