// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "lodsort.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace Spt
{
    namespace
    {
        using Items = std::span<KeyedItem>;

        bool goesBefore(const KeyedItem& left, const KeyedItem& right)
        {
            return left.mKey > right.mKey;
        }

        struct Pivots
        {
            std::size_t mBegin;
            std::size_t mEnd;
        };

        void orderThree(Items items, std::size_t first, std::size_t second, std::size_t third)
        {
            if (goesBefore(items[second], items[first]))
                std::swap(items[second], items[first]);
            if (!goesBefore(items[third], items[second]))
                return;
            std::swap(items[third], items[second]);
            if (goesBefore(items[second], items[first]))
                std::swap(items[second], items[first]);
        }

        void moveMedianToMiddle(Items items)
        {
            const std::size_t middle = items.size() / 2;
            const std::size_t last = items.size() - 1;
            if (last <= 40)
            {
                orderThree(items, 0, middle, last);
                return;
            }
            const std::size_t step = items.size() / 8;
            orderThree(items, 0, step, 2 * step);
            orderThree(items, middle - step, middle, middle + step);
            orderThree(items, last - 2 * step, last - step, last);
            orderThree(items, step, middle, last - step);
        }

        Pivots findEqualNeighbours(Items items)
        {
            const std::size_t middle = items.size() / 2;
            Pivots pivots{ .mBegin = middle, .mEnd = middle + 1 };
            const float pivot = items[middle].mKey;
            while (pivots.mBegin > 0 && items[pivots.mBegin - 1].mKey == pivot)
                --pivots.mBegin;
            while (pivots.mEnd < items.size() && items[pivots.mEnd].mKey == pivot)
                ++pivots.mEnd;
            return pivots;
        }

        Pivots partition(Items items)
        {
            moveMedianToMiddle(items);
            Pivots pivots = findEqualNeighbours(items);
            std::size_t rising = pivots.mEnd;
            std::size_t falling = pivots.mBegin;
            while (true)
            {
                for (; rising < items.size() && !goesBefore(items[rising], items[pivots.mBegin]); ++rising)
                    if (!goesBefore(items[pivots.mBegin], items[rising]))
                        std::swap(items[pivots.mEnd++], items[rising]);
                for (; falling > 0 && !goesBefore(items[pivots.mBegin], items[falling - 1]); --falling)
                    if (!goesBefore(items[falling - 1], items[pivots.mBegin]))
                        std::swap(items[--pivots.mBegin], items[falling - 1]);

                const bool isRisingDone = rising == items.size();
                const bool isFallingDone = falling == 0;
                if (isRisingDone && isFallingDone)
                    return pivots;
                if (isFallingDone)
                {
                    if (pivots.mEnd != rising)
                        std::swap(items[pivots.mBegin], items[pivots.mEnd]);
                    std::swap(items[pivots.mBegin], items[rising]);
                    ++pivots.mBegin;
                    ++pivots.mEnd;
                    ++rising;
                }
                else if (isRisingDone)
                {
                    --falling;
                    --pivots.mBegin;
                    --pivots.mEnd;
                    if (pivots.mBegin != falling)
                        std::swap(items[pivots.mEnd], items[pivots.mBegin]);
                    std::swap(items[pivots.mEnd], items[falling]);
                }
                else
                {
                    --falling;
                    std::swap(items[rising], items[falling]);
                    ++rising;
                }
            }
        }

        void insertionSort(Items items)
        {
            for (std::size_t i = 1; i < items.size(); ++i)
            {
                const KeyedItem item = items[i];
                std::size_t place = i;
                if (goesBefore(item, items.front()))
                    place = 0;
                while (place > 0 && goesBefore(item, items[place - 1]))
                    --place;
                const auto begin = items.begin();
                std::rotate(begin + static_cast<std::ptrdiff_t>(place), begin + static_cast<std::ptrdiff_t>(i),
                    begin + static_cast<std::ptrdiff_t>(i) + 1);
            }
        }

        void sortWithBudget(Items items, std::size_t budget)
        {
            constexpr std::size_t mostForInsertion = 32;
            while (items.size() > mostForInsertion && budget > 0)
            {
                const Pivots pivots = partition(items);
                budget = budget / 2 + budget / 2 / 2;
                const Items before = items.first(pivots.mBegin);
                const Items after = items.subspan(pivots.mEnd);
                const bool isBeforeSmaller = before.size() < after.size();
                sortWithBudget(isBeforeSmaller ? before : after, budget);
                items = isBeforeSmaller ? after : before;
            }
            if (items.size() > mostForInsertion)
            {
                std::ranges::make_heap(items, goesBefore);
                std::ranges::sort_heap(items, goesBefore);
                return;
            }
            insertionSort(items);
        }
    }

    void sortByKey(std::vector<KeyedItem>& items)
    {
        sortWithBudget(items, items.size());
    }
}
