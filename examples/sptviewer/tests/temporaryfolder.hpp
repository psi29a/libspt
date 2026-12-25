// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_TESTS_TEMPORARYFOLDER_HPP
#define SPTVIEWER_TESTS_TEMPORARYFOLDER_HPP

#include <gtest/gtest.h>

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

namespace SptViewerTest
{
    class TemporaryFolder
    {
    public:
        TemporaryFolder()
        {
            std::random_device random;
            do
                mPath = std::filesystem::path(testing::TempDir()) / ("sptviewer-" + std::to_string(random()));
            while (!std::filesystem::create_directory(mPath));
        }

        TemporaryFolder(const TemporaryFolder&) = delete;
        TemporaryFolder& operator=(const TemporaryFolder&) = delete;

        ~TemporaryFolder()
        {
            std::error_code ignored;
            std::filesystem::remove_all(mPath, ignored);
        }

        const std::filesystem::path& getPath() const { return mPath; }

    private:
        std::filesystem::path mPath;
    };
}

#endif
