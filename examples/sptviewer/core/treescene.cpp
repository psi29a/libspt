// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "treescene.hpp"

#include "canopyground.hpp"
#include "capsulecage.hpp"
#include "ddsreader.hpp"
#include "fogdistance.hpp"
#include "loadedtree.hpp"
#include "orbitcamera.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "standintextures.hpp"
#include "vectors.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/games/distantbillboards.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/games/referencerotation.hpp>
#include <spt/games/shading.hpp>
#include <spt/games/textures.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/games/trunkcollision.hpp>
#include <spt/games/winddriver.hpp>
#include <spt/lodchoice.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>
#include <spt/wind.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace SptViewer
{
    namespace
    {
        constexpr std::size_t sCornerCount = 4;
        constexpr float sGamesAlphaTest = 84;
        constexpr bool sCountsBillboard = true;
        constexpr float sReferenceScale = 1;

        using WindMatrices = std::array<Spt::WindMatrix, Spt::sDrivenWindMatrixCount>;

        WindMatrices makeWindMatrices(const Spt::DrivenWind& wind)
        {
            WindMatrices matrices{};
            std::ranges::transform(wind.mAngles, matrices.begin(), Spt::makeWindMatrix);
            return matrices;
        }

        Spt::Vector3 movedByWind(const Spt::Vector3& position, float weight, std::int32_t matrixInput,
            const WindMatrices& matrices, Spt::Game game)
        {
            const std::uint8_t matrix
                = Spt::getWindMatrix(matrixInput, 0, static_cast<std::int32_t>(Spt::sDrivenWindMatrixCount));
            return Spt::moveByWind(position, weight, matrices.at(matrix), game);
        }

        Spt::Vector3 finiteOr(const Spt::Vector3& vector, const Spt::Vector3& replacement)
        {
            return isFinite(vector) ? vector : replacement;
        }

        Spt::Vector2 finiteOr0(const Spt::Vector2& vector)
        {
            return { .mX = std::isfinite(vector.mX) ? vector.mX : 0, .mY = std::isfinite(vector.mY) ? vector.mY : 0 };
        }

        std::vector<std::uint32_t> makeTriangles(const Spt::TriangleStrip& strip)
        {
            std::vector<std::uint32_t> triangles;
            for (std::size_t i = 2; i < strip.size(); ++i)
            {
                const bool isTurned = i % 2 == 1;
                const std::uint32_t first = strip[isTurned ? i - 1 : i - 2];
                const std::uint32_t second = strip[isTurned ? i - 2 : i - 1];
                const std::uint32_t third = strip[i];
                if (first != second && second != third && first != third)
                    triangles.insert(triangles.end(), { first, second, third });
            }
            return triangles;
        }

        // The sines of the games' leaf shaders, whose angle drifts slightly as it grows
        float sineOfHalfTurns(float halfTurns, Spt::Game game)
        {
            constexpr float turn = 2 * std::numbers::pi_v<float>;
            const auto fraction = [](float value) { return value - std::floor(value); };
            if (game == Spt::Game::Fallout3)
                return std::sin(turn * fraction(0.499999583f * halfTurns + 0.5f) - turn / 2);
            return std::cos(turn * fraction(0.499999553f * halfTurns + 0.25f) - turn / 2);
        }

        Spt::Vector3 turnedAboutVertical(const Spt::Vector3& vector, float angle)
        {
            const float sine = std::sin(angle);
            const float cosine = std::cos(angle);
            return { .mX = cosine * vector.mX - sine * vector.mY,
                .mY = sine * vector.mX + cosine * vector.mY,
                .mZ = vector.mZ };
        }

        struct LeafMotion
        {
            float mRockAngle = 0;
            float mRustleAngle = 0;
        };

        LeafMotion findLeafMotion(
            float cornerAndColour, const Spt::DrivenWind& wind, const LoadedTree& tree, const LeafRecordValues& record)
        {
            const float share = cornerAndColour / static_cast<float>(Spt::sLeafShaderCornerCount);
            const auto angleOf = [&](float amount, float scale, float time) {
                return amount * scale * sineOfHalfTurns(share + time, tree.mGame);
            };
            return { .mRockAngle
                = angleOf(wind.mRockAmount, tree.mFile.mLeafRockScale, wind.mRockTime * record.mRockSpeed),
                .mRustleAngle
                = angleOf(wind.mRustleAmount, tree.mFile.mLeafRustleScale, wind.mRustleTime * record.mRustleSpeed) };
        }

        Spt::Vector3 placeCorner(const Spt::Vector2& corner, const LeafMotion& motion, const CameraAxes& axes)
        {
            const float sine = std::sin(motion.mRockAngle);
            const float cosine = std::cos(motion.mRockAngle);
            const Spt::Vector3 right = turnedAboutVertical(axes.mRight, motion.mRustleAngle);
            const Spt::Vector3 upward = turnedAboutVertical(axes.mUp, motion.mRustleAngle);
            return right * (cosine * corner.mX - sine * corner.mY) + upward * (sine * corner.mX + cosine * corner.mY);
        }

        Spt::Vector3 cross(const Spt::Vector3& left, const Spt::Vector3& right)
        {
            return { .mX = left.mY * right.mZ - left.mZ * right.mY,
                .mY = left.mZ * right.mX - left.mX * right.mZ,
                .mZ = left.mX * right.mY - left.mY * right.mX };
        }

        void hideBack(std::span<Vertex, sCornerCount> placed, const std::array<Spt::Vector2, sCornerCount>& card,
            const Spt::Vector3& camera)
        {
            const float area = (card[2].mX - card[0].mX) * (card[3].mY - card[1].mY)
                - (card[2].mY - card[0].mY) * (card[3].mX - card[1].mX);
            const Spt::Vector3 placedArea
                = cross(placed[2].mPosition - placed[0].mPosition, placed[3].mPosition - placed[1].mPosition);
            const bool showsBack = dot(placedArea, camera - placed[0].mPosition) * area < 0;
            if (showsBack)
                for (Vertex& vertex : placed)
                    vertex.mPosition = placed[0].mPosition;
        }

        // The fractions of the position and the scale, which hold the light, are those of most shipped trees
        Spt::Vector3 lightBillboardOnFlatLand(const SceneLight& light)
        {
            const Spt::BillboardTree tree{
                .mPosition = { .mX = 0.5f, .mY = 0.5f, .mZ = 0.97f }, .mRotation = {}, .mScalePercent = 99.97f
            };
            return Spt::lightBillboard(tree,
                { .mTravelDirection = light.mUnitVectorToSun * -1,
                    .mColour = light.mSunColour,
                    .mAmbientColour = light.mAmbientColour });
        }

        bool isInLoadedCells(const Spt::Vector3& camera)
        {
            const auto cellsAway
                = [](float distance) { return static_cast<int>(std::abs(std::floor(distance / sCellSize + 0.5f))); };
            return std::max(cellsAway(camera.mX), cellsAway(camera.mY)) <= Spt::DistantGridSettings{}.mGridsToLoad / 2;
        }

        template <class PlaceCorner>
        std::vector<Vertex> makeBillboardVertices(
            const Spt::Billboard& billboard, const Spt::Vector3& light, PlaceCorner&& placeCorner)
        {
            std::vector<Vertex> vertices(sCornerCount);
            for (std::size_t i = 0; i < sCornerCount; ++i)
            {
                vertices[i].mPosition = placeCorner(billboard.mCorners.at(i));
                vertices[i].mTextureCoordinates = billboard.mTextureCoordinates.at(i);
                vertices[i].mLight = light;
            }
            return vertices;
        }

        void showDistantBillboard(
            DrawnPart& part, std::vector<Vertex> vertices, const Camera& camera, const std::optional<Spt::Fog>& fog)
        {
            std::optional<Spt::FogRange> fogRange;
            if (fog.has_value())
            {
                fogRange = fog->mRange;
                for (Vertex& vertex : vertices)
                    vertex.mFogAmount = Spt::getBillboardFogAmount(
                        getFogDistance(vertex.mPosition, camera), fogRange->mStart, fogRange->mEnd);
            }
            const Spt::FadeRange fade = Spt::getBillboardFadeRange({}, fogRange);
            part.mOpacity = Spt::getBillboardFade({}, camera.mPosition, fade.mStart, fade.mLength);
            part.mIsVisible = part.mOpacity > 0;
            if (!part.mIsVisible)
                return;
            part.mAlphaTest = Spt::sBillboardKeepsAlphaAbove * std::numeric_limits<std::uint8_t>::max();
            part.mMipmapBias = Spt::sBillboardMipmapBias;
            part.mVertices = std::move(vertices);
        }

        std::string withDdsExtension(std::string_view path)
        {
            path.remove_prefix(path.find_last_of(R"(\/)") + 1);
            return std::string(path.substr(0, path.rfind('.'))).append(".dds");
        }

        std::shared_ptr<const Texture> share(Texture texture)
        {
            return std::make_shared<const Texture>(std::move(texture));
        }

        template <class Part>
        const Part* findPart(const std::vector<std::optional<Part>>& partsByLod, const Spt::DrawnLod& lod)
        {
            if (!Spt::isVisible(lod) || lod.mLod >= partsByLod.size())
                return nullptr;
            const std::optional<Part>& part = partsByLod[lod.mLod];
            return part.has_value() ? &*part : nullptr;
        }

        template <class Part>
        std::optional<std::size_t> findLod(const std::vector<std::optional<Part>>& partsByLod, std::size_t modelPart)
        {
            for (std::size_t lod = 0; lod < partsByLod.size(); ++lod)
                if (const std::optional<Part>& part = partsByLod[lod]; part.has_value() && part->mPart == modelPart)
                    return lod;
            return std::nullopt;
        }
    }

    TreeScene::TreeScene(LoadedTree tree, const TextureChoice& textures, const CanopyRecordValues& canopy)
        : mTree(std::move(tree))
    {
        Material branches = makeBranchMaterial(textures);
        branches.mCanopyMask
            = share(makeCanopyMaskTexture(mTree.mGame, canopy.mBillboardSize.value_or(getGrownSize()), canopy.mRadius));
        if (textures.mFolder.has_value())
            if (std::optional<DdsTexture> pattern
                = textures.mFolder->load(Spt::sCanopyPatternTexture, mTextureProblems))
                branches.mCanopyPattern = share(std::move(pattern->mLevels));
        if (branches.mCanopyPattern == nullptr)
            branches.mCanopyPattern = share(makeStandInLeafShade());

        addStrips(mTree.mTree.mBranches, branches, mBranchLods);
        if (!mTree.mTree.mFronds.mPositions.empty())
        {
            Material material;
            material.mShading = Shading::PerVertex;
            material.mColour = share(makeStandInBark());
            addStrips(mTree.mTree.mFronds, material, mFrondLods);
        }
        addGround(branches);
        addBillboard(textures);
        addTrunkCapsule();
        addLeaves(makeLeafMaterial(textures), Spt::turnsLeafTextureOver(mTree.mFile));
    }

    std::size_t TreeScene::getLodCount() const
    {
        return std::max({ mBranchLods.size(), mFrondLods.size(), mLeafLods.size() });
    }

    std::optional<std::size_t> TreeScene::findBranchLod(std::size_t modelPart) const
    {
        return findLod(mBranchLods, modelPart);
    }

    std::optional<std::size_t> TreeScene::findLeafLod(std::size_t modelPart) const
    {
        return findLod(mLeafLods, modelPart);
    }

    void TreeScene::addStrips(
        const Spt::Geometry& geometry, const Material& material, std::vector<std::optional<StripPart>>& parts)
    {
        for (const Spt::TriangleStrip& strip : geometry.mLodStrips)
        {
            std::vector<std::uint32_t> triangles = makeTriangles(strip);
            if (triangles.empty())
            {
                parts.emplace_back(std::nullopt);
                continue;
            }
            StripPart part{ .mPart = mModel.mParts.size(), .mVertices = {} };
            std::unordered_map<std::uint32_t, std::uint32_t> newNumbers;
            for (std::uint32_t& vertex : triangles)
            {
                const auto [found, isNew]
                    = newNumbers.try_emplace(vertex, static_cast<std::uint32_t>(part.mVertices.size()));
                if (isNew)
                    part.mVertices.push_back(vertex);
                vertex = found->second;
            }
            mModel.mParts.push_back(
                { .mMaterial = material, .mVertexCount = part.mVertices.size(), .mTriangles = std::move(triangles) });
            parts.emplace_back(std::move(part));
        }
    }

    void TreeScene::addLeaves(const Material& material, bool turnsTextureOver)
    {
        for (std::size_t lod = 0; lod < mTree.mTree.mLeafLods.size(); ++lod)
        {
            Spt::LeafMesh mesh = Spt::makeLeafMesh(mTree.mTree, lod, turnsTextureOver);
            if (mesh.mTriangles.empty())
            {
                mLeafLods.emplace_back(std::nullopt);
                continue;
            }
            LeafPart part{ .mPart = mModel.mParts.size(), .mVertices = {}, .mCornersAndColours = {} };
            for (std::size_t i = 0; i < mesh.mPositions.size(); ++i)
            {
                Vertex vertex;
                vertex.mPosition = mesh.mPositions[i];
                vertex.mNormal = finiteOr(mesh.mNormals[i], { .mX = 0, .mY = 0, .mZ = 1 });
                vertex.mTextureCoordinates = finiteOr0(mesh.mTextureCoordinates[i]);
                part.mVertices.push_back(vertex);
                part.mCornersAndColours.push_back(mesh.mWindAndCorners[i].mCornerAndColour);
            }
            mModel.mParts.push_back({ .mMaterial = material,
                .mVertexCount = part.mVertices.size(),
                .mTriangles = std::move(mesh.mTriangles) });
            mLeafLods.emplace_back(std::move(part));
        }
    }

    Material TreeScene::makeBranchMaterial(const TextureChoice& textures)
    {
        Material material;
        const std::optional<Spt::BranchTextures> names = Spt::getBranchTextures(mTree.mFile);
        if (textures.mFolder.has_value() && names.has_value())
        {
            if (std::optional<DdsTexture> colour = textures.mFolder->load(names->mColour, mTextureProblems))
                material.mColour = share(std::move(colour->mLevels));
            if (names->mNormal.has_value())
                if (std::optional<DdsTexture> normal = textures.mFolder->load(*names->mNormal, mTextureProblems))
                {
                    mNormalMapHasAlpha = normal->mHasAlphaChannel;
                    material.mNormal = share(std::move(normal->mLevels));
                }
        }
        if (material.mColour == nullptr)
            material.mColour = share(makeStandInBark());
        return material;
    }

    Material TreeScene::makeLeafMaterial(const TextureChoice& textures)
    {
        Material material;
        material.mShading = Shading::PerVertex;
        mLeafTexture
            = Spt::getLeafTexture(textures.mLeafIcon.empty() ? textures.mTreeName + ".dds" : textures.mLeafIcon);
        if (textures.mFolder.has_value())
        {
            std::vector<std::string> icons;
            if (!textures.mLeafIcon.empty())
                icons.push_back(textures.mLeafIcon);
            else
            {
                icons.push_back(withDdsExtension(mTree.mFile.mCompositeMap.mTexture));
                icons.push_back(textures.mTreeName + ".dds");
                for (const Spt::LeafMap& map : mTree.mFile.mLeaves.mMaps)
                    icons.push_back(withDdsExtension(map.mTexture));
            }
            for (const std::string& icon : icons)
                if (material.mColour == nullptr)
                    if (std::optional<DdsTexture> found
                        = textures.mFolder->load(Spt::getLeafTexture(icon), mTextureProblems))
                    {
                        material.mColour = share(std::move(found->mLevels));
                        mLeafTexture = Spt::getLeafTexture(icon);
                    }
        }
        if (material.mColour == nullptr)
            material.mColour = share(makeStandInLeaves(mTree.mTree.mLeafTextureCoordinatesByMapEntry));
        return material;
    }

    void TreeScene::addGround(const Material& branches)
    {
        Material material = branches;
        material.mColour = share(makeStandInGround());
        material.mNormal = nullptr;
        mGroundPart = mModel.mParts.size();
        mModel.mParts.push_back({ .mMaterial = std::move(material),
            .mVertexCount = makeGroundVertices(std::nullopt).size(),
            .mTriangles = { sGroundTriangles.begin(), sGroundTriangles.end() } });
    }

    Spt::Vector2 TreeScene::getGrownSize() const
    {
        const auto& [lowest, highest, radius] = mTree.mTree.mBounds;
        return { .mX = std::max(highest.mX - lowest.mX, highest.mY - lowest.mY), .mY = highest.mZ };
    }

    void TreeScene::addBillboard(const TextureChoice& textures)
    {
        Material material;
        material.mShading = Shading::PerVertex;
        const std::string model = "\\" + textures.mTreeName + ".spt";
        if (textures.mFolder.has_value())
            if (std::optional<DdsTexture> found
                = textures.mFolder->load(Spt::getBillboardTexture(model), mTextureProblems))
                material.mColour = share(std::move(found->mLevels));
        if (material.mColour == nullptr)
        {
            constexpr Spt::Quad wholeTexture{ { { .mX = 0, .mY = 0 }, { .mX = 1, .mY = 0 }, { .mX = 1, .mY = 1 },
                { .mX = 0, .mY = 1 } } };
            material.mColour = share(makeStandInTrees({ &wholeTexture, 1 }));
        }
        mBillboardPart = mModel.mParts.size();
        mModel.mParts.push_back(
            { .mMaterial = std::move(material), .mVertexCount = sCornerCount, .mTriangles = { 0, 1, 2, 0, 2, 3 } });
    }

    void TreeScene::addTrunkCapsule()
    {
        constexpr bool hasCollisionNif = false;
        if (Spt::chooseTrunkCollision(mTree.mTree.mTrunk, sReferenceScale, hasCollisionNif)
            != Spt::TrunkCollision::Capsule)
            return;
        Material material;
        material.mShading = Shading::PerVertex;
        material.mColour = share(makeCageBars());
        mTrunkCapsulePart = mModel.mParts.size();
        mModel.mParts.push_back({ .mMaterial = std::move(material),
            .mVertexCount = makeCapsuleCageVertices({}).size(),
            .mTriangles = makeCapsuleCageTriangles() });
    }

    std::vector<Vertex> TreeScene::makeDistantBillboard(const FrameSettings& settings, const CameraAxes& axes) const
    {
        const std::optional<Spt::Billboard> billboard
            = Spt::makeBillboard(settings.mBillboardSize.value_or(getGrownSize()));
        if (!billboard.has_value())
            return {};
        const Spt::Vector2 viewDirection{ .mX = -axes.mBackward.mX, .mY = -axes.mBackward.mY };
        return makeBillboardVertices(*billboard, lightBillboardOnFlatLand(settings.mLight),
            [&](const Spt::Vector2& corner) { return Spt::placeBillboardCorner(corner, {}, viewDirection); });
    }

    std::vector<Vertex> TreeScene::makeLastLodBillboard(const FrameSettings& settings, const Spt::Vector3& camera) const
    {
        const Spt::Billboard billboard = Spt::makeLastLodBillboard(settings.mBillboardSize.value_or(getGrownSize()).mY);
        const Spt::ReferenceRotation& rotation = settings.mRotation;
        const SceneLight& light = settings.mLight;
        const Spt::SunFactors sun = Spt::getSunFactors({}, Spt::Place::Outdoors, mTree.mGame);
        const Spt::Vector3 cameraInTreeSpace = turnFromWorldToTree(rotation, camera);
        return makeBillboardVertices(billboard,
            Spt::lightLastLodBillboard(turnFromTreeToWorld(rotation, Spt::sLastLodBillboardNormal),
                { .mTravelDirection = light.mUnitVectorToSun * -1,
                    .mColour = light.mSunColour * sun.mOnBranches,
                    .mAmbientColour = light.mAmbientColour }),
            [&](const Spt::Vector2& corner) {
                return turnFromTreeToWorld(rotation, Spt::turnLastLodBillboardCorner(corner, cameraInTreeSpace));
            });
    }

    Spt::LodChoice TreeScene::chooseLods(const LodSetting& setting, const Spt::Vector3& camera) const
    {
        if (const auto* const fixed = std::get_if<FixedLod>(&setting))
        {
            const auto choose = [&](std::size_t count) -> std::optional<Spt::DrawnLod> {
                if (count == 0)
                    return std::nullopt;
                return Spt::DrawnLod{ .mLod = std::min(fixed->mLod, count - 1), .mAlphaTest = sGamesAlphaTest };
            };
            Spt::LodChoice choice{ .mBranches = choose(mBranchLods.size()),
                .mFronds = choose(mFrondLods.size()),
                .mLeaves = {},
                .mBillboard = std::nullopt };
            if (const std::optional<Spt::DrawnLod> leaves = choose(mLeafLods.size()))
                choice.mLeaves = Spt::DrawnLods(*leaves);
            return choice;
        }
        const auto* const chosen = std::get_if<LodLevel>(&setting);
        const float level = chosen != nullptr ? chosen->mLevel : Spt::getLodLevel(mTree.mFile, {}, camera);
        return Spt::chooseLods(mTree.mFile, level, sCountsBillboard, mTree.mGame);
    }

    bool TreeScene::isGrownTreeDrawn(const Spt::LodChoice& choice) const
    {
        const auto isDrawn = [](const auto& partsByLod, const std::optional<Spt::DrawnLod>& lod) {
            return lod.has_value() && findPart(partsByLod, *lod) != nullptr;
        };
        return isDrawn(mBranchLods, choice.mBranches) || isDrawn(mFrondLods, choice.mFronds)
            || std::ranges::any_of(choice.mLeaves, [&](const Spt::DrawnLod& lod) { return isDrawn(mLeafLods, lod); });
    }

    struct TreeScene::Surroundings
    {
        const FrameSettings& mSettings;
        const Spt::DrivenWind& mWind;
        WindMatrices mWindMatrices;
        CameraAxes mAxes;
        const Camera& mCamera;
        Spt::TreeLights mLights;
        float mSunOnLeaves = 1;
        std::optional<Spt::Vector2> mCanopyPatternOffset;
        Spt::ReferenceRotation mRotation;

        Spt::Vector3 toWorld(const Spt::Vector3& vector) const { return turnFromTreeToWorld(mRotation, vector); }

        float getFogAmount(const Spt::Vector3& position) const
        {
            const std::optional<Spt::Fog>& fog = mSettings.mLight.mFog;
            return fog.has_value() ? Spt::getFogAmount(getFogDistance(position, mCamera), *fog) : 0;
        }
    };

    std::vector<Vertex> TreeScene::makeStripVertices(const VertexNumbers& numbers, const Spt::Geometry& geometry,
        Shading shading, const Surroundings& surroundings) const
    {
        std::vector<Vertex> vertices;
        vertices.reserve(numbers.size());
        for (const std::size_t number : numbers)
        {
            Vertex vertex;
            vertex.mPosition = movedByWind(geometry.mPositions[number], geometry.mWindWeights[number],
                geometry.mWindMatrixInputs[number], surroundings.mWindMatrices, mTree.mGame);
            vertex.mNormal = finiteOr(geometry.mNormals[number], { .mX = 0, .mY = 0, .mZ = 1 });
            vertex.mTangent = finiteOr(geometry.mTangents[number], { .mX = 1, .mY = 0, .mZ = 0 });
            vertex.mBinormal = finiteOr(geometry.mBinormals[number], { .mX = 0, .mY = 1, .mZ = 0 });
            vertex.mTextureCoordinates = finiteOr0(geometry.mTextureCoordinates[number]);
            vertex.mShade = static_cast<float>(geometry.mColours[number][1]) / 255;
            if (shading == Shading::PerVertex)
                vertex.mLight
                    = Spt::lightFrond({ .mPosition = vertex.mPosition,
                                          .mNormal = vertex.mNormal,
                                          .mVertexColour = Spt::Vector3{ .mX = 1, .mY = 1, .mZ = 1 } * vertex.mShade },
                        surroundings.mLights, surroundings.mSunOnLeaves);
            for (Spt::Vector3* const vector :
                { &vertex.mPosition, &vertex.mNormal, &vertex.mTangent, &vertex.mBinormal })
                *vector = surroundings.toWorld(*vector);
            vertex.mFogAmount = surroundings.getFogAmount(vertex.mPosition);
            if (shading == Shading::PerPixel && surroundings.mCanopyPatternOffset.has_value())
                vertex.mCanopy = getCanopyCoordinatesAroundTree(vertex.mPosition, *surroundings.mCanopyPatternOffset);
            vertices.push_back(vertex);
        }
        return vertices;
    }

    std::vector<Vertex> TreeScene::makeLeafVertices(
        const LeafPart& part, const Spt::LeafLod& lod, const Surroundings& surroundings) const
    {
        const LeafRecordValues& record = surroundings.mSettings.mLeaves;
        std::vector<Vertex> vertices = part.mVertices;
        std::array<Spt::Vector2, sCornerCount> card{};
        for (std::size_t i = 0; i < vertices.size(); ++i)
        {
            const Spt::Leaf& leaf = lod.mLeaves[i / sCornerCount];
            const float cornerAndColour = part.mCornersAndColours[i];
            const float cornerIndex = std::floor(cornerAndColour);
            const Spt::Vector2 corner = finiteOr0(lod.mCornersByMapEntry.at(static_cast<std::size_t>(leaf.mMapEntry))
                    .at(static_cast<std::size_t>(cornerIndex) % sCornerCount));
            const LeafMotion motion = findLeafMotion(cornerAndColour, surroundings.mWind, mTree, record);

            Vertex& vertex = vertices[i];
            vertex.mPosition = movedByWind(leaf.mCentre + placeCorner(corner, motion, surroundings.mAxes),
                leaf.mWindWeight, leaf.mWindMatrixInput, surroundings.mWindMatrices, mTree.mGame);
            vertex.mNormal = Spt::bendLeafNormal(vertex.mNormal, corner, record.mCornerBend);
            vertex.mShade = cornerAndColour - cornerIndex;
            vertex.mLight
                = Spt::lightLeaf({ .mPosition = vertex.mPosition, .mNormal = vertex.mNormal, .mShade = vertex.mShade },
                    surroundings.mLights, surroundings.mSunOnLeaves);
            vertex.mPosition = surroundings.toWorld(vertex.mPosition);
            vertex.mNormal = surroundings.toWorld(vertex.mNormal);
            vertex.mFogAmount = surroundings.getFogAmount(vertex.mPosition);

            card.at(i % sCornerCount) = corner;
            if (i % sCornerCount == sCornerCount - 1)
                hideBack(std::span(vertices).subspan(i + 1 - sCornerCount).first<sCornerCount>(), card,
                    surroundings.mCamera.mPosition);
        }
        return vertices;
    }

    Frame TreeScene::makeFrame(
        const OrbitCamera& camera, const Spt::DrivenWind& wind, const FrameSettings& settings) const
    {
        const Spt::Bounds& bounds = mTree.mTree.mBounds;
        const bool isEmpty = bounds.mMinimum.mX > bounds.mMaximum.mX;
        const float radius = isEmpty ? 0 : getLength(bounds.mMaximum - bounds.mMinimum) / 2;
        const Spt::ReferenceRotation& rotation = settings.mRotation;
        const Spt::Vector3 middle = turnFromTreeToWorld(rotation, (bounds.mMinimum + bounds.mMaximum) * 0.5f);
        const float shift = getLength(middle - camera.getTarget());
        constexpr float roomForWind = 2;

        const CameraAxes axes = camera.getAxes();
        const Spt::LodChoice choice = chooseLods(settings.mLod, camera.getPosition());
        const bool isGrownTree = isGrownTreeDrawn(choice);
        std::vector<Vertex> billboard;
        const bool isInDistantLand
            = mTree.mGame == Spt::Game::Oblivion && !isGrownTree && !isInLoadedCells(camera.getPosition());
        if (choice.mBillboard.has_value() && Spt::isVisible(*choice.mBillboard))
            billboard = isInDistantLand ? makeDistantBillboard(settings, axes)
                                        : makeLastLodBillboard(settings, camera.getPosition());
        std::optional<Spt::Vector2> canopyPatternOffset;
        if (settings.mGround == Ground::WithCanopyShadow && isGrownTree)
            canopyPatternOffset = Spt::getCanopyPatternOffset(settings.mHourOfDay);
        std::vector<Vertex> ground;
        if (settings.mGround != Ground::None)
            ground = makeGroundVertices(canopyPatternOffset);
        std::vector<Vertex> trunkCapsule;
        if (settings.mShowsTrunkCapsule && mTrunkCapsulePart.has_value())
            trunkCapsule
                = makeCapsuleCageVertices(Spt::makeTrunkCapsule(mTree.mTree.mTrunk, sReferenceScale, mTree.mGame));
        for (Vertex& vertex : trunkCapsule)
            vertex.mPosition = turnFromTreeToWorld(rotation, vertex.mPosition);
        float reach = radius * roomForWind + shift;
        for (const std::vector<Vertex>* const vertices : { &billboard, &ground, &trunkCapsule })
            for (const Vertex& vertex : *vertices)
                reach = std::max(reach, getLength(vertex.mPosition - camera.getTarget()));

        const SceneLight& light = settings.mLight;
        const bool hasSun = light.mSunColour.mX > 0 || light.mSunColour.mY > 0 || light.mSunColour.mZ > 0;
        const Camera eye = camera.makeCamera(reach + 1);
        const std::optional<float> highlightFade
            = Spt::getHighlightFade(Spt::getDistanceToSphere(eye.mPosition, middle, radius));
        const Spt::SunFactors sun = Spt::getSunFactors({}, Spt::Place::Outdoors, mTree.mGame);
        Frame frame{ .mCamera = eye,
            .mLighting = { .mAmbientColour = light.mAmbientColour,
                .mUnitVectorToSun = light.mUnitVectorToSun,
                .mSunColour = light.mSunColour * sun.mOnBranches,
                .mFog = light.mFog,
                .mHasHighlights = mNormalMapHasAlpha && hasSun && highlightFade.has_value(),
                .mGloss = Spt::sBranchGloss,
                .mSunHighlightFactor = highlightFade.value_or(0),
                .mHasCanopyShadow = canopyPatternOffset.has_value() },
            .mBackground = light.mBackground,
            .mParts = std::vector<DrawnPart>(mModel.mParts.size(), { .mIsVisible = false, .mVertices = {} }) };

        const Surroundings surroundings{ .mSettings = settings,
            .mWind = wind,
            .mWindMatrices = makeWindMatrices(wind),
            .mAxes = axes,
            .mCamera = frame.mCamera,
            .mLights = { .mAmbientColour = light.mAmbientColour,
                .mUnitVectorToSun = turnFromWorldToTree(rotation, light.mUnitVectorToSun),
                .mSunColour = light.mSunColour,
                .mNearby = {} },
            .mSunOnLeaves = sun.mOnLeaves,
            .mCanopyPatternOffset = canopyPatternOffset,
            .mRotation = rotation };
        const auto show = [&](std::size_t part, const Spt::DrawnLod& lod, std::vector<Vertex> vertices) {
            DrawnPart& drawn = frame.mParts[part];
            drawn.mIsVisible = true;
            drawn.mAlphaTest = lod.mAlphaTest;
            drawn.mVertices = std::move(vertices);
        };

        if (!trunkCapsule.empty() && mTrunkCapsulePart.has_value())
        {
            for (Vertex& vertex : trunkCapsule)
                vertex.mFogAmount = surroundings.getFogAmount(vertex.mPosition);
            show(*mTrunkCapsulePart, { .mLod = 0, .mAlphaTest = sGamesAlphaTest }, std::move(trunkCapsule));
        }

        const auto showStrips
            = [&](const std::vector<std::optional<StripPart>>& partsByLod, const std::optional<Spt::DrawnLod>& lod,
                  const Spt::Geometry& geometry, Shading shading) {
                  if (!lod.has_value())
                      return;
                  if (const StripPart* const part = findPart(partsByLod, *lod))
                      show(part->mPart, *lod, makeStripVertices(part->mVertices, geometry, shading, surroundings));
              };

        const Spt::Tree& tree = mTree.mTree;
        showStrips(mBranchLods, choice.mBranches, tree.mBranches, Shading::PerPixel);
        showStrips(mFrondLods, choice.mFronds, tree.mFronds, Shading::PerVertex);
        for (const Spt::DrawnLod& lod : choice.mLeaves)
            if (const LeafPart* const part = findPart(mLeafLods, lod))
                show(part->mPart, lod, makeLeafVertices(*part, tree.mLeafLods[lod.mLod], surroundings));
        if (!ground.empty())
        {
            frame.mParts[mGroundPart].mIsVisible = true;
            frame.mParts[mGroundPart].mVertices = std::move(ground);
        }
        if (billboard.empty() || !choice.mBillboard.has_value())
            return frame;
        if (isInDistantLand)
        {
            showDistantBillboard(frame.mParts[mBillboardPart], std::move(billboard), eye, light.mFog);
            return frame;
        }
        for (Vertex& vertex : billboard)
            vertex.mFogAmount = surroundings.getFogAmount(vertex.mPosition);
        show(mBillboardPart, *choice.mBillboard, std::move(billboard));
        if (mTree.mGame == Spt::Game::Oblivion)
            frame.mParts[mBillboardPart].mMipmapBias = Spt::sStandInBillboardMipmapBias;
        return frame;
    }
}
