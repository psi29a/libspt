// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_TEXTUREFOLDER_HPP
#define SPTVIEWER_CORE_TEXTUREFOLDER_HPP

#include "ddsreader.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace SptViewer
{
    // A folder with the files of a game's Data folder, extracted
    class TextureFolder
    {
    public:
        explicit TextureFolder(std::filesystem::path folder);

        // In any case of letters, with either slash
        std::optional<std::filesystem::path> find(std::string_view gamePath) const;

        // With every level. Adds a line to the problems when the file is there but can't be used
        std::optional<DdsTexture> load(std::string_view gamePath, std::string& problems) const;

    private:
        std::filesystem::path mFolder;
    };
}

#endif
