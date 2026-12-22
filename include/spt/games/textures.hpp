// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_GAMES_TEXTURES_HPP
#define LIBSPT_GAMES_TEXTURES_HPP

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace Spt
{
    struct BranchTextures
    {
        std::string mColour;
        std::string mNormal;
    };

    std::optional<BranchTextures> getBranchTextures(const TreeFile& file, Game game);

    std::string getLeafTexture(std::string_view treeRecordIcon);

    std::string getBillboardTexture(std::string_view treeRecordModel);
}

#endif
