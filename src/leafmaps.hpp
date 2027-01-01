// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LEAFMAPS_HPP
#define LIBSPT_LEAFMAPS_HPP

#include "randomgenerator.hpp"

#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Spt
{
    // Every leaf map gives two entries, one the mirror image of the other
    template <class Real>
    class LeafMaps
    {
    public:
        explicit LeafMaps(const TreeFile& file);

        std::optional<std::int32_t> pickEntry(float blossomX, RandomGenerator& random) const;

        std::size_t getEntryCount() const { return 2 * mMaps.size(); }
        const LeafMap& getMap(std::int32_t entry) const;
        const Vector2& getSize(std::int32_t entry) const;
        float getLargerSize(std::int32_t entry) const;

        float getLongestReach(float collisionReach) const;
        float getMergeReach(float collisionReach) const;
        float getBoundsReach(std::int32_t entry) const;
        Quad getCorners(std::int32_t entry, float sizeFactor) const;
        std::vector<Quad> getTextureCoordinates(const TreeFile& file, bool isFlipped) const;

    private:
        std::vector<LeafMap> mMaps;
        std::vector<Vector2> mSizes;
        std::vector<std::int32_t> mLeafEntries;
        std::vector<std::int32_t> mBlossomEntries;
        float mBlossomStart;
        float mBlossomShare;
    };

    extern template class LeafMaps<float>;
    extern template class LeafMaps<double>;
}

#endif
