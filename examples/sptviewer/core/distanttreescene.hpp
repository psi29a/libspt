// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_DISTANTTREESCENE_HPP
#define SPTVIEWER_CORE_DISTANTTREESCENE_HPP

#include "files.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "texturefolder.hpp"

#include <spt/game.hpp>
#include <spt/games/distanttrees.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/tree.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace SptViewer
{
    // One block of distant trees
    class DistantTreeScene : public Scene
    {
    public:
        // Throws std::runtime_error when there is nothing to draw, or a corner isn't a number
        DistantTreeScene(std::span<const Spt::DistantTreeType> types, std::span<const Spt::DistantTreeGroup> groups,
            DistantTreeGame game, std::string_view worldspace, const std::optional<TextureFolder>& textures);

        const Model& getModel() const override { return mModel; }
        const Spt::Bounds& getBounds() const override { return mBounds; }
        const std::string& getTextureProblems() const override { return mTextureProblems; }

        std::optional<Spt::Game> getGameOfSun() const override
        {
            return mGame == DistantTreeGame::Fallout3 ? std::optional(Spt::Game::Fallout3) : std::nullopt;
        }

        Frame makeFrame(
            const OrbitCamera& camera, const Spt::DrivenWind& wind, const FrameSettings& settings) const override;

    private:
        DistantTreeGame mGame;
        Model mModel;
        std::vector<Vertex> mVertices;
        Spt::Bounds mBounds;
        std::string mTextureProblems;
    };

    // Takes the types from the list next to the block, and the worldspace from the block's name
    std::unique_ptr<DistantTreeScene> loadDistantTreeBlock(
        const std::filesystem::path& block, const std::optional<TextureFolder>& textures);
}

#endif
