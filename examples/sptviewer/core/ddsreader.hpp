// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_DDSREADER_HPP
#define SPTVIEWER_CORE_DDSREADER_HPP

#include "renderer.hpp"

#include <cstddef>
#include <span>

namespace SptViewer
{
    struct DdsTexture
    {
        Texture mLevels; // those of the file, at least one
        bool mHasAlphaChannel = false;
    };

    // Throws std::runtime_error for anything that isn't a whole DXT1, DXT3, DXT5 or RGB picture.
    // Smaller levels that are cut off are left out
    DdsTexture readDds(std::span<const std::byte> bytes);
}

#endif
