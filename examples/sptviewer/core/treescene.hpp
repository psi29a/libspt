// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_TREESCENE_HPP
#define SPTVIEWER_CORE_TREESCENE_HPP

#include "loadedtree.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "texturefolder.hpp"

#include <spt/games/shading.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/lodchoice.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace SptViewer
{
    struct TextureChoice
    {
        std::optional<TextureFolder> mFolder;
        std::string mLeafIcon; // of the tree record; without it, a name from the .spt file is tried
        std::string mTreeName; // of the .spt file, without its extension
    };

    struct LodByDistance
    {
    };

    struct LodLevel
    {
        float mLevel = 1; // 1 is the most detailed, as in Spt::getLodLevel
    };

    struct FixedLod
    {
        std::size_t mLod = 0; // 0 is the most detailed
    };

    using LodSetting = std::variant<LodByDistance, LodLevel, FixedLod>;

    struct SceneLight
    {
        Spt::Vector3 mAmbientColour{ .mX = 0.35f, .mY = 0.37f, .mZ = 0.42f };
        Spt::Vector3 mSunColour{ .mX = 0.75f, .mY = 0.72f, .mZ = 0.62f };
        Spt::Vector3 mUnitVectorToSun{ .mX = 0.36f, .mY = -0.48f, .mZ = 0.8f };
        std::optional<Spt::Fog> mFog;
        Spt::Vector3 mBackground{ .mX = 0.55f, .mY = 0.68f, .mZ = 0.82f };
    };

    // From the tree record, which a .spt file doesn't have
    struct LeafRecordValues
    {
        float mCornerBend = 0;
        float mRockSpeed = 1;
        float mRustleSpeed = 1;
    };

    struct FrameSettings
    {
        std::optional<Spt::Vector2> mBillboardSize; // BNAM of the tree record; without it, the grown tree's size
        LodSetting mLod;
        SceneLight mLight;
        LeafRecordValues mLeaves;
    };

    class TreeScene
    {
    public:
        TreeScene(LoadedTree tree, const TextureChoice& textures);

        const LoadedTree& getTree() const { return mTree; }
        const Model& getModel() const { return mModel; }
        const std::string& getTextureProblems() const { return mTextureProblems; }
        std::size_t getLodCount() const;

        Spt::LodChoice chooseLods(const LodSetting& setting, const Spt::Vector3& camera) const;
        bool isGrownTreeDrawn(const Spt::LodChoice& choice) const;

        Frame makeFrame(const OrbitCamera& camera, const Spt::DrivenWind& wind, const FrameSettings& settings) const;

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
        void addBillboard(const TextureChoice& textures);
        std::vector<Vertex> makeBillboardVertices(const FrameSettings& settings, const CameraAxes& axes) const;
        std::vector<Vertex> makeStripVertices(const VertexNumbers& numbers, const Spt::Geometry& geometry,
            Shading shading, const Surroundings& surroundings) const;
        std::vector<Vertex> makeLeafVertices(
            const LeafPart& part, const Spt::LeafLod& lod, const Surroundings& surroundings) const;

        LoadedTree mTree;
        Model mModel;
        std::vector<std::optional<StripPart>> mBranchLods;
        std::vector<std::optional<StripPart>> mFrondLods;
        std::vector<std::optional<LeafPart>> mLeafLods;
        std::optional<std::size_t> mBillboardPart;
        std::string mTextureProblems;
        bool mNormalMapHasAlpha = false;
    };
}

#endif
