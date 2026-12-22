// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/textures.hpp>

#include <spt/game.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace Spt
{
    namespace
    {
        constexpr std::string_view sTextureExtension = "dds";

        std::string_view withoutFolders(std::string_view path)
        {
            return path.substr(path.rfind('\\') + 1);
        }

        std::string getNormalMapName(std::string_view textureName, Game game)
        {
            const std::size_t extension = std::min(textureName.rfind('.'), textureName.size());
            std::string_view stem = textureName.substr(0, extension);
            if (game == Game::Oblivion)
                stem = stem.substr(0, stem.rfind('_'));
            return std::string(stem).append("_n").append(textureName.substr(extension));
        }
    }

    std::optional<BranchTextures> getBranchTextures(const TreeFile& file, Game game)
    {
        if (!file.mProperties.has_value() || !file.mProperties->mBranchTexture.has_value())
            return std::nullopt;
        std::string name(withoutFolders(*file.mProperties->mBranchTexture));
        if (name.size() < sTextureExtension.size())
            return std::nullopt;
        name.replace(name.size() - sTextureExtension.size(), sTextureExtension.size(), sTextureExtension);
        const std::string folder = R"(Textures\Trees\Branches\)";
        return BranchTextures{ .mColour = folder + name, .mNormal = folder + getNormalMapName(name, game) };
    }

    std::string getLeafTexture(std::string_view treeRecordIcon)
    {
        return std::string(R"(Textures\Trees\Leaves\)").append(treeRecordIcon);
    }

    std::string getBillboardTexture(std::string_view treeRecordModel)
    {
        return std::string(R"(Textures\Trees\Billboards)")
            .append(treeRecordModel.substr(0, treeRecordModel.find('.')))
            .append(".")
            .append(sTextureExtension);
    }
}
