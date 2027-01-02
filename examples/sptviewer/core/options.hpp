// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_OPTIONS_HPP
#define SPTVIEWER_CORE_OPTIONS_HPP

#include "loadedtree.hpp"
#include "scene.hpp"

#include <spt/treefile.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace SptViewer
{
    class OptionError : public std::runtime_error
    {
    public:
        using std::runtime_error::runtime_error;
    };

    enum class NifLeaves : std::uint8_t
    {
        Fixed, // as the camera sees them
        Turning, // each in a node of its own that turns to the game's camera
    };

    struct Options
    {
        bool mWantsHelp = false;
        std::filesystem::path mInput;
        std::string mRenderer; // the first one there is when empty
        TreeSettings mTree;
        std::int32_t mCanopyRadius = 0; // CNAM's sixth value
        std::optional<std::filesystem::path> mTextures;
        std::string mLeafIcon;
        FrameSettings mFrame;
        bool mSunGoesByTheHour = false;
        // For a sun that goes by the hour. By day it has SceneLight's colour
        Spt::Vector3 mSunriseColour{ .mX = 0.6f, .mY = 0.42f, .mZ = 0.28f };
        Spt::Vector3 mSunsetColour{ .mX = 0.66f, .mY = 0.34f, .mZ = 0.2f };
        Spt::Vector3 mNightColour{ .mX = 0.07f, .mY = 0.09f, .mZ = 0.15f };
        float mWindSpeed = 0.2f;
        float mSeconds = 0;
        float mYaw = 30;
        float mPitch = 10;
        float mVerticalFieldOfView = 45;
        std::optional<float> mDistance;
        std::optional<Spt::Vector3> mTarget;
        std::uint32_t mWidth = 1280;
        std::uint32_t mHeight = 720;
        std::optional<std::filesystem::path> mPicture;
        std::optional<std::filesystem::path> mMesh;
        std::optional<std::filesystem::path> mNif;
        NifLeaves mNifLeaves = NifLeaves::Fixed;
    };

    // Throws OptionError
    Options parseOptions(std::span<const std::string_view> arguments);

    std::string_view getHelp();
}

#endif
