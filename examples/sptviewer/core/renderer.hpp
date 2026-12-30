// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_RENDERER_HPP
#define SPTVIEWER_CORE_RENDERER_HPP

#include "nographics.hpp" // IWYU pragma: export

#include <spt/games/canopyshadow.hpp>
#include <spt/games/shading.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace SptViewer
{
    using Matrix = std::array<float, 16>; // column by column, for column vectors

    // Eight-bit RGBA, no colour space conversion. The first row is at texture coordinate 0
    struct Image
    {
        std::uint32_t mWidth = 0;
        std::uint32_t mHeight = 0;
        std::vector<std::uint8_t> mPixels;
    };

    // Every level down to 1 x 1, so that renderers never make their own, or one that is used at any distance.
    // Drawn repeating, trilinear, without anisotropy
    using Texture = std::vector<Image>;

    enum class Shading : std::uint8_t
    {
        PerPixel, // as Spt::shadeBranch
        PerVertex, // as Spt::shadeLeafOrFrond, with mLight and mFogAmount
    };

    struct Vertex
    {
        Spt::Vector3 mPosition;
        Spt::Vector3 mNormal;
        Spt::Vector3 mTangent;
        Spt::Vector3 mBinormal;
        Spt::Vector2 mTextureCoordinates;
        Spt::Vector3 mLight{ .mX = 1, .mY = 1, .mZ = 1 };
        float mShade = 1;
        float mFogAmount = 0;
        Spt::CanopyCoordinates mCanopy;
    };

    struct Material
    {
        Shading mShading = Shading::PerPixel;
        std::shared_ptr<const Texture> mColour;
        std::shared_ptr<const Texture> mNormal;
        // These two are for PerPixel parts only. The mask is in every channel and doesn't repeat
        std::shared_ptr<const Texture> mCanopyPattern;
        std::shared_ptr<const Texture> mCanopyMask;
    };

    // Parts keep their place, material, vertex count and indices until the next setModel
    struct Part
    {
        Material mMaterial;
        std::size_t mVertexCount = 0;
        std::vector<std::uint32_t> mTriangles;
    };

    struct Model
    {
        std::vector<Part> mParts;
    };

    struct Camera
    {
        Matrix mWorldToEye{}; // the eye looks along -z, with y up
        Spt::Vector3 mPosition;
        float mVerticalFieldOfView = 1; // radians
        float mAspectRatio = 1; // width / height
        float mNear = 1;
        float mFar = 100000;
    };

    struct Lighting
    {
        Spt::Vector3 mAmbientColour;
        Spt::Vector3 mUnitVectorToSun;
        Spt::Vector3 mSunColour;
        std::optional<Spt::Fog> mFog;
        bool mHasHighlights = true;
        float mGloss = 4;
        float mSunHighlightFactor = 1;
        bool mHasCanopyShadow = false;
    };

    struct DrawnPart
    {
        bool mIsVisible = true;
        // These three are for PerVertex parts only
        float mAlphaTest = 0; // out of 255: a pixel stays when its alpha * 255 is above this
        float mOpacity = 1; // of the pixels that stay
        float mMipmapBias = 0;
        std::vector<Vertex> mVertices; // mVertexCount of them, or none when not visible
    };

    // Everything is in world space, z up, already moved by the wind and turned to the camera
    struct Frame
    {
        Camera mCamera;
        Lighting mLighting;
        Spt::Vector3 mBackground;
        std::vector<DrawnPart> mParts; // one for each part of the model
    };

    enum class Key : std::uint8_t
    {
        Letter,
        Left,
        Right,
        Up,
        Down,
        PageUp,
        PageDown,
        Escape,
    };

    struct KeyPress
    {
        Key mKey = Key::Letter;
        char mLetter = 0; // lower case, digit or punctuation, for Key::Letter
    };

    struct Input
    {
        std::vector<KeyPress> mKeys;
        Spt::Vector2 mDragged; // pixels with the left button held, y down
        float mScrolled = 0; // notches, positive away from the user
        bool mWantsToClose = false;
    };

    struct Surface
    {
        std::uint32_t mWidth = 1280;
        std::uint32_t mHeight = 720;
        bool mIsWindow = true; // otherwise drawn off screen, at exactly this size
        std::string mTitle;
    };

    // Only draws: no libspt growth, wind, lighting or camera arithmetic outside the shaders
    class Renderer
    {
    public:
        Renderer() = default;
        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;
        virtual ~Renderer() = default;

        virtual void setModel(const Model& model) = 0;
        virtual void draw(const Frame& frame) = 0;
        virtual Image capture() = 0; // the last frame drawn, top row first
        virtual float getAspectRatio() const = 0; // of what draw draws on now
        virtual Input takeInput() = 0; // since the last call; empty off screen
        virtual void setTitle(const std::string& title) = 0;
    };

    // These throw NoGraphics when this computer can't draw, and std::runtime_error for anything else
    std::unique_ptr<Renderer> makeOsgRenderer(const Surface& surface);
    std::unique_ptr<Renderer> makeVsgRenderer(const Surface& surface);
}

#endif
