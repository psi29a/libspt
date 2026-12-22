// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    // The boundary in docs/library/README.md, "Two parts"
    TEST(Boundary, SpeedTreesPartNeverIncludesTheGamesPart)
    {
        const std::filesystem::path root = LIBSPT_SOURCE_DIR;
        std::size_t includeCount = 0;
        for (const std::filesystem::path& folder : { root / "include" / "spt", root / "src" })
        {
            for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder))
            {
                if (!entry.is_regular_file())
                    continue;
                std::ifstream file(entry.path());
                for (std::string line; std::getline(file, line);)
                {
                    if (!line.starts_with("#include"))
                        continue;
                    ++includeCount;
                    EXPECT_EQ(line.find("games/"), std::string::npos) << entry.path() << ": " << line;
                }
            }
        }
        EXPECT_GT(includeCount, 0u);
    }
}
