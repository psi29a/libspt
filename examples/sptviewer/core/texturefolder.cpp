// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "texturefolder.hpp"

#include "ddsreader.hpp"
#include "files.hpp"
#include "lowercase.hpp"
#include "mipmaps.hpp"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace SptViewer
{
    namespace
    {
        bool canLeaveTheFolder(const std::string& name)
        {
            return name == "." || name == ".." || name.find('\0') != std::string::npos
                || name.find(':') != std::string::npos; // D:bark.dds is on another drive in Windows
        }

        std::optional<std::filesystem::path> findEntry(const std::filesystem::path& folder, const std::string& name)
        {
            std::error_code error;
            if (std::filesystem::path exact = folder / name; std::filesystem::exists(exact, error))
                return exact;
            std::optional<std::filesystem::path> found;
            std::filesystem::directory_iterator entries(folder, error);
            for (; !error && entries != std::filesystem::directory_iterator(); entries.increment(error))
                if (toLowerCase(entries->path().filename().string()) == toLowerCase(name)
                    && (!found.has_value() || entries->path() < *found))
                    found = entries->path();
            return found;
        }
    }

    TextureFolder::TextureFolder(std::filesystem::path folder)
        : mFolder(std::move(folder))
    {
    }

    std::optional<std::filesystem::path> TextureFolder::find(std::string_view gamePath) const
    {
        std::filesystem::path path = mFolder;
        while (!gamePath.empty())
        {
            const std::size_t end = std::min(gamePath.find_first_of(R"(\/)"), gamePath.size());
            const std::string name(gamePath.substr(0, end));
            gamePath.remove_prefix(std::min(end + 1, gamePath.size()));
            if (name.empty())
                continue;
            if (canLeaveTheFolder(name))
                return std::nullopt;
            const std::optional<std::filesystem::path> entry = findEntry(path, name);
            if (!entry.has_value())
                return std::nullopt;
            path = *entry;
        }
        std::error_code error;
        return std::filesystem::is_regular_file(path, error) ? std::optional(path) : std::nullopt;
    }

    std::optional<DdsTexture> TextureFolder::load(std::string_view gamePath, std::string& problems) const
    {
        const std::optional<std::filesystem::path> path = find(gamePath);
        if (!path.has_value())
            return std::nullopt;
        try
        {
            DdsTexture texture = readDds(readFile(*path));
            addMissingLevels(texture.mLevels);
            return texture;
        }
        catch (const std::exception& error)
        {
            problems.append(path->string()).append(": ").append(error.what()).append("\n");
            return std::nullopt;
        }
    }
}
