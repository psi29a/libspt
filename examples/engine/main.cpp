// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "enginetree.hpp"
#include "report.hpp"

#include <spt/game.hpp>

#include <cstddef>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace
{
    std::vector<std::byte> readFile(const std::filesystem::path& path)
    {
        std::vector<std::byte> bytes(static_cast<std::size_t>(std::filesystem::file_size(path)));
        std::ifstream file(path, std::ios::binary);
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file)
            throw std::runtime_error("can't read " + path.string());
        return bytes;
    }

    // An engine takes these values from the game's plugin files
    EngineExample::TreeRecord makeRecord(const std::filesystem::path& path)
    {
        return { .mModel = "\\" + path.filename().string(),
            .mIcon = path.stem().string() + ".dds",
            .mSeeds = { 1 },
            .mValues = { .mCornerBend = 1, .mBranchDimming = 0.5f, .mLeafDimming = 0.7f } };
    }
}

int main(int argc, char** argv)
{
    const std::vector<std::string_view> arguments(argv + 1, argv + argc);
    const bool isFallout3 = arguments.size() == 2 && arguments[1] == "fallout3";
    if (arguments.empty() || arguments.size() > 2 || (arguments.size() == 2 && !isFallout3))
    {
        std::cerr << "usage: sptengine TREE.spt [fallout3]\n";
        return EXIT_FAILURE;
    }
    try
    {
        const std::filesystem::path path = arguments[0];
        const EngineExample::TreeRecord record = makeRecord(path);
        const EngineExample::TreeReference reference{
            .mPosition = { .mX = 1000, .mY = 2000, .mZ = 50 }, .mAnglesInRadians = {}, .mScale = 1.2f
        };
        const EngineExample::TreeModel tree = EngineExample::loadTree(
            readFile(path), record, reference, isFallout3 ? Spt::Game::Fallout3 : Spt::Game::Oblivion);
        std::cout << EngineExample::describe(tree, record, reference);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "sptengine: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
