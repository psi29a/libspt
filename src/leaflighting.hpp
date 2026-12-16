// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LEAFLIGHTING_HPP
#define LIBSPT_LEAFLIGHTING_HPP

#include "branch.hpp"

#include <spt/growtree.hpp>
#include <spt/treefile.hpp>

#include <vector>

namespace Spt
{
    bool isStaticallyLit(const TreeFile& file);

    template <class Real>
    void lightLeaves(const TreeFile& file, const std::vector<Light>& lights, std::vector<GrownLeaf>& leaves);
}

#endif
