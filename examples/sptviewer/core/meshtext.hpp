// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_MESHTEXT_HPP
#define SPTVIEWER_CORE_MESHTEXT_HPP

#include "loadedtree.hpp"

#include <string>

namespace SptViewer
{
    // The grown geometry at rest, as docs/library/viewer.md describes it
    std::string makeMeshText(const LoadedTree& tree);
}

#endif
