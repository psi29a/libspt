// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_GEOMETRYDIGEST_H
#define LIBSPT_TESTS_GEOMETRYDIGEST_H

#include "digest.hpp"

#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace SptTest
{
    inline void addTo(Digest& digest, const Spt::Vector3& vector)
    {
        digest.add(vector.mX).add(vector.mY).add(vector.mZ);
    }

    inline void addTo(Digest& digest, const Spt::Vector2& vector)
    {
        digest.add(vector.mX).add(vector.mY);
    }

    inline void addTo(Digest& digest, const Spt::Colour& colour)
    {
        for (const std::uint8_t channel : colour)
            digest.add(channel);
    }

    inline void addTo(Digest& digest, std::uint8_t value)
    {
        digest.add(value);
    }

    inline void addTo(Digest& digest, float value)
    {
        digest.add(value);
    }

    template <class T>
    std::string digestOf(const std::vector<T>& values)
    {
        Digest digest;
        for (const T& value : values)
            addTo(digest, value);
        return digest.get();
    }

    inline std::string digestOfStrip(const Spt::TriangleStrip& strip)
    {
        Digest digest;
        for (const std::uint32_t index : strip)
            digest.add(static_cast<std::uint16_t>(index));
        return digest.get();
    }

    template <class Get>
    std::string digestOfLeaves(const std::vector<Spt::Leaf>& leaves, Get&& get)
    {
        Digest digest;
        for (const Spt::Leaf& leaf : leaves)
            addTo(digest, get(leaf));
        return digest.get();
    }

    inline std::string digestOfCentres(const std::vector<Spt::Leaf>& leaves)
    {
        return digestOfLeaves(leaves, [](const Spt::Leaf& leaf) { return leaf.mCentre; });
    }
}

#endif
