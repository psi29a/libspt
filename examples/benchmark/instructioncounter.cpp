// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "instructioncounter.hpp"

#include <cstdint>
#include <optional>

#ifdef __linux__
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace SptBenchmark
{
#ifdef __linux__
    InstructionCounter::InstructionCounter()
    {
        perf_event_attr attributes{};
        attributes.type = PERF_TYPE_HARDWARE;
        attributes.size = sizeof(attributes);
        attributes.config = PERF_COUNT_HW_INSTRUCTIONS;
        attributes.exclude_kernel = 1;
        attributes.exclude_hv = 1;
        constexpr int thisThread = 0;
        constexpr int anyProcessor = -1;
        constexpr int noGroup = -1;
        mFile = static_cast<int>(syscall(SYS_perf_event_open, &attributes, thisThread, anyProcessor, noGroup, 0UL));
    }

    InstructionCounter::~InstructionCounter()
    {
        if (mFile >= 0)
            close(mFile);
    }

    std::optional<std::int64_t> InstructionCounter::read() const
    {
        std::int64_t count = 0;
        if (mFile < 0 || ::read(mFile, &count, sizeof(count)) != static_cast<ssize_t>(sizeof(count)))
            return std::nullopt;
        return count;
    }
#else
    InstructionCounter::InstructionCounter() = default;
    InstructionCounter::~InstructionCounter() = default;

    std::optional<std::int64_t> InstructionCounter::read() const
    {
        return std::nullopt;
    }
#endif
}
