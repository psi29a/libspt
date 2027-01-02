// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTBRIDGE_TESTS_COMPARISON_HPP
#define SPTBRIDGE_TESTS_COMPARISON_HPP

#include "sptbridge.hpp"

#include <spt/tree.hpp>

#include <cstddef>
#include <cstdint>
#include <span>

namespace SptBridgeTest
{
    SptBridge::Request makeRequest(std::span<const std::byte> file, std::uint32_t game = 0, std::uint32_t seed = 1);

    Spt::Tree growWithLibrary(const SptBridge::Request& request);

    void expectSameBits(const SptBridge::Tree& actual, const Spt::Tree& expected);
}

#endif
