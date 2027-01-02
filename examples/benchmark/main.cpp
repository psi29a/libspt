// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "madeupfile.hpp"
#include "measure.hpp"

#include <spt/game.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iostream>
#include <stdexcept>
#include <string>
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

    std::vector<SptBenchmark::BenchmarkTree> readTrees(const std::filesystem::path& folder, Spt::Game game)
    {
        std::vector<std::filesystem::path> paths;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder))
            if (entry.is_regular_file() && entry.path().extension() == ".spt")
                paths.push_back(entry.path());
        if (paths.empty())
            throw std::runtime_error("there are no .spt files in " + folder.string());
        std::ranges::sort(paths);
        std::vector<SptBenchmark::BenchmarkTree> trees;
        trees.reserve(paths.size());
        for (const std::filesystem::path& path : paths)
            trees.push_back({ .mFile = readFile(path), .mGame = game });
        return trees;
    }

    std::vector<SptBenchmark::BenchmarkTree> makeUpTrees()
    {
        return { { .mFile = SptTest::madeUpFileWith(""), .mGame = Spt::Game::Oblivion },
            { .mFile = SptTest::madeUpFileWith(""), .mGame = Spt::Game::Fallout3 } };
    }

    void run(const std::vector<std::string_view>& arguments)
    {
        std::vector<SptBenchmark::BenchmarkTree> trees;
        for (std::size_t i = 0; i < arguments.size(); i += 2)
        {
            const bool isFallout3 = arguments[i] == "--fallout3";
            if ((!isFallout3 && arguments[i] != "--oblivion") || i + 1 == arguments.size())
                throw std::runtime_error("usage: sptbenchmark [--oblivion FOLDER]... [--fallout3 FOLDER]...");
            const std::vector<SptBenchmark::BenchmarkTree> more
                = readTrees(arguments[i + 1], isFallout3 ? Spt::Game::Fallout3 : Spt::Game::Oblivion);
            trees.insert(trees.end(), more.begin(), more.end());
        }
        const bool isMadeUp = trees.empty();
        if (isMadeUp)
            trees = makeUpTrees();

        const int repetitions = isMadeUp ? 200 : 5;
        std::cout << "trees\tstep\tnanoseconds\tinstructions\tallocations\tallocated-bytes\n";
        for (const SptBenchmark::Step& step : SptBenchmark::measure(trees, repetitions))
        {
            const SptBenchmark::Cost& cost = step.mCost;
            std::cout << (isMadeUp ? "made-up" : std::to_string(trees.size())) << '\t' << step.mName << '\t'
                      << cost.mNanoseconds << '\t'
                      << (cost.mInstructions.has_value() ? std::to_string(*cost.mInstructions) : "") << '\t'
                      << cost.mAllocations << '\t' << cost.mAllocatedBytes << '\n';
        }
    }
}

int main(int argc, char** argv)
{
    try
    {
        run({ argv + 1, argv + argc });
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "sptbenchmark: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
