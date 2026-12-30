// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "canopyground.hpp"
#include "renderer.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace
{
    constexpr Spt::Vector2 sLargeTree{ .mX = 900, .mY = 1200 };
    constexpr std::size_t sSide = Spt::sCanopyMaskSide;

    int maskAt(const SptViewer::Texture& mask, std::size_t column, std::size_t rowFromNorth)
    {
        return mask.front().mPixels.at(4 * (rowFromNorth * sSide + column));
    }

    TEST(CanopyMaskTexture, IsAPatchAroundTheMiddle)
    {
        for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
        {
            const SptViewer::Texture mask = SptViewer::makeCanopyMaskTexture(game, sLargeTree, 640);
            ASSERT_EQ(mask.size(), 1u);
            ASSERT_EQ(mask.front().mPixels.size(), sSide * sSide * 4);
            for (std::size_t row = 0; row < sSide; ++row)
                for (std::size_t column = 0; column < sSide; ++column)
                {
                    // Texel 32 from the south is texel 31 from the north
                    const double distance = std::hypot(static_cast<double>(column) - 32, static_cast<double>(row) - 31);
                    const int value = maskAt(mask, column, row);
                    EXPECT_TRUE(distance > 10 ? value == 0 : distance > 9.5 || value >= 140)
                        << value << " at " << column << ", " << row;
                }
        }
    }

    TEST(CanopyMaskTexture, IsTheSameEachTime)
    {
        const auto make = [] { return SptViewer::makeCanopyMaskTexture(Spt::Game::Oblivion, sLargeTree, 0); };
        EXPECT_EQ(make().front().mPixels, make().front().mPixels);
    }

    TEST(CanopyMaskTexture, IsEmptyForASmallTree)
    {
        const SptViewer::Texture mask
            = SptViewer::makeCanopyMaskTexture(Spt::Game::Oblivion, { .mX = 200, .mY = 900 }, 640);
        EXPECT_EQ(std::ranges::count(mask.front().mPixels, 0), std::ssize(mask.front().mPixels));
    }

    TEST(CanopyGround, HasTheTreeInTheMiddleAndNorthFirst)
    {
        const std::vector<SptViewer::Vertex> ground = SptViewer::makeGroundVertices(Spt::Vector2{});
        ASSERT_EQ(ground.size(), 4u);
        for (const SptViewer::Vertex& corner : ground)
        {
            EXPECT_EQ(corner.mPosition.mZ, 0);
            EXPECT_EQ(std::abs(corner.mPosition.mX), 2048);
            EXPECT_EQ(std::abs(corner.mPosition.mY), 2048);
            EXPECT_EQ(corner.mCanopy.mMask.mX, corner.mPosition.mX > 0 ? 1 : 0);
            EXPECT_EQ(corner.mCanopy.mMask.mY, corner.mPosition.mY > 0 ? 0 : 1);
        }
        const Spt::CanopyCoordinates atTree = SptViewer::getCanopyCoordinatesAroundTree({}, {});
        EXPECT_EQ(atTree.mMask.mX, 0.5f);
        EXPECT_EQ(atTree.mMask.mY, 0.5f);
    }

    TEST(CanopyGround, GoesOnOutsideTheCell)
    {
        const Spt::CanopyCoordinates outside
            = SptViewer::getCanopyCoordinatesAroundTree({ .mX = 3000, .mY = 3000, .mZ = 500 }, {});
        EXPECT_FLOAT_EQ(outside.mMask.mX, 0.5f + 3000.f / 4096);
        EXPECT_FLOAT_EQ(outside.mMask.mY, 0.5f - 3000.f / 4096);
        const Spt::CanopyCoordinates inside = SptViewer::getCanopyCoordinatesAroundTree({}, {});
        EXPECT_FLOAT_EQ(outside.mPattern.mX - inside.mPattern.mX, 3000.f / 512);
    }
}
