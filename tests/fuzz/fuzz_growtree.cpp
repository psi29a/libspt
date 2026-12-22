// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/game.hpp>
#include <spt/games/gamesetup.hpp>
#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/lodchoice.hpp>
#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <span>

extern "C" int LLVMFuzzerTestOneInput(
    const std::uint8_t* data, std::size_t size) // NOLINT(readability-identifier-naming)
{
    try
    {
        Spt::TreeFile file = Spt::readTree(std::as_bytes(std::span(data, size)));
        Spt::GrowthSettings settings;
        settings.mLimits = { .mVertices = 5000, .mLeaves = 300, .mTriedLeaves = 3000 };
        settings.mGame = size % 2 == 0 ? Spt::Game::Oblivion : Spt::Game::Fallout3;
        if (size % 4 < 2)
            Spt::applyGameSetup({}, file, settings);
        Spt::growTree(file, settings);
        Spt::chooseLods(file, 0.4f, true, settings.mGame);
    }
    catch (const Spt::ReadError&)
    {
        return 0;
    }
    catch (const Spt::GrowthError&)
    {
        return 0;
    }
    return 0;
}
