// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "shippedfiles.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <ios>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace SptTest
{
    void ShippedFiles::SetUp()
    {
        const char* const folder = std::getenv("LIBSPT_TEST_DATA");
        if (folder == nullptr || std::string_view(folder).empty())
            GTEST_SKIP() << "LIBSPT_TEST_DATA doesn't name a folder with the games' .spt files";
        mFolder = folder;
    }

    const std::vector<std::byte>& ShippedFiles::load(const std::string& name)
    {
        const auto [found, isNew] = mFiles.try_emplace(name);
        if (isNew)
        {
            std::ifstream file(mFolder / name, std::ios::binary);
            if (!file)
                throw std::runtime_error("can't open " + (mFolder / name).string());
            std::transform(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>(),
                std::back_inserter(found->second), [](char value) { return static_cast<std::byte>(value); });
        }
        return found->second;
    }
}
