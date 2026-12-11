#include <spt/version.hpp>

#include <gtest/gtest.h>

#include <format>

namespace
{
    TEST(Version, StringMatchesNumbers)
    {
        EXPECT_EQ(Spt::sVersion, std::format("{}.{}.{}", Spt::sVersionMajor, Spt::sVersionMinor, Spt::sVersionPatch));
    }
}
