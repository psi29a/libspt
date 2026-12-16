// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TESTS_SHIPPEDFILES_HPP
#define LIBSPT_TESTS_SHIPPEDFILES_HPP

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace SptTest
{
    class ShippedFiles : public testing::Test
    {
    protected:
        void SetUp() override;

        const std::vector<std::byte>& load(const std::string& name);

    private:
        std::filesystem::path mFolder;
        std::map<std::string, std::vector<std::byte>> mFiles;
    };
}

#endif
