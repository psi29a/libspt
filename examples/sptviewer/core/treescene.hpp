// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_TREESCENE_HPP
#define SPTVIEWER_CORE_TREESCENE_HPP

#include "canopyground.hpp"
#include "loadedtree.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "texturefolder.hpp"

#include <spt/game.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/lodchoice.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace SptViewer
{
    struct TextureChoice
    {
        std::optional<TextureFolder> mFolder;
        std::string mLeafIcon; // of the tree record; without it, a name from the .spt file is tried
        std::string mTreeName; // of the .spt file, without its extension
    };

    class TreeScene : public Scene
    {
    public:
        TreeScene(LoadedTree tree, const TextureChoice& textures, const CanopyRecordValues& canopy = {});

        const LoadedTree& getTree() const { return mTree; }
        const Model& getModel() const override { return mModel; }
        const Spt::Bounds& getBounds() const override { return mTree.mTree.mBounds; }
        const std::string& getTextureProblems() const override { return mTextureProblems; }
        std::optional<Spt::Game> getGameOfSun() const override { return mTree.mGame; }
        const LoadedTree* getGrownTree() const override { return &mTree; }
        std::size_t getLodCount() const override;
        const std::string& getLeafTexture() const { return mLeafTexture; } // a guess without the tree record's ICON

        // The LOD that a part of the model draws, or nothing for a part of another kind
        std::optional<std::size_t> findBranchLod(std::size_t modelPart) const;
        std::optional<std::size_t> findLeafLod(std::size_t modelPart) const;

        Spt::LodChoice chooseLods(const LodSetting& setting, const Spt::Vector3& camera) const;
        bool isGrownTreeDrawn(const Spt::LodChoice& choice) const;

        Frame makeFrame(
            const OrbitCamera& camera, const Spt::DrivenWind& wind, const FrameSettings& settings) const override;

    private:
        // The vertices of the tree that a part draws, in the part's order
        using VertexNumbers = std::vector<std::size_t>;

        struct StripPart
        {
            std::size_t mPart = 0;
            VertexNumbers mVertices;
        };

        struct LeafPart
        {
            std::size_t mPart = 0;
            std::vector<Vertex> mVertices; // all at the leaf's centre
            std::vector<float> mCornersAndColours;
        };

        struct Surroundings;

        void addStrips(
            const Spt::Geometry& geometry, const Material& material, std::vector<std::optional<StripPart>>& parts);
        void addLeaves(const Material& material, bool turnsTextureOver);
        Material makeBranchMaterial(const TextureChoice& textures);
        Material makeLeafMaterial(const TextureChoice& textures);
        void addGround(const Material& branches);
        Spt::Vector2 getGrownSize() const;
        void addBillboard(const TextureChoice& textures);
        void addTrunkCapsule();
        std::vector<Vertex> makeDistantBillboard(const FrameSettings& settings, const CameraAxes& axes) const;
        std::vector<Vertex> makeLastLodBillboard(const FrameSettings& settings, const Spt::Vector3& camera) const;
        std::vector<Vertex> makeStripVertices(const VertexNumbers& numbers, const Spt::Geometry& geometry,
            Shading shading, const Surroundings& surroundings) const;
        std::vector<Vertex> makeLeafVertices(
            const LeafPart& part, const Spt::LeafLod& lod, const Surroundings& surroundings) const;

        LoadedTree mTree;
        Model mModel;
        std::vector<std::optional<StripPart>> mBranchLods;
        std::vector<std::optional<StripPart>> mFrondLods;
        std::vector<std::optional<LeafPart>> mLeafLods;
        std::size_t mBillboardPart = 0;
        std::size_t mGroundPart = 0;
        std::optional<std::size_t> mTrunkCapsulePart;
        std::string mTextureProblems;
        std::string mLeafTexture;
        bool mNormalMapHasAlpha = false;
    };
}

#endif
