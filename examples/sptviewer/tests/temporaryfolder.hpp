// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_TESTS_TEMPORARYFOLDER_HPP
#define SPTVIEWER_TESTS_TEMPORARYFOLDER_HPP

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace SptViewerTest
{
    class TemporaryFolder
    {
    public:
        TemporaryFolder()
        {
            const testing::TestInfo& test = *testing::UnitTest::GetInstance()->current_test_info();
            mPath = std::filesystem::path(testing::TempDir())
                / (std::string("sptviewer-") + test.test_suite_name() + "-" + test.name());
            std::filesystem::remove_all(mPath);
            std::filesystem::create_directories(mPath);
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
