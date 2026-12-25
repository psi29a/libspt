// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_PNGWRITER_HPP
#define SPTVIEWER_CORE_PNGWRITER_HPP

#include "renderer.hpp"

#include <cstddef>
#include <vector>

namespace SptViewer
{
    // Without compression, and without the alpha
    std::vector<std::byte> makePng(const Image& image);
}

#endif
