// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_READTREE_HPP
#define LIBSPT_READTREE_HPP

#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>

namespace Spt
{
    class ReadError : public std::runtime_error
    {
    public:
        ReadError(std::string_view problem, std::size_t offset, std::optional<std::int32_t> blockTag);

        std::size_t getOffset() const noexcept { return mOffset; }
        std::optional<std::int32_t> getBlockTag() const noexcept { return mBlockTag; }

    private:
        std::size_t mOffset;
        std::optional<std::int32_t> mBlockTag;
    };

    struct ReadSettings
    {
        bool mFlipBillboardTextures = false;
    };

    TreeFile readTree(std::span<const std::byte> data, const ReadSettings& settings = {});
}

#endif
