// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SPTVIEWER_CORE_VIEWER_HPP
#define SPTVIEWER_CORE_VIEWER_HPP

#include "options.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "steadywind.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <ostream>
#include <span>
#include <string>
#include <vector>

namespace SptViewer
{
    struct RendererChoice
    {
        std::string mName;
        std::function<std::unique_ptr<Renderer>(const Surface&)> mMake;
    };

    // Throws OptionError when there is no renderer of that name
    std::size_t findRenderer(std::span<const RendererChoice> renderers, const std::string& name);

    // Saves pictures and meshes. Goes on after a broken file; returns how many trees failed
    std::size_t runBatch(const Options& options, std::span<const RendererChoice> renderers, std::ostream& messages);

    class Viewer
    {
    public:
        Viewer(Options options, std::vector<RendererChoice> renderers, std::ostream& messages);

        // False when it's time to close
        bool update(double seconds);

        const Options& getOptions() const { return mOptions; }
        const OrbitCamera& getCamera() const { return mCamera; }
        const std::filesystem::path& getTreePath() const { return mTrees[mTreeNumber]; }
        const std::string& getRendererName() const { return mRenderers[mRendererNumber].mName; }
        const Scene* getScene() const { return mScene.get(); }

    private:
        enum class CameraMove : std::uint8_t
        {
            Stay,
            Follow, // to a tree of another size
            Fit,
        };

        void loadTree(CameraMove move);
        void placeCamera(CameraMove move);
        void stepTree(std::ptrdiff_t steps);
        void stepSeed(int steps);
        void stepLod(int steps);
        void changeWind(float change);
        void stepGround();
        void switchRenderer();
        void makeRenderer();
        void draw();
        bool handleKey(const KeyPress& press);
        void handleLetter(char letter);
        void save(const std::string& ending, const std::function<void(const std::filesystem::path&)>& write);
        void showTitle();

        Options mOptions;
        std::vector<RendererChoice> mRenderers;
        std::ostream& mMessages;
        std::vector<std::filesystem::path> mTrees;
        std::size_t mTreeNumber = 0;
        std::size_t mRendererNumber = 0;
        std::unique_ptr<Renderer> mRenderer;
        std::unique_ptr<Scene> mScene;
        OrbitCamera mCamera;
        float mFittingDistance = 0;
        SteadyWind mWind;
        double mSeconds = 0;
        bool mIsPaused = false;
    };
}

#endif
