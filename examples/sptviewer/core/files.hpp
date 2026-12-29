// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_FILES_HPP
#define SPTVIEWER_CORE_FILES_HPP

#include <cstddef>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace SptViewer
{
    std::vector<std::byte> readFile(const std::filesystem::path& path);

    bool isDistantTreeBlock(const std::filesystem::path& path);

    void writeFile(const std::filesystem::path& path, std::span<const std::byte> bytes);
    void writeFile(const std::filesystem::path& path, std::string_view text);

    // The file itself, or the .spt and .dtl files directly in the folder, sorted by name
    std::vector<std::filesystem::path> listTrees(const std::filesystem::path& fileOrFolder);
}

#endif
