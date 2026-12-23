// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_ORACLELIGHTS_H
#define LIBSPT_TESTS_ORACLELIGHTS_H

#include <spt/growtree.hpp>

#include <vector>

namespace SptTest
{
    // docs/spec/spt-growth.md, "Inputs of the oracles", spt-leaf-lighting
    inline std::vector<Spt::Light> makeOracleLights()
    {
        Spt::Light sun;
        sun.mPositionOrDirection = { .mX = 0.3f, .mY = 0.5f, .mZ = 0.8f };
        sun.mDiffuse = { .mX = 0.9f, .mY = 0.8f, .mZ = 0.7f };
        sun.mSpecular = { .mX = 0.2f, .mY = 0.3f, .mZ = 0.4f };
        sun.mIsPositional = false;
        sun.mConstantAttenuation = 1;
        sun.mLinearAttenuation = 0;
        sun.mQuadraticAttenuation = 0;

        Spt::Light lamp;
        lamp.mPositionOrDirection = { .mX = 10, .mY = -5, .mZ = 20 };
        lamp.mDiffuse = { .mX = 0.5f, .mY = 0.6f, .mZ = 0.7f };
        lamp.mSpecular = { .mX = 0.1f, .mY = 0.1f, .mZ = 0.1f };
        lamp.mIsPositional = true;
        lamp.mConstantAttenuation = 1;
        lamp.mLinearAttenuation = 0.01f;
        lamp.mQuadraticAttenuation = 0.001f;
        return { sun, lamp };
    }
}

#endif
