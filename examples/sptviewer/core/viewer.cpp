// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewer.hpp"

#include "canopyground.hpp"
#include "distanttreescene.hpp"
#include "files.hpp"
#include "loadedtree.hpp"
#include "meshtext.hpp"
#include "nifwriter.hpp"
#include "options.hpp"
#include "orbitcamera.hpp"
#include "pngwriter.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "steadywind.hpp"
#include "texturefolder.hpp"
#include "treenif.hpp"
#include "treescene.hpp"

#include <spt/game.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/sunlight.hpp>
#include <spt/growtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace SptViewer
{
    namespace
    {
        constexpr float sFastestWind = 10;

        std::unique_ptr<Scene> loadScene(const std::filesystem::path& path, const Options& options)
        {
            std::optional<TextureFolder> folder;
            if (options.mTextures.has_value())
                folder.emplace(*options.mTextures);
            if (getDistantTreeGame(path).has_value())
                return loadDistantTreeBlock(path, folder);
            const TextureChoice textures{
                .mFolder = std::move(folder), .mLeafIcon = options.mLeafIcon, .mTreeName = path.stem().string()
            };
            return std::make_unique<TreeScene>(growForGame(readFile(path), options.mTree), textures,
                CanopyRecordValues{
                    .mRadius = options.mCanopyRadius, .mBillboardSize = options.mFrame.mBillboardSize });
        }

        std::string makeMesh(const Scene& scene)
        {
            const LoadedTree* const tree = scene.getGrownTree();
            if (tree == nullptr)
                throw std::runtime_error("only a grown tree can be saved as a mesh");
            return makeMeshText(*tree);
        }

        std::vector<std::byte> makeNifFile(
            const Scene& scene, const OrbitCamera& camera, const FrameSettings& settings, NifLeaves leaves)
        {
            const auto* const tree = dynamic_cast<const TreeScene*>(&scene);
            if (tree == nullptr)
                throw std::runtime_error("only a grown tree can be saved as a NIF");
            return makeNif(makeNifObjects(*tree, camera, settings, leaves));
        }

        Surface makeSurface(const Options& options, bool isWindow)
        {
            return {
                .mWidth = options.mWidth, .mHeight = options.mHeight, .mIsWindow = isWindow, .mTitle = "sptviewer"
            };
        }

        void fitCamera(OrbitCamera& camera, const Scene& scene, const Options& options)
        {
            const auto& [lowest, highest, radius] = scene.getBounds();
            const bool canTurn = scene.getGrownTree() != nullptr;
            const Spt::ReferenceRotation rotation = canTurn ? options.mFrame.mRotation : Spt::ReferenceRotation{};
            const Spt::Vector3 middle = turnFromTreeToWorld(rotation, (lowest + highest) * 0.5f);
            const Spt::Vector3 half = (highest - lowest) * 0.5f;
            const auto reachAlong = [&half](const Spt::Vector3& row) {
                return std::abs(row.mX) * half.mX + std::abs(row.mY) * half.mY + std::abs(row.mZ) * half.mZ;
            };
            const Spt::Vector3 turnedHalf{ .mX = reachAlong(rotation.mRows[0]),
                .mY = reachAlong(rotation.mRows[1]),
                .mZ = reachAlong(rotation.mRows[2]) };
            camera.fit(middle - turnedHalf, middle + turnedHalf);
            if (options.mTarget.has_value())
                camera.setTarget(*options.mTarget);
        }

        OrbitCamera makeCamera(const Options& options)
        {
            OrbitCamera camera;
            camera.setAngles(options.mYaw, options.mPitch);
            camera.setVerticalFieldOfView(options.mVerticalFieldOfView);
            camera.setAspectRatio(static_cast<float>(options.mWidth) / static_cast<float>(options.mHeight));
            if (options.mTarget.has_value())
                camera.setTarget(*options.mTarget);
            if (options.mDistance.has_value())
                camera.setDistance(*options.mDistance);
            return camera;
        }

        SteadyWind makeWind(const Options& options)
        {
            SteadyWind wind;
            wind.advance(options.mSeconds, options.mWindSpeed, options.mTree.mGame);
            return wind;
        }

        void moveSun(SceneLight& light, const Options& options, float hourOfDay, Spt::Game game)
        {
            constexpr Spt::ClimateTimes from6To20{
                .mSunriseBegin = 36, .mSunriseEnd = 60, .mSunsetBegin = 96, .mSunsetEnd = 120
            };
            light.mUnitVectorToSun = Spt::getSunlightDirection(hourOfDay, from6To20, {}, game) * -1;
            light.mSunColour = Spt::getSunlightColour(hourOfDay, from6To20,
                { .mSunrise = options.mSunriseColour,
                    .mDay = light.mSunColour,
                    .mSunset = options.mSunsetColour,
                    .mNight = options.mNightColour },
                game);
        }

        FrameSettings makeFrameSettings(const Options& options, const Scene& scene, double seconds)
        {
            constexpr double gameSecondsPerSecond = 30; // the games' usual time scale
            constexpr double secondsPerHour = 3600;
            constexpr double hoursPerDay = 24;
            FrameSettings settings = options.mFrame;
            settings.mHourOfDay = static_cast<float>(
                std::fmod(settings.mHourOfDay + seconds * gameSecondsPerSecond / secondsPerHour, hoursPerDay));
            if (const std::optional<Spt::Game> game = scene.getGameOfSun();
                options.mSunGoesByTheHour && game.has_value())
                moveSun(settings.mLight, options, settings.mHourOfDay, *game);
            return settings;
        }

        std::filesystem::path chooseOutput(const std::filesystem::path& output, const std::filesystem::path& tree,
            const std::string& extension, bool hasManyTrees)
        {
            if (!hasManyTrees)
                return output;
            std::filesystem::create_directories(output);
            return output / (tree.stem().string() + extension);
        }

        class NewFiles
        {
        public:
            template <class Contents>
            void write(const std::filesystem::path& path, const Contents& contents)
            {
                std::error_code error;
                const auto isSameFile = [&](const std::filesystem::path& written) {
                    return std::filesystem::equivalent(written, path, error);
                };
                if (std::filesystem::exists(path, error) && std::ranges::any_of(mWritten, isSameFile))
                    throw std::runtime_error(path.string() + " would replace a file that was just saved");
                writeFile(path, contents);
                mWritten.push_back(path);
            }

        private:
            std::vector<std::filesystem::path> mWritten;
        };

        std::string describeLod(const LodSetting& setting)
        {
            std::ostringstream text;
            if (const auto* const fixed = std::get_if<FixedLod>(&setting))
                text << "LOD " << fixed->mLod;
            else if (const auto* const level = std::get_if<LodLevel>(&setting))
                text << "LOD level " << level->mLevel;
            else
                text << "LOD by distance";
            return text.str();
        }
    }

    std::size_t findRenderer(std::span<const RendererChoice> renderers, const std::string& name)
    {
        if (renderers.empty())
            throw OptionError("this sptviewer was built without a renderer, so it can only save meshes");
        if (name.empty())
            return 0;
        const auto found = std::ranges::find(renderers, name, &RendererChoice::mName);
        if (found == renderers.end())
            throw OptionError("this sptviewer has no renderer called " + name);
        return static_cast<std::size_t>(found - renderers.begin());
    }

    std::size_t runBatch(const Options& options, std::span<const RendererChoice> renderers, std::ostream& messages)
    {
        std::error_code error;
        const bool hasManyTrees = std::filesystem::is_directory(options.mInput, error);
        const std::filesystem::path picture = options.mPicture.value_or("");
        std::unique_ptr<Renderer> renderer;
        if (!picture.empty())
            renderer = renderers[findRenderer(renderers, options.mRenderer)].mMake(makeSurface(options, false));

        NewFiles files;
        std::size_t failures = 0;
        for (const std::filesystem::path& path : listTrees(options.mInput))
        {
            try
            {
                const std::unique_ptr<Scene> scene = loadScene(path, options);
                messages << scene->getTextureProblems();
                if (options.mMesh.has_value())
                    files.write(chooseOutput(*options.mMesh, path, ".txt", hasManyTrees), makeMesh(*scene));
                OrbitCamera camera = makeCamera(options);
                fitCamera(camera, *scene, options);
                if (options.mDistance.has_value())
                    camera.setDistance(*options.mDistance);
                const FrameSettings settings = makeFrameSettings(options, *scene, options.mSeconds);
                if (options.mNif.has_value())
                    files.write(chooseOutput(*options.mNif, path, ".nif", hasManyTrees),
                        makeNifFile(*scene, camera, settings, options.mNifLeaves));
                if (renderer != nullptr)
                {
                    renderer->setModel(scene->getModel());
                    renderer->draw(scene->makeFrame(camera, makeWind(options).get(), settings));
                    files.write(chooseOutput(picture, path, ".png", hasManyTrees), makePng(renderer->capture()));
                }
            }
            catch (const std::exception& problem)
            {
                messages << path.string() << ": " << problem.what() << '\n';
                ++failures;
            }
        }
        return failures;
    }

    Viewer::Viewer(Options options, std::vector<RendererChoice> renderers, std::ostream& messages)
        : mOptions(std::move(options))
        , mRenderers(std::move(renderers))
        , mMessages(messages)
        , mTrees(listTrees(mOptions.mInput))
        , mRendererNumber(findRenderer(mRenderers, mOptions.mRenderer))
        , mCamera(makeCamera(mOptions))
        , mWind(makeWind(mOptions))
        , mSeconds(mOptions.mSeconds)
    {
        makeRenderer();
        loadTree(mOptions.mDistance.has_value() ? CameraMove::Follow : CameraMove::Fit);
    }

    bool Viewer::update(double seconds)
    {
        const Input input = mRenderer->takeInput();
        if (input.mWantsToClose)
            return false;
        constexpr float degreesPerPixel = 0.3f;
        constexpr float zoomPerNotch = 0.9f;
        mCamera.turn(-input.mDragged.mX * degreesPerPixel, input.mDragged.mY * degreesPerPixel);
        mCamera.zoom(std::pow(zoomPerNotch, input.mScrolled));
        for (const KeyPress& press : input.mKeys)
            if (!handleKey(press))
                return false;

        if (!mIsPaused)
        {
            mWind.advance(seconds, mOptions.mWindSpeed, mOptions.mTree.mGame);
            mSeconds += seconds;
        }
        draw();
        return true;
    }

    void Viewer::draw()
    {
        mCamera.setAspectRatio(mRenderer->getAspectRatio());
        if (mScene != nullptr)
        {
            mRenderer->draw(mScene->makeFrame(mCamera, mWind.get(), makeFrameSettings(mOptions, *mScene, mSeconds)));
            return;
        }
        Frame empty;
        empty.mCamera = mCamera.makeCamera(mCamera.getDistance());
        empty.mBackground = mOptions.mFrame.mLight.mBackground;
        mRenderer->draw(empty);
    }

    void Viewer::loadTree(CameraMove move)
    {
        try
        {
            mScene = loadScene(getTreePath(), mOptions);
            mMessages << mScene->getTextureProblems();
            placeCamera(move);
        }
        catch (const std::exception& problem)
        {
            mScene.reset();
            mMessages << getTreePath().string() << ": " << problem.what() << '\n';
        }
        mRenderer->setModel(mScene != nullptr ? mScene->getModel() : Model{});
        showTitle();
    }

    void Viewer::placeCamera(CameraMove move)
    {
        if (move == CameraMove::Stay || mScene == nullptr)
            return;
        const float distance = mCamera.getDistance();
        const float previousFit = mFittingDistance;
        fitCamera(mCamera, *mScene, mOptions);
        mFittingDistance = mCamera.getDistance();
        if (mOptions.mDistance.has_value())
            mCamera.setDistance(distance);
        else if (move == CameraMove::Follow && previousFit > 0)
            mCamera.zoom(distance / previousFit);
    }

    void Viewer::stepTree(std::ptrdiff_t steps)
    {
        const auto count = static_cast<std::ptrdiff_t>(mTrees.size());
        mTreeNumber = static_cast<std::size_t>((static_cast<std::ptrdiff_t>(mTreeNumber) + steps + count) % count);
        loadTree(CameraMove::Follow);
    }

    void Viewer::stepSeed(int steps)
    {
        const LoadedTree* const grown = mScene != nullptr ? mScene->getGrownTree() : nullptr;
        if (mScene != nullptr && grown == nullptr)
            return;
        std::int64_t seed = mOptions.mTree.mSeed;
        if (seed == Spt::sFileSeed && grown != nullptr)
            seed = grown->mTree.mSeed;
        do
            seed += steps;
        while (seed == Spt::sPickSeed || seed == Spt::sFileSeed);
        mOptions.mTree.mSeed = static_cast<std::int32_t>(std::clamp<std::int64_t>(
            seed, std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()));
        loadTree(CameraMove::Stay);
    }

    void Viewer::stepLod(int steps)
    {
        LodSetting& setting = mOptions.mFrame.mLod;
        const std::size_t count = mScene != nullptr ? mScene->getLodCount() : 0;
        if (const auto* const fixed = std::get_if<FixedLod>(&setting); fixed != nullptr && count > 0)
        {
            const auto next = static_cast<std::ptrdiff_t>(std::min(fixed->mLod, count - 1)) + steps;
            setting = FixedLod{ .mLod = static_cast<std::size_t>(
                                    std::clamp<std::ptrdiff_t>(next, 0, static_cast<std::ptrdiff_t>(count) - 1)) };
        }
        else
            setting = FixedLod{ .mLod = 0 };
        showTitle();
    }

    void Viewer::changeWind(float change)
    {
        mOptions.mWindSpeed = std::clamp(mOptions.mWindSpeed + change, 0.f, sFastestWind);
        showTitle();
    }

    void Viewer::stepGround()
    {
        Ground& ground = mOptions.mFrame.mGround;
        switch (ground)
        {
            case Ground::None:
                ground = Ground::Plain;
                break;
            case Ground::Plain:
                ground = Ground::WithCanopyShadow;
                break;
            case Ground::WithCanopyShadow:
                ground = Ground::None;
                break;
        }
    }

    void Viewer::makeRenderer()
    {
        mRenderer.reset();
        mRenderer = mRenderers[mRendererNumber].mMake(makeSurface(mOptions, true));
        mRenderer->setModel(mScene != nullptr ? mScene->getModel() : Model{});
    }

    void Viewer::switchRenderer()
    {
        if (mRenderers.size() < 2)
            return;
        const std::size_t previous = mRendererNumber;
        mRendererNumber = (mRendererNumber + 1) % mRenderers.size();
        try
        {
            makeRenderer();
        }
        catch (const std::exception& problem)
        {
            mMessages << getRendererName() << ": " << problem.what() << '\n';
            mRendererNumber = previous;
            makeRenderer();
        }
        showTitle();
    }

    bool Viewer::handleKey(const KeyPress& press)
    {
        switch (press.mKey)
        {
            case Key::Escape:
                return false;
            case Key::Left:
                stepTree(-1);
                break;
            case Key::Right:
                stepTree(1);
                break;
            case Key::Up:
                stepSeed(1);
                break;
            case Key::Down:
                stepSeed(-1);
                break;
            case Key::PageUp:
                stepLod(-1);
                break;
            case Key::PageDown:
                stepLod(1);
                break;
            case Key::Letter:
                if (press.mLetter == 'q')
                    return false;
                handleLetter(press.mLetter);
                break;
        }
        return true;
    }

    void Viewer::handleLetter(char letter)
    {
        constexpr float windStep = 0.05f;
        switch (letter)
        {
            case 'f':
                mOptions.mTree.mSeed = Spt::sFileSeed;
                loadTree(CameraMove::Stay);
                break;
            case 'g':
                mOptions.mTree.mGame
                    = mOptions.mTree.mGame == Spt::Game::Oblivion ? Spt::Game::Fallout3 : Spt::Game::Oblivion;
                loadTree(CameraMove::Stay);
                break;
            case 'h':
                stepGround();
                break;
            case 'k':
                mOptions.mFrame.mShowsTrunkCapsule = !mOptions.mFrame.mShowsTrunkCapsule;
                break;
            case 'l':
                mOptions.mFrame.mLod = LodByDistance{};
                showTitle();
                break;
            case '+':
            case '=':
                changeWind(windStep);
                break;
            case '-':
                changeWind(-windStep);
                break;
            case 'p':
                mIsPaused = !mIsPaused;
                break;
            case 'r':
                switchRenderer();
                break;
            case 'c':
                mOptions.mDistance.reset();
                mOptions.mTarget.reset();
                placeCamera(CameraMove::Fit);
                break;
            case 's':
                save("-" + getRendererName() + ".png", [&](const std::filesystem::path& path) {
                    draw();
                    writeFile(path, makePng(mRenderer->capture()));
                });
                break;
            case 'm':
                save(".txt", [&](const std::filesystem::path& path) { writeFile(path, makeMesh(*mScene)); });
                break;
            case 'n':
                save(".nif", [&](const std::filesystem::path& path) {
                    writeFile(path,
                        makeNifFile(
                            *mScene, mCamera, makeFrameSettings(mOptions, *mScene, mSeconds), mOptions.mNifLeaves));
                });
                break;
            default:
                break;
        }
    }

    void Viewer::save(const std::string& ending, const std::function<void(const std::filesystem::path&)>& write)
    {
        if (mScene == nullptr)
            return;
        const std::filesystem::path path = getTreePath().stem().string() + ending;
        try
        {
            write(path);
            mMessages << "saved " << path.string() << '\n';
        }
        catch (const std::exception& problem)
        {
            mMessages << problem.what() << '\n';
        }
    }

    void Viewer::showTitle()
    {
        std::ostringstream title;
        title << getTreePath().filename().string() << " (" << mTreeNumber + 1 << " of " << mTrees.size() << ")";
        const std::optional<DistantTreeGame> game = getDistantTreeGame(getTreePath());
        if (game.has_value())
            title << ", distant trees of " << (game == DistantTreeGame::Skyrim ? "Skyrim" : "Fallout 3")
                  << (mScene == nullptr ? ", can't be shown, " : ", ") << getRendererName();
        else
        {
            if (mScene != nullptr)
                title << ", seed " << mScene->getGrownTree()->mTree.mSeed;
            else
                title << ", can't be grown";
            title << (mOptions.mTree.mGame == Spt::Game::Oblivion ? ", Oblivion" : ", Fallout 3") << ", "
                  << describeLod(mOptions.mFrame.mLod) << ", wind " << mOptions.mWindSpeed << ", " << getRendererName();
        }
        mRenderer->setTitle(title.str());
    }
}
