// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_TESTS_MADEUPBLOCK_HPP
#define SPTVIEWER_TESTS_MADEUPBLOCK_HPP

#include "distanttreescene.hpp"
#include "files.hpp"
#include "sptwriter.hpp"

#include <spt/games/distanttrees.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace SptViewerTest
{
    // A tall and a wide type, side by side on the atlas
    inline std::vector<Spt::DistantTreeType> makeMadeUpTypes()
    {
        return { { .mNumber = 0,
                     .mWidth = 400,
                     .mHeight = 900,
                     .mTopLeft = { .mX = 0, .mY = 0 },
                     .mBottomRight = { .mX = 0.5f, .mY = 1 } },
            { .mNumber = 1,
                .mWidth = 800,
                .mHeight = 500,
                .mTopLeft = { .mX = 0.5f, .mY = 0 },
                .mBottomRight = { .mX = 1, .mY = 1 } } };
    }

    // The last group's type isn't in the list
    inline std::vector<Spt::DistantTreeGroup> makeMadeUpGroups()
    {
        const Spt::DistantTree first{ .mPosition = { .mX = 1000, .mY = 2000, .mZ = 50 }, .mRotation = 0, .mScale = 1 };
        const Spt::DistantTree second{
            .mPosition = { .mX = 2500, .mY = 1500, .mZ = 0 }, .mRotation = 0.7f, .mScale = 1.5f
        };
        const Spt::DistantTree third{
            .mPosition = { .mX = 1800, .mY = 3000, .mZ = 100 }, .mRotation = 2, .mScale = 0.8f
        };
        return { { .mType = 0, .mTrees = { first, second } }, { .mType = 1, .mTrees = { third } },
            { .mType = 2, .mTrees = { first } } };
    }

    inline std::unique_ptr<SptViewer::DistantTreeScene> makeMadeUpScene(
        SptViewer::DistantTreeGame game = SptViewer::DistantTreeGame::Fallout3)
    {
        return std::make_unique<SptViewer::DistantTreeScene>(
            makeMadeUpTypes(), makeMadeUpGroups(), game, "madeup", std::nullopt);
    }

    inline void writeMadeUpBlock(
        const std::filesystem::path& folder, const std::string& name, const std::string& list = "treetypes.LST")
    {
        SptTest::SptWriter types;
        types.number(2);
        for (const Spt::DistantTreeType& type : makeMadeUpTypes())
            types.number(type.mNumber)
                .real(type.mWidth)
                .real(type.mHeight)
                .real(type.mTopLeft.mX)
                .real(type.mTopLeft.mY)
                .real(type.mBottomRight.mX)
                .real(type.mBottomRight.mY)
                .number(0);
        SptViewer::writeFile(folder / list, types.data());
        SptTest::SptWriter block;
        block.number(3);
        for (const Spt::DistantTreeGroup& group : makeMadeUpGroups())
        {
            block.number(group.mType).number(static_cast<int>(group.mTrees.size()));
            for (const Spt::DistantTree& tree : group.mTrees)
                block.vector(tree.mPosition.mX, tree.mPosition.mY, tree.mPosition.mZ)
                    .real(tree.mRotation)
                    .real(tree.mScale)
                    .number(0)
                    .number(0)
                    .number(0);
        }
        SptViewer::writeFile(folder / name, block.data());
    }
}

#endif
