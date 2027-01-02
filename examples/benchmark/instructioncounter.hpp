// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTBENCHMARK_INSTRUCTIONCOUNTER_HPP
#define SPTBENCHMARK_INSTRUCTIONCOUNTER_HPP

#include <cstdint>
#include <optional>

namespace SptBenchmark
{
    // The processor's own count of what this thread ran. Only on Linux, and only where the system allows it
    class InstructionCounter
    {
    public:
        InstructionCounter();
        ~InstructionCounter();
        InstructionCounter(const InstructionCounter&) = delete;
        InstructionCounter& operator=(const InstructionCounter&) = delete;

        std::optional<std::int64_t> read() const;

    private:
#ifdef __linux__
        int mFile = -1;
#endif
    };
}

#endif
