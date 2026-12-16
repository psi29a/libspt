// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_COLOUR_HPP
#define LIBSPT_COLOUR_HPP

#include "arithmetic.hpp"

#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cstdint>

namespace Spt
{
    inline Colour packColour(const Vector3& colour)
    {
        const auto channel = [](float value) {
            return static_cast<std::uint8_t>(truncated(static_cast<double>(std::clamp(value, 0.f, 1.f)) * 255));
        };
        return { channel(colour.mX), channel(colour.mY), channel(colour.mZ), 255 };
    }

    inline Colour packShadedColour(const Vector3& colour, std::uint8_t shade)
    {
        return packColour(scaled(colour, static_cast<float>(shade) / 255.f));
    }

    inline Vector3 unpackColour(const Colour& colour)
    {
        const auto channel = [](std::uint8_t value) { return static_cast<float>(value) / 255.f; };
        return { .mX = channel(colour[0]), .mY = channel(colour[1]), .mZ = channel(colour[2]) };
    }
}

#endif
