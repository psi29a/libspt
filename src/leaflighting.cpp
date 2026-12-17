// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "leaflighting.hpp"

#include "arithmetic.hpp"
#include "branch.hpp"
#include "colour.hpp"
#include "levelvalues.hpp"
#include "tags.hpp"

#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace Spt
{
    namespace
    {
        using Material = std::array<float, 13>;

        Vector3 colourAt(const Material& material, std::size_t index)
        {
            return { .mX = material[index], .mY = material[index + 1], .mZ = material[index + 2] };
        }

        template <class Real>
        float attenuationOf(const Light& light, const Vector3& centre)
        {
            if (!light.mIsPositional)
                return 1;
            const float distance = approximateDistance<Real>({}, difference(light.mPositionOrDirection, centre));
            const float divisor = rounded(Real(light.mQuadraticAttenuation) * Real(distance) * Real(distance)
                + Real(light.mConstantAttenuation) + Real(distance) * Real(light.mLinearAttenuation));
            return divisor == 0 ? 1.f : 1.f / divisor;
        }

        struct LitLeaf
        {
            Vector3 mColour;
            Vector3 mBrightestLight;
        };

        template <class Real>
        LitLeaf lightLeaf(const Leaf& leaf, const std::vector<Light>& lights, const Material& material, float darkest)
        {
            const Vector3 colour = unpackColour(leaf.mColour);
            const Vector3& normal = leaf.mNormal;
            LitLeaf result;
            float brightest = -1;
            for (const Light& light : lights)
            {
                const Vector3 toLight
                    = normalised<Real>(light.mIsPositional ? difference(light.mPositionOrDirection, leaf.mCentre)
                                                           : light.mPositionOrDirection);
                float facing = rounded((Real(normal.mZ) * Real(toLight.mZ) + Real(toLight.mX) * Real(normal.mX))
                    + Real(normal.mY) * Real(toLight.mY));
                if (facing > brightest)
                {
                    brightest = facing;
                    result.mBrightestLight = light.mPositionOrDirection;
                }
                facing = std::max(facing, 0.f);
                const Real level = Real(rounded(Real(darkest) + (Real(1) - Real(darkest)) * Real(facing)));
                const Real attenuation = attenuationOf<Real>(light, leaf.mCentre);
                const Vector3 specular = forEachComponent(
                    light.mSpecular, colourAt(material, 3), [](float one, float two) { return one * two; });
                const Vector3 lit{
                    .mX = rounded(Real(colour.mX) * level * Real(light.mDiffuse.mX)),
                    .mY = rounded(Real(light.mDiffuse.mY) * level * Real(colour.mY)),
                    .mZ = rounded(level * Real(light.mDiffuse.mZ) * Real(colour.mZ)),
                };
                const Vector3 received = scaled(sum(lit, specular), rounded(attenuation));
                result.mColour = sum(sum(received, colourAt(material, 9)), result.mColour);
            }
            return result;
        }

        template <class Real>
        float levelByAngle(const Vector3& centre, const Vector3& light, float darkest)
        {
            constexpr Vector3 firstBoxCentre{ .mX = 0.5f, .mY = 0.5f, .mZ = 0.5f };
            const Vector3 toLeaf = normalised<Real>(difference(centre, firstBoxCentre));
            const Vector3 toLight = normalised<Real>(difference(light, firstBoxCentre));
            const double cosine = std::clamp(static_cast<double>(dot<Real>(toLeaf, toLight)), -1.0, 1.0);
            const float angle = rounded(std::acos(cosine));
            const float facing = rounded((Real(rounded(std::cos(static_cast<double>(angle)))) + Real(1)) * Real(0.5));
            return rounded(Real(darkest) + Real(facing) * (Real(1) - Real(darkest)));
        }
    }

    bool isStaticallyLit(const TreeFile& file)
    {
        return require(require(file.mLeafLighting, LightingStart).mMethod, LeafLightingMethod) != 0;
    }

    template <class Real>
    void lightLeaves(const TreeFile& file, const std::vector<Light>& lights, std::vector<GrownLeaf>& leaves)
    {
        constexpr unsigned byLights = 1;
        constexpr unsigned byAngle = 2;
        const LeafLighting& lighting = require(file.mLeafLighting, LightingStart);
        const auto methods = static_cast<unsigned>(require(lighting.mStaticMethods, StaticLeafLightingMethods));
        const float darkest = require(lighting.mDarkestLevel, DarkestLeafLevel);
        const Material& material = require(lighting.mMaterial, LeafMaterial);
        for (GrownLeaf& leaf : leaves)
        {
            Colour& colour = leaf.mLeaf.mColour;
            const LitLeaf lit = lightLeaf<Real>(leaf.mLeaf, lights, material, darkest);
            if ((methods & byLights) != 0)
                colour = packColour(lit.mColour);
            if ((methods & byAngle) != 0)
                colour = packShadedColour(
                    scaled(unpackColour(colour), levelByAngle<Real>(leaf.mLeaf.mCentre, lit.mBrightestLight, darkest)),
                    leaf.mShade);
        }
    }

    template void lightLeaves<float>(const TreeFile&, const std::vector<Light>&, std::vector<GrownLeaf>&);
    template void lightLeaves<double>(const TreeFile&, const std::vector<Light>&, std::vector<GrownLeaf>&);
}
