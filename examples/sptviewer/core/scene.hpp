// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_SCENE_HPP
#define SPTVIEWER_CORE_SCENE_HPP

#include "loadedtree.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"

#include <spt/game.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

namespace SptViewer
{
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

    enum class Ground : std::uint8_t
    {
        None,
        Plain,
        WithCanopyShadow, // which falls on the branches too
    };

    struct FrameSettings
    {
        std::optional<Spt::Vector2> mBillboardSize; // BNAM of the tree record; without it, the grown tree's size
        LodSetting mLod;
        SceneLight mLight;
        LeafRecordValues mLeaves;
        Ground mGround = Ground::None;
        bool mShowsTrunkCapsule = false;
        Spt::ReferenceRotation mRotation;
        float mHourOfDay = 12; // 0 to 24. Only the canopy shadow goes by it
    };

    class Scene
    {
    public:
        Scene() = default;
        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;
        virtual ~Scene() = default;

        virtual const Model& getModel() const = 0;
        virtual const Spt::Bounds& getBounds() const = 0;
        virtual const std::string& getTextureProblems() const = 0;
        virtual Frame makeFrame(
            const OrbitCamera& camera, const Spt::DrivenWind& wind, const FrameSettings& settings) const = 0;

        virtual std::optional<Spt::Game> getGameOfSun() const = 0; // empty when its path isn't known
        virtual const LoadedTree* getGrownTree() const { return nullptr; }
        virtual std::size_t getLodCount() const { return 0; }
    };
}

#endif
