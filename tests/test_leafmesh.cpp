// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "digest.hpp"
#include "oraclefile.hpp"
#include "sampletree.hpp"
#include "shippedfiles.hpp"

#include <spt/game.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/growtherror.hpp>
#include <spt/growtree.hpp>
#include <spt/readtree.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Spt::Game;
    using SptTest::Digest;
    using SptTest::OracleCase;

    // Names as the oracle hands them out have no folders, so its folder cases are tested on their own below
    void setTextureNames(Spt::TreeFile& file, const std::string& names)
    {
        std::vector<Spt::LeafMap>& maps = file.mLeaves.mMaps;
        std::istringstream stream(names);
        std::size_t map = 0;
        for (std::string name; std::getline(stream, name, '|');)
            maps.at(map++).mTexture = name;
        EXPECT_EQ(map, maps.size());
    }

    class LeafMeshes : public SptTest::ShippedFiles, public testing::WithParamInterface<Game>
    {
    };

    INSTANTIATE_TEST_SUITE_P(
        , LeafMeshes, testing::Values(Game::Oblivion, Game::Fallout3), [](const testing::TestParamInfo<Game>& game) {
            return game.param == Game::Oblivion ? "Oblivion" : "Fallout3";
        });

    TEST_P(LeafMeshes, EveryArrayIsTheGames)
    {
        for (const OracleCase& oracle :
            SptTest::readOracle(GetParam() == Game::Oblivion ? "spt-leaf-drawing" : "spt-fo3-leaf-drawing"))
        {
            SCOPED_TRACE(oracle.at("file") + " " + oracle.at("texture_names") + " LOD " + oracle.at("lod"));
            Spt::TreeFile file = Spt::readTree(load(oracle.at("file")));
            setTextureNames(file, oracle.at("names_handed_out"));
            Spt::GrowthSettings settings;
            settings.mGame = GetParam();
            // The oracle's trees have the file's own size, three leaf groups and the games' dynamic lighting
            file.mLeafLighting.mMethod = 0;
            const Spt::Tree tree = Spt::growTree(file, settings);
            constexpr Spt::WindMatrixNumbers matricesOfOracles{ .mFirst = 2, .mCount = 5 };
            const Spt::LeafMesh mesh = Spt::makeLeafMesh(
                tree, std::stoul(oracle.at("lod")), Spt::turnsLeafTextureOver(file), matricesOfOracles);

            EXPECT_EQ(std::to_string(mesh.mPositions.size()), oracle.at("vertices"));
            EXPECT_EQ(std::to_string(mesh.mTriangles.size() / 3), oracle.at("triangles"));
            Digest positions;
            for (const Spt::Vector3& position : mesh.mPositions)
                positions.add(position.mX).add(position.mY).add(position.mZ);
            EXPECT_EQ(positions.get(), oracle.at("positions_sha256"));
            Digest normals;
            for (const Spt::Vector3& normal : mesh.mNormals)
                normals.add(normal.mX).add(normal.mY).add(normal.mZ);
            EXPECT_EQ(normals.get(), oracle.at("normals_sha256"));
            Digest coordinates;
            for (const Spt::Vector2& coordinate : mesh.mTextureCoordinates)
                coordinates.add(coordinate.mX).add(coordinate.mY);
            EXPECT_EQ(coordinates.get(), oracle.at("texcoords_sha256"));
            Digest windAndCorners;
            for (const Spt::LeafWindAndCorner& vertex : mesh.mWindAndCorners)
                windAndCorners.add(vertex.mWindWeight)
                    .add(vertex.mWindMatrixTimes4)
                    .add(vertex.mCornerAndColour)
                    .add(vertex.mSizeFactor);
            EXPECT_EQ(windAndCorners.get(), oracle.at("wind_and_corner_sha256"));
            Digest indices;
            for (const std::uint32_t index : mesh.mTriangles)
                indices.add(static_cast<std::uint16_t>(index));
            EXPECT_EQ(indices.get(), oracle.at("indices_sha256"));
        }
    }

    TEST(LeafMesh, TheTextureIsTurnedOverWhenFileNamesDiffer)
    {
        const auto isTurned = [](std::string_view last) {
            Spt::TreeFile file;
            std::vector<Spt::LeafMap>& maps = file.mLeaves.mMaps;
            maps.resize(2);
            maps.front().mTexture = R"(C:\Trees\Leaves.tga)";
            maps.back().mTexture = last;
            return Spt::turnsLeafTextureOver(file);
        };
        EXPECT_FALSE(isTurned("Leaves.tga"));
        EXPECT_FALSE(isTurned("D:/Other/Leaves.tga"));
        EXPECT_TRUE(isTurned("leaves.tga"));
        EXPECT_TRUE(isTurned("Leaves.dds"));
        EXPECT_FALSE(Spt::turnsLeafTextureOver({}));
    }

    TEST(LeafMesh, ShaderCornersAreThoseOfEachCard)
    {
        Spt::GrowthSettings settings;
        settings.mLeafGroupCount = 2;
        const Spt::Tree tree = Spt::growTree(SptTest::makeSampleTree(), settings);
        const auto corners = Spt::makeLeafShaderCorners(tree);
        const Spt::LeafLod& lod = tree.mLeafLods.front();
        ASSERT_FALSE(lod.mLeaves.empty());
        for (const Spt::Leaf& leaf : lod.mLeaves)
        {
            const std::size_t card = Spt::getLeafCard(leaf, tree.mLeafGroupCount);
            for (std::size_t corner = 0; corner < 4; ++corner)
            {
                const Spt::Vector2& expected
                    = lod.mCornersByMapEntry.at(static_cast<std::size_t>(leaf.mMapEntry)).at(corner);
                EXPECT_EQ(corners.at(4 * card + corner).mX, expected.mX);
                EXPECT_EQ(corners.at(4 * card + corner).mY, expected.mY);
            }
        }
        EXPECT_EQ(corners.back().mX, 0.f);
    }

    TEST(LeafMesh, RefusesAMissingLod)
    {
        EXPECT_THROW(Spt::makeLeafMesh({}, 0, false), Spt::GrowthError);
    }
}
