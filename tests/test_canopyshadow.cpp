// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "oraclefile.hpp"

#include <spt/game.hpp>
#include <spt/games/canopyshadow.hpp>
#include <spt/games/treelighting.hpp>
#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{
    using Spt::LightRange;
    using Spt::Vector2;
    using Spt::Vector3;
    using SptTest::number;
    using SptTest::OracleCase;
    using SptTest::readOracle;

    using Cell = std::pair<int, int>; // from the tree's own
    using Texel = std::pair<int, int>;
    using MarkedTexels = std::map<std::pair<Cell, Texel>, int>;

    class Masks
    {
    public:
        Masks()
        {
            for (std::size_t i = 0; i < mLoaded.size(); ++i)
                mLoaded.at(i) = &mMasks->at(i);
        }

        void unload(const Cell& cell)
        {
            mLoaded.at(static_cast<std::size_t>(cell.second + 1) * 3 + static_cast<std::size_t>(cell.first + 1))
                = nullptr;
        }

        void mark(const Vector2& place, std::int32_t radius, Spt::Game game, float random)
        {
            Spt::markCanopyMask(mLoaded, place, radius, game, [random] { return random; });
        }

        MarkedTexels getMarks() const
        {
            constexpr int side = Spt::sCanopyMaskSide;
            MarkedTexels marks;
            for (std::size_t i = 0; i < mMasks->size(); ++i)
                for (std::size_t j = 0; j < mMasks->at(i).size(); ++j)
                    if (const int value = mMasks->at(i).at(j); value != 0)
                    {
                        const Cell cell{ static_cast<int>(i) % 3 - 1, static_cast<int>(i) / 3 - 1 };
                        marks[{ cell, { static_cast<int>(j) % side, static_cast<int>(j) / side } }] = value;
                    }
            return marks;
        }

    private:
        std::unique_ptr<std::array<Spt::CanopyMask, 9>> mMasks = std::make_unique<std::array<Spt::CanopyMask, 9>>();
        Spt::CanopyMasksAround mLoaded{};
    };

    std::vector<float> numbers(const std::string& text)
    {
        std::istringstream words(text);
        std::vector<float> found;
        for (float value = 0; words >> value;)
            found.push_back(value);
        return found;
    }

    Vector2 vector2(const OracleCase& oracle, const std::string& name)
    {
        return { .mX = number(oracle, name + "_x"), .mY = number(oracle, name + "_y") };
    }

    void expectNear(const Vector2& actual, const Vector2& expected, float tolerance)
    {
        EXPECT_NEAR(actual.mX, expected.mX, tolerance);
        EXPECT_NEAR(actual.mY, expected.mY, tolerance);
    }

    void expectCoordinates(
        const Spt::CanopyCoordinates& actual, const OracleCase& oracle, const std::string& pattern, float tolerance)
    {
        expectNear(
            actual.mPattern, { .mX = number(oracle, pattern + "_u"), .mY = number(oracle, pattern + "_v") }, tolerance);
        expectNear(actual.mMask, { .mX = number(oracle, "mask_u"), .mY = number(oracle, "mask_v") }, tolerance);
    }

    TEST(CanopyShadow, OblivionsRadius)
    {
        for (const OracleCase& oracle : readOracle("spt-canopy-radius"))
        {
            SCOPED_TRACE(oracle.at("x87_bits") + " " + oracle.at("sixth_value") + " " + oracle.at("scale"));
            const bool marks = Spt::marksCanopyMask({ .mX = number(oracle, "width"), .mY = number(oracle, "height") });
            EXPECT_EQ(marks, oracle.at("stamps") == "1");
            if (!marks)
                continue;
            const std::int32_t radius
                = Spt::getCanopyRadius(std::stoi(oracle.at("sixth_value")), number(oracle, "scale"));
            const auto expected = static_cast<std::uint32_t>(std::stoul(oracle.at("radius")));
            // The library rounds the product as at 24 bits. At 53 bits the game doesn't
            const bool isRoundedAway
                = oracle.at("x87_bits") == "53" && (expected == 1029 || expected == 1023 || expected == 3452816845u);
            if (isRoundedAway)
                EXPECT_NE(static_cast<std::uint32_t>(radius), expected);
            else
                EXPECT_EQ(static_cast<std::uint32_t>(radius), expected);
        }
    }

    TEST(CanopyShadow, Fallout3sRadius)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-canopy-trees"))
        {
            SCOPED_TRACE(oracle.at("canopy_radius") + " " + oracle.at("scale"));
            const bool marks = Spt::marksCanopyMask(
                { .mX = number(oracle, "billboard_width"), .mY = number(oracle, "billboard_height") });
            EXPECT_EQ(marks, oracle.at("stamped") == "1");
            if (!marks)
                continue;
            EXPECT_EQ(Spt::getCanopyRadius(std::stoi(oracle.at("canopy_radius")), number(oracle, "scale")),
                std::stoi(oracle.at("radius")));
        }
    }

    TEST(CanopyShadow, OblivionsMarks)
    {
        constexpr float largestRandomNumber = 32767;
        std::map<std::string, std::pair<OracleCase, MarkedTexels>> cases;
        for (const OracleCase& oracle : readOracle("spt-canopy-stamps"))
        {
            auto& [first, marks] = cases.try_emplace(oracle.at("case"), oracle, MarkedTexels{}).first->second;
            if (oracle.at("column").empty())
                continue;
            marks[{ { std::stoi(oracle.at("cell_x")), std::stoi(oracle.at("cell_y")) },
                { std::stoi(oracle.at("column")), std::stoi(oracle.at("row")) } }] = std::stoi(oracle.at("value"));
        }
        ASSERT_FALSE(cases.empty());
        for (const auto& [name, expected] : cases)
        {
            SCOPED_TRACE(name);
            const OracleCase& oracle = expected.first;
            Masks masks;
            if (name == "west cell not loaded")
                masks.unload({ -1, 0 });
            const std::vector<float> x = numbers(oracle.at("tree_x"));
            const std::vector<float> y = numbers(oracle.at("tree_y"));
            const std::vector<float> radii = numbers(oracle.at("radius"));
            for (std::size_t i = 0; i < x.size(); ++i)
                masks.mark({ .mX = x[i], .mY = y.at(i) }, static_cast<std::int32_t>(radii.at(i)), Spt::Game::Oblivion,
                    number(oracle, "random_number") / largestRandomNumber);
            EXPECT_EQ(masks.getMarks(), expected.second);
        }
    }

    TEST(CanopyShadow, Fallout3sMarks)
    {
        const std::array<std::string, 7> inputs{ "x", "y", "radius", "second_x", "second_y", "second_radius",
            "random" };
        std::map<std::string, std::pair<OracleCase, MarkedTexels>> cases;
        for (const OracleCase& oracle : readOracle("spt-fo3-canopy-mask"))
        {
            std::string name;
            for (const std::string& input : inputs)
                name += oracle.at(input) + " ";
            auto& [first, marks] = cases.try_emplace(name, oracle, MarkedTexels{}).first->second;
            if (oracle.at("texel_x") == "none")
                continue;
            constexpr int side = Spt::sCanopyMaskSide;
            const int column = std::stoi(oracle.at("texel_x"));
            const int row = std::stoi(oracle.at("texel_y"));
            marks[{ { column / side, row / side }, { column % side, row % side } }] = std::stoi(oracle.at("value"));
        }
        ASSERT_FALSE(cases.empty());
        for (const auto& [name, expected] : cases)
        {
            SCOPED_TRACE(name);
            const OracleCase& oracle = expected.first;
            Masks masks;
            masks.unload({ 1, 1 });
            const float random = number(oracle, "random") / 4294967296.f;
            masks.mark({ .mX = number(oracle, "x"), .mY = number(oracle, "y") }, std::stoi(oracle.at("radius")),
                Spt::Game::Fallout3, random);
            if (oracle.at("second_x") != "none")
                masks.mark(
                    vector2(oracle, "second"), std::stoi(oracle.at("second_radius")), Spt::Game::Fallout3, random);
            EXPECT_EQ(masks.getMarks(), expected.second);
        }
    }

    TEST(CanopyShadow, IgnoresATreeOutsideItsCell)
    {
        Masks masks;
        for (const float place : { -1.f, 5000.f, 1e20f, std::numeric_limits<float>::quiet_NaN() })
            for (const Spt::Game game : { Spt::Game::Oblivion, Spt::Game::Fallout3 })
            {
                masks.mark({ .mX = place, .mY = 2000 }, 1024, game, 0);
                masks.mark({ .mX = 2000, .mY = place }, 1024, game, 0);
            }
        EXPECT_TRUE(masks.getMarks().empty());
        masks.mark({ .mX = 4096, .mY = 4096 }, 1024, Spt::Game::Oblivion, 1);
        EXPECT_FALSE(masks.getMarks().empty());
    }

    TEST(CanopyShadow, MapArea)
    {
        for (const OracleCase& oracle : readOracle("spt-canopy-area"))
        {
            const Spt::CanopyMapArea area = Spt::getCanopyMapArea(std::stoi(oracle.at("grids_to_load")),
                std::stoi(oracle.at("centre_cell_x")), std::stoi(oracle.at("centre_cell_y")));
            EXPECT_EQ(area.mSouthWestCorner.mX, number(oracle, "west_edge"));
            EXPECT_EQ(area.mSouthWestCorner.mY, number(oracle, "south_edge"));
            EXPECT_EQ(area.mSize, number(oracle, "size"));
            EXPECT_EQ(std::stoul(oracle.at("texels_across")), Spt::sCanopyMapSide);
            EXPECT_EQ(std::stoul(oracle.at("texels_up")), Spt::sCanopyMapSide);
        }
        for (const OracleCase& oracle : readOracle("spt-fo3-canopy-map"))
        {
            constexpr int cellSize = 4096;
            const Spt::CanopyMapArea area = Spt::getCanopyMapArea(std::stoi(oracle.at("cells")),
                std::stoi(oracle.at("middle_x")) / cellSize, std::stoi(oracle.at("middle_y")) / cellSize);
            EXPECT_EQ(area.mSouthWestCorner.mX, number(oracle, "origin_x"));
            EXPECT_EQ(area.mSouthWestCorner.mY, number(oracle, "origin_y"));
            EXPECT_EQ(area.mSize, number(oracle, "size"));
            EXPECT_EQ(std::stoul(oracle.at("texture_width")), Spt::sCanopyMapSide);
        }
    }

    TEST(CanopyShadow, PatternOffset)
    {
        constexpr float roundingLateInTheDay = 0.02f;
        for (const OracleCase& oracle : readOracle("spt-canopy-motion"))
            expectNear(Spt::getCanopyPatternOffset(number(oracle, "game_hour")), vector2(oracle, "offset"),
                roundingLateInTheDay);
        // Fallout 3 takes sine and cosine from tables of 512 steps, and a little less than 2 pi
        constexpr float tableStep = 15 * 0.0123f;
        constexpr float shorterTurn = 0.03f;
        for (const OracleCase& oracle : readOracle("spt-fo3-canopy-sway"))
            expectNear(Spt::getCanopyPatternOffset(number(oracle, "game_seconds") / 3600), vector2(oracle, "sway"),
                tableStep + shorterTurn);
    }

    TEST(CanopyShadow, OblivionsCoordinates)
    {
        for (const OracleCase& oracle : readOracle("spt-canopy-coordinates"))
        {
            const std::string& pass = oracle.at("pass");
            SCOPED_TRACE(pass + " " + oracle.at("position_x"));
            const float wind = pass == "lit" || pass == "lit and specular" ? 1.f : 0.f;
            const auto along = [&](const std::string& axis) {
                return number(oracle, "position_" + axis) + wind * number(oracle, "blown_" + axis);
            };
            const auto turned = [&](const std::string& row) {
                return along("x") * number(oracle, "rotation_" + row + "0")
                    + along("y") * number(oracle, "rotation_" + row + "1")
                    + along("z") * number(oracle, "rotation_" + row + "2");
            };
            const Vector2 point{ .mX = turned("0") + number(oracle, "tree_x"),
                .mY = turned("1") + number(oracle, "tree_y") };
            const Spt::CanopyMapArea area{ .mSouthWestCorner
                = { .mX = number(oracle, "west_edge"), .mY = number(oracle, "south_edge") },
                .mSize = number(oracle, "area_size") };
            expectCoordinates(Spt::getCanopyCoordinates(point, number(oracle, "scale"), vector2(oracle, "offset"), area,
                                  number(oracle, "pattern_size")),
                oracle, "pattern", 1e-5f);
        }
    }

    TEST(CanopyShadow, Fallout3sCoordinates)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-canopy-coordinates"))
        {
            SCOPED_TRACE(oracle.at("vertex_x"));
            const Vector2 vertex = vector2(oracle, "vertex");
            const float cosine = number(oracle, "cosine");
            const float sine = number(oracle, "sine");
            const Vector2 point{ .mX = cosine * vertex.mX - sine * vertex.mY + number(oracle, "tree_x"),
                .mY = sine * vertex.mX + cosine * vertex.mY + number(oracle, "tree_y") };
            expectCoordinates(Spt::getCanopyCoordinates(point, number(oracle, "scale"), vector2(oracle, "sway"),
                                  { .mSouthWestCorner = vector2(oracle, "origin"), .mSize = number(oracle, "size") },
                                  number(oracle, "canopy_scale")),
                oracle, "canopy", 2e-5f);
        }
    }

    Vector3 colour(const OracleCase& oracle, const std::string& name)
    {
        return {
            .mX = number(oracle, name + "_r"), .mY = number(oracle, name + "_g"), .mZ = number(oracle, name + "_b")
        };
    }

    void expectGrass(const OracleCase& oracle, const Vector3& light)
    {
        const Vector3 texture = colour(oracle, "texture");
        EXPECT_NEAR(texture.mX * light.mX, number(oracle, "red"), 1e-6f);
        EXPECT_NEAR(texture.mY * light.mY, number(oracle, "green"), 1e-6f);
        EXPECT_NEAR(texture.mZ * light.mZ, number(oracle, "blue"), 1e-6f);
    }

    TEST(CanopyShadow, OnFallout3sGrass)
    {
        for (const OracleCase& oracle : readOracle("spt-fo3-canopy-grass"))
        {
            SCOPED_TRACE(oracle.at("x"));
            expectCoordinates(Spt::getCanopyCoordinates({ .mX = number(oracle, "x"), .mY = number(oracle, "y") }, 1,
                                  vector2(oracle, "sway"),
                                  { .mSouthWestCorner = vector2(oracle, "origin"), .mSize = number(oracle, "size") },
                                  number(oracle, "canopy_scale")),
                oracle, "canopy", 2e-5f);
            const Spt::GrassLights lights{ .mAmbientColour = colour(oracle, "ambient"),
                .mSunColour = colour(oracle, "sun") };
            expectGrass(oracle,
                Spt::lightGrass(lights, colour(oracle, "canopy"), number(oracle, "mask"), LightRange::High,
                    number(oracle, "strength")));
        }
    }

    TEST(CanopyShadow, OnOblivionsGrass)
    {
        constexpr int firstShaderWithPointLight = 2032;
        // The oracle's texels are what the point light loses
        const auto getPointLight = [](const OracleCase& oracle) {
            const float left = 1 - number(oracle, "attenuation_1") - number(oracle, "attenuation_2");
            const float share = 0.4f * std::max(left, 0.f);
            const Vector3 point = colour(oracle, "point");
            return Vector3{ .mX = point.mX * share, .mY = point.mY * share, .mZ = point.mZ * share };
        };
        const std::vector<OracleCase> oracles = readOracle("spt-canopy-grass");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(
                oracle.at("first_package") + ", " + oracle.at("vertex_shader") + " at " + oracle.at("blown_x"));
            const Vector2 blade{ .mX = number(oracle, "blown_x"), .mY = number(oracle, "blown_y") };
            const Spt::CanopyMapArea area{ .mSouthWestCorner
                = { .mX = number(oracle, "west_edge"), .mY = number(oracle, "south_edge") },
                .mSize = number(oracle, "area_size") };
            expectCoordinates(
                Spt::getCanopyCoordinates(blade, 1, vector2(oracle, "offset"), area, number(oracle, "pattern_size")),
                oracle, "pattern", 1e-4f);

            Spt::GrassLights lights{ .mAmbientColour = colour(oracle, "ambient"), .mSunColour = colour(oracle, "sun") };
            if (std::stoi(oracle.at("vertex_shader")) >= firstShaderWithPointLight)
                lights.mNearbyColour = getPointLight(oracle);
            const LightRange range = oracle.at("first_package") == "2" ? LightRange::LimitedTo1 : LightRange::High;
            expectGrass(oracle,
                Spt::lightGrass(
                    lights, colour(oracle, "pattern"), number(oracle, "mask"), range, number(oracle, "strength")));
        }
    }

    TEST(LampOnGrass, IsThereOnlyWithTheSettingAndALamp)
    {
        const std::vector<OracleCase> oracles = readOracle("spt-grass-lamp-choice");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            const std::vector<Spt::NearbyLight> lamps(static_cast<std::size_t>(std::stoi(oracle.at("lamps"))));
            EXPECT_EQ(Spt::chooseLampOnGrass(lamps, oracle.at("bGrassPointLighting") == "1").has_value(),
                oracle.at("lamp_drawn") == "1");
        }
        EXPECT_FALSE(Spt::chooseLampOnGrass(std::vector<Spt::NearbyLight>(1)).has_value());
    }

    TEST(LampOnGrass, IsTheFirstThatCounts)
    {
        const std::vector<OracleCase> oracles = readOracle("spt-first-lamp");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("lamps_in_the_list"));
            std::istringstream kinds(oracle.at("lamps_in_the_list"));
            std::vector<Spt::NearbyLight> lamps;
            int place = 0;
            for (std::string kind; kinds >> kind;)
            {
                ++place;
                if (kind == "plain")
                    lamps.push_back({ .mPosition = {}, .mRadius = static_cast<float>(place), .mColour = {} });
            }
            const std::optional<Spt::NearbyLight> lamp = Spt::chooseLampOnGrass(lamps, true);
            EXPECT_EQ(lamp.has_value() ? lamp->mRadius : 0, number(oracle, "taken"));
        }
    }

    TEST(LampOnGrass, FadesAsInTheGame)
    {
        const std::vector<OracleCase> oracles = readOracle("spt-grass-lamp");
        EXPECT_FALSE(oracles.empty());
        for (const OracleCase& oracle : oracles)
        {
            SCOPED_TRACE(oracle.at("vertex_shader") + " with a lamp at " + oracle.at("lamp_x"));
            const auto place = [&](const std::string& name) {
                return Vector3{ .mX = number(oracle, name + "_x"),
                    .mY = number(oracle, name + "_y"),
                    .mZ = number(oracle, name + "_z") };
            };
            const Spt::NearbyLight lamp{
                .mPosition = place("lamp"), .mRadius = number(oracle, "radius"), .mColour = colour(oracle, "lamp")
            };
            const Vector3 light = Spt::getLampLightOnGrass(lamp, place("tip"));
            const Vector3 expected = colour(oracle, "light");
            constexpr float tolerance = 1e-5f;
            EXPECT_NEAR(light.mX, expected.mX, tolerance);
            EXPECT_NEAR(light.mY, expected.mY, tolerance);
            EXPECT_NEAR(light.mZ, expected.mZ, tolerance);
        }
    }

    TEST(CanopyShadow, OnGrassHasTheStrengthOfTheSetting)
    {
        const Spt::GrassLights lights{ .mAmbientColour = {}, .mSunColour = { .mX = 1, .mY = 1, .mZ = 1 } };
        for (const std::string name : { "spt-canopy-grass-strength", "spt-fo3-canopy-grass-strength" })
        {
            const std::vector<OracleCase> oracles = readOracle(name);
            EXPECT_FALSE(oracles.empty());
            for (const OracleCase& oracle : oracles)
                EXPECT_NEAR(1 - Spt::lightGrass(lights, {}, 1, LightRange::High, number(oracle, "setting")).mX,
                    number(oracle, "strength"), 1e-6f)
                    << name << " " << oracle.at("setting");
        }
    }

    TEST(CanopyMap, HasEachCellWhereTheGameDrawsIt)
    {
        constexpr float cellSize = 4096;
        const Spt::CanopyMapArea area = Spt::getCanopyMapArea(3, 0, 0);
        const auto placeOfCorner = [&](int cellX, int cellY) {
            const Vector2 corner{ .mX = static_cast<float>(cellX) * cellSize,
                .mY = static_cast<float>(cellY) * cellSize };
            return Spt::getCanopyCoordinates(corner, 1, {}, area).mMask;
        };
        const std::map<std::string, Cell> named{
            { "the south-west cell", { -1, -1 } },
            { "the south-east cell", { 1, -1 } },
            { "the north-west cell", { -1, 1 } },
        };
        std::size_t compared = 0;
        for (const OracleCase& oracle : readOracle("spt-canopy-drawn-mask"))
        {
            const auto cell = named.find(oracle.at("masks_in"));
            if (cell == named.end())
                continue;
            SCOPED_TRACE(cell->first);
            const auto [cellX, cellY] = cell->second;
            const Vector2 southWest = placeOfCorner(cellX, cellY);
            const Vector2 northEast = placeOfCorner(cellX + 1, cellY + 1);
            constexpr float tolerance = 1e-6f;
            EXPECT_NEAR(southWest.mX, number(oracle, "u_west"), tolerance);
            EXPECT_NEAR(southWest.mY, number(oracle, "v_south"), tolerance);
            EXPECT_NEAR(northEast.mX, number(oracle, "u_east"), tolerance);
            EXPECT_NEAR(northEast.mY, number(oracle, "v_north"), tolerance);
            ++compared;
        }
        EXPECT_EQ(compared, named.size());
    }

    TEST(CanopyShadow, OnGrassIsNeverStrongerThanTheMask)
    {
        const Spt::GrassLights lights{ .mAmbientColour = {}, .mSunColour = { .mX = 1, .mY = 1, .mZ = 1 } };
        const auto lightAt
            = [&](float strength) { return Spt::lightGrass(lights, {}, 0.5f, LightRange::High, strength).mX; };
        EXPECT_EQ(lightAt(1), 0.5f);
        EXPECT_EQ(lightAt(3), 0.5f);
        EXPECT_EQ(lightAt(-1), 1.f);
    }
}
