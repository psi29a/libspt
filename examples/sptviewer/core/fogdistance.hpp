// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_FOGDISTANCE_HPP
#define SPTVIEWER_CORE_FOGDISTANCE_HPP

#include "renderer.hpp"

#include <spt/treefile.hpp>

namespace SptViewer
{
    // The length of the clip-space x, y and z, as if the near plane were at the eye and the far one endlessly far
    float getFogDistance(const Spt::Vector3& position, const Camera& camera);
}

#endif
