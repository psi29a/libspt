// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "madeupfile.hpp"
#include "nifwriter.hpp"
#include "oraclefile.hpp"

#include <spt/treefile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using SptViewer::NifBillboard;
    using SptViewer::NifPart;

    class NifOracle
    {
    public:
        // Names the first field that differs, or nothing when the files are the same
        std::string compareWith(const std::vector<std::byte>& file) const
        {
            std::size_t position = 0;
            for (const SptTest::OracleCase& field : mFields)
            {
                const std::vector<std::byte> expected = SptTest::bytesFromHex(field.at("bytes"));
                if (file.size() < position + expected.size()
                    || !std::ranges::equal(std::span(file).subspan(position, expected.size()), expected))
                    return "block " + field.at("block") + ", " + field.at("kind") + ", " + field.at("field");
                position += expected.size();
            }
            return position == file.size() ? "" : "the end";
        }

        // All numbers of a block's fields of one name
        template <class Number>
        std::vector<Number> getNumbers(const std::string& block, std::string_view name) const
        {
            std::vector<Number> numbers;
            for (const SptTest::OracleCase& field : mFields)
                if (field.at("block") == block && field.at("field") == name)
                {
                    std::istringstream stream(field.at("value"));
                    for (Number number{}; stream >> number;)
                        numbers.push_back(number);
                }
            return numbers;
        }

        std::vector<Spt::Vector3> getVectors(const std::string& block, std::string_view name) const
        {
            const std::vector<float> numbers = getNumbers<float>(block, name);
            std::vector<Spt::Vector3> vectors;
            for (std::size_t i = 0; i + 3 <= numbers.size(); i += 3)
                vectors.push_back({ .mX = numbers[i], .mY = numbers[i + 1], .mZ = numbers[i + 2] });
            return vectors;
        }

        NifPart getPart(const std::string& name, const std::string& texture, const std::string& tangents,
            const std::string& data) const
        {
            NifPart part;
            part.mName = name;
            part.mTexture = texture;
            part.mPositions = getVectors(data, "position");
            part.mNormals = getVectors(data, "normal");
            part.mDirectionsOfV = getVectors(tangents, "along v");
            part.mDirectionsOfU = getVectors(tangents, "along u");
            const std::vector<float> coordinates = getNumbers<float>(data, "texture coordinate");
            for (std::size_t i = 0; i + 2 <= coordinates.size(); i += 2)
                part.mTextureCoordinates.push_back({ .mX = coordinates[i], .mY = coordinates[i + 1] });
            const std::vector<float> colours = getNumbers<float>(data, "colour");
            for (std::size_t i = 0; i < colours.size(); i += 4)
                part.mShades.push_back(colours[i]);
            auto vertex = getNumbers<std::uint16_t>(data, "strip");
            auto next = vertex.cbegin();
            for (const std::uint16_t length : getNumbers<std::uint16_t>(data, "strip length"))
            {
                part.mStrips.emplace_back(next, next + length);
                next += length;
            }
            return part;
        }

    private:
        std::vector<SptTest::OracleCase> mFields = SptTest::readOracle("nif-made-up-tree");
    };

    TEST(NifWriter, WritesTheOraclesFile)
    {
        const NifOracle oracle;
        const std::string leafTexture = R"(textures\libspt\leaf.dds)";
        const NifPart trunk = oracle.getPart("Branches", R"(textures\libspt\bark.dds)", "2", "6");
        ASSERT_EQ(trunk.mPositions.size(), 15u);
        NifPart fixed = oracle.getPart("Leaf from one side", leafTexture, "8", "14");
        NifPart turning = oracle.getPart("Turning leaf", leafTexture, "17", "23");
        fixed.mKeepsAlphaAbove = 84;
        turning.mKeepsAlphaAbove = 84;
        const std::vector<SptViewer::NifObject> objects{ trunk, fixed,
            NifBillboard{ .mCentre = oracle.getVectors("15", "translation").at(0), .mPart = turning } };
        EXPECT_EQ(oracle.compareWith(SptViewer::makeNif(objects)), "");
    }

    NifPart makePart(std::size_t vertexCount)
    {
        NifPart part;
        part.mPositions.resize(vertexCount);
        part.mNormals.resize(vertexCount);
        part.mDirectionsOfV.resize(vertexCount);
        part.mDirectionsOfU.resize(vertexCount);
        part.mTextureCoordinates.resize(vertexCount);
        part.mStrips = { { 0, 1, 2 } };
        return part;
    }

    void write(const NifPart& part)
    {
        SptViewer::makeNif(std::vector<SptViewer::NifObject>{ part });
    }

    TEST(NifWriter, RefusesWhatTheFileCannotCount)
    {
        EXPECT_NO_THROW(write(makePart(SptViewer::sNifPartLimit)));
        EXPECT_THROW(write(makePart(SptViewer::sNifPartLimit + 1)), std::length_error);

        NifPart part = makePart(3);
        part.mStrips.front().resize(SptViewer::sNifPartLimit + 1);
        EXPECT_THROW(write(part), std::length_error);
        part.mStrips.assign(2, std::vector<std::uint16_t>(SptViewer::sNifPartLimit));
        EXPECT_THROW(write(part), std::length_error);
        part.mStrips.assign(SptViewer::sNifPartLimit + 1, {});
        EXPECT_THROW(write(part), std::length_error);
    }

    TEST(NifWriter, RefusesListsOfDifferentLengths)
    {
        NifPart part = makePart(3);
        part.mNormals.pop_back();
        EXPECT_THROW(write(part), std::invalid_argument);
        part = makePart(3);
        part.mShades = { 1 };
        EXPECT_THROW(write(part), std::invalid_argument);
    }
}
