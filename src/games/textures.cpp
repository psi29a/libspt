// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/games/textures.hpp>

#include <spt/treefile.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr std::string_view sTextureExtension = "dds";

        constexpr std::string_view sBranchFolder = R"(Textures\Trees\Branches\)";

        std::string_view withoutFolders(std::string_view path)
        {
            return path.substr(path.find_last_of(R"(\/)") + 1);
        }

        std::optional<std::string> getNormalMapName(std::string_view textureName)
        {
            const std::size_t extension = textureName.rfind('.');
            if (extension == std::string_view::npos)
                return std::nullopt;
            const std::string_view stem = textureName.substr(0, extension);
            return std::string(stem.substr(0, stem.rfind('_'))).append("_n").append(textureName.substr(extension));
        }
    }

    std::optional<BranchTextures> getBranchTextures(const TreeFile& file)
    {
        std::string name(withoutFolders(file.mProperties.mBranchTexture));
        if (name.size() < sTextureExtension.size())
            return std::nullopt;
        name.replace(name.size() - sTextureExtension.size(), sTextureExtension.size(), sTextureExtension);
        BranchTextures textures{ .mColour = std::string(sBranchFolder).append(name), .mNormal = std::nullopt };
        if (const std::optional<std::string> normalMap = getNormalMapName(name))
            textures.mNormal = std::string(sBranchFolder).append(*normalMap);
        return textures;
    }

    bool isLeafTextureTurnedOver(const TreeFile& file)
    {
        const std::vector<LeafMap>& maps = file.mLeaves.mMaps;
        return std::ranges::any_of(maps,
            [&](const LeafMap& map) { return withoutFolders(map.mTexture) != withoutFolders(maps.front().mTexture); });
    }

    std::string getLeafTexture(std::string_view treeRecordIcon)
    {
        return std::string(R"(Textures\Trees\Leaves\)").append(treeRecordIcon);
    }

    std::string getBillboardTexture(std::string_view treeRecordModel)
    {
        std::string path = R"(Textures\Trees\Billboards)";
        const std::size_t firstDot = treeRecordModel.find('.');
        path.append(treeRecordModel.substr(0, firstDot));
        if (firstDot != std::string_view::npos)
            path.append(".").append(sTextureExtension);
        return path;
    }
}
