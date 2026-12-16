// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_LODSORT_HPP
#define LIBSPT_LODSORT_HPP

#include <cstddef>
#include <vector>

namespace Spt
{
    struct KeyedItem
    {
        float mKey = 0;
        std::size_t mItem = 0;
    };

    // Highest key first. Equal keys end up where the games' unstable sort leaves them.
    void sortByKey(std::vector<KeyedItem>& items);
}

#endif
