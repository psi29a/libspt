// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "files.hpp"

#include "lowercase.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <vector>

namespace SptViewer
{
    namespace
    {
        bool hasExtension(const std::filesystem::path& path, std::string_view extensionInLowerCase)
        {
            return toLowerCase(path.extension().string()) == extensionInLowerCase;
        }
    }

    std::optional<DistantTreeGame> getDistantTreeGame(const std::filesystem::path& path)
    {
        if (hasExtension(path, ".dtl"))
            return DistantTreeGame::Fallout3;
        if (hasExtension(path, ".btt"))
            return DistantTreeGame::Skyrim;
        return std::nullopt;
    }

    std::vector<std::byte> readFile(const std::filesystem::path& path)
    {
        constexpr std::uintmax_t mostBytes = 1u << 29;
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error))
            throw std::runtime_error(path.string() + " isn't a file");
        const std::uintmax_t size = std::filesystem::file_size(path, error);
        if (error || size > mostBytes)
            throw std::runtime_error(path.string() + " is too large");
        std::vector<std::byte> bytes(static_cast<std::size_t>(size));
        std::ifstream file(path, std::ios::binary);
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file)
            throw std::runtime_error("can't read " + path.string());
        return bytes;
    }

    void writeFile(const std::filesystem::path& path, std::span<const std::byte> bytes)
    {
        writeFile(path, std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    }

    void writeFile(const std::filesystem::path& path, std::string_view text)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.close();
        if (!file)
            throw std::runtime_error("can't write " + path.string());
    }

    std::vector<std::filesystem::path> listTrees(const std::filesystem::path& fileOrFolder)
    {
        std::error_code error;
        if (!std::filesystem::is_directory(fileOrFolder, error))
        {
            if (!std::filesystem::exists(fileOrFolder, error))
                throw std::runtime_error("there is no " + fileOrFolder.string());
            return { fileOrFolder };
        }
        std::vector<std::filesystem::path> trees;
        std::filesystem::directory_iterator entries(fileOrFolder, error);
        for (; !error && entries != std::filesystem::directory_iterator(); entries.increment(error))
            if (std::error_code ignored;
                (hasExtension(entries->path(), ".spt") || getDistantTreeGame(entries->path()).has_value())
                && !entries->is_directory(ignored))
                trees.push_back(entries->path());
        if (error)
            throw std::runtime_error("can't list " + fileOrFolder.string() + ": " + error.message());
        if (trees.empty())
            throw std::runtime_error("there are no .spt, .dtl or .btt files in " + fileOrFolder.string());
        std::ranges::sort(trees);
        return trees;
    }
}
