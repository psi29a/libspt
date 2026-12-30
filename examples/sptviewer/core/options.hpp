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
    };

    // Throws OptionError
    Options parseOptions(std::span<const std::string_view> arguments);

    std::string_view getHelp();
}

#endif
