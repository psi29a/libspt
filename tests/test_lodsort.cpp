// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "../src/lodsort.hpp"
#include "digest.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace
{
    struct SortCase
    {
        std::size_t mCount;
        std::size_t mDifferentKeys;
        std::string mOrder;
    };

    std::vector<Spt::KeyedItem> makeItems(const SortCase& sortCase)
    {
        std::vector<Spt::KeyedItem> items;
        items.reserve(sortCase.mCount);
        for (std::size_t i = 0; i < sortCase.mCount; ++i)
            items.push_back(
                { .mKey = static_cast<float>((i * i * 7 + i * 3) % 1009 % sortCase.mDifferentKeys), .mItem = i });
        return items;
    }

    // The orders come from a second program, written from the rules in docs/spec/spt-growth.md, "The sort"
    TEST(LodSort, LeavesEqualKeysWhereTheSpecificationSays)
    {
        for (const SortCase& sortCase : {
                 SortCase{ .mCount = 32, .mDifferentKeys = 5, .mOrder = "2dbc741819423e1c" },
                 SortCase{ .mCount = 33, .mDifferentKeys = 5, .mOrder = "f84ac789dfcd5ef3" },
                 SortCase{ .mCount = 41, .mDifferentKeys = 7, .mOrder = "23868c85db0176cd" },
                 SortCase{ .mCount = 42, .mDifferentKeys = 7, .mOrder = "e42a46a696705559" },
                 SortCase{ .mCount = 200, .mDifferentKeys = 3, .mOrder = "a4fdca9233955585" },
                 SortCase{ .mCount = 200, .mDifferentKeys = 1000, .mOrder = "ccb8ad6fd0f2742b" },
                 SortCase{ .mCount = 1000, .mDifferentKeys = 40, .mOrder = "38370da2b8360b21" },
             })
        {
            SCOPED_TRACE(sortCase.mOrder);
            std::vector<Spt::KeyedItem> items = makeItems(sortCase);
            Spt::sortByKey(items);
            EXPECT_TRUE(std::ranges::is_sorted(items, std::ranges::greater(), &Spt::KeyedItem::mKey));
            SptTest::Digest order;
            for (const Spt::KeyedItem& item : items)
                order.add(static_cast<std::uint32_t>(item.mItem));
            EXPECT_EQ(order.get(), sortCase.mOrder);
        }
    }
}
