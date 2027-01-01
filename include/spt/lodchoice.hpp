// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LODCHOICE_HPP
#define LIBSPT_LODCHOICE_HPP

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <optional>

namespace Spt
{
    struct DrawnLod
    {
        std::size_t mLod = 0;
        float mAlphaTest = 0;
    };

    bool isVisible(const DrawnLod& lod);

    // None, one, or two while one LOD fades into the next
    class DrawnLods
    {
    public:
        DrawnLods() = default;
        explicit DrawnLods(const DrawnLod& only)
            : mLods{ only }
            , mCount(1)
        {
        }
        DrawnLods(const DrawnLod& first, const DrawnLod& second)
            : mLods{ first, second }
            , mCount(2)
        {
        }

        std::size_t size() const { return mCount; }
        bool empty() const { return mCount == 0; }
        const DrawnLod* begin() const { return mLods.data(); }
        const DrawnLod* end() const { return mLods.data() + mCount; }
        const DrawnLod& operator[](std::size_t index) const { return mLods[index]; }
        const DrawnLod& front() const { return mLods[0]; }
        const DrawnLod& back() const { return mLods[mCount - 1]; }

    private:
        std::array<DrawnLod, 2> mLods{};
        std::size_t mCount = 0;
    };

    struct LodChoice
    {
        std::optional<DrawnLod> mBranches;
        std::optional<DrawnLod> mFronds;
        DrawnLods mLeaves;
        std::optional<DrawnLod> mBillboard; // counted as the LOD after the last leaf LOD
    };

    float getLodLevel(const TreeFile& file, const Vector3& tree, const Vector3& camera);

    LodChoice chooseLods(const TreeFile& file, float lodLevel, bool countsBillboard, Game game);
}

#endif
