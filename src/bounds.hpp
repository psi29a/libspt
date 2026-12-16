// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_BOUNDS_HPP
#define LIBSPT_BOUNDS_HPP

#include "leafmaps.hpp"

#include <spt/tree.hpp>
#include <spt/treefile.hpp>

namespace Spt
{
    template <class Real>
    Bounds findBounds(const Tree& tree, const LeafMaps<Real>& leafMaps);

    template <class Real>
    void addSelfShadowCoordinates(const SelfShadow& shadow, const Bounds& bounds, Geometry& geometry);
}

#endif
