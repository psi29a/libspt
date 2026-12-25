// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "meshtext.hpp"

#include "loadedtree.hpp"

#include <spt/game.hpp>
#include <spt/games/leafmesh.hpp>
#include <spt/tree.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace SptViewer
{
    namespace
    {
        class LineWriter
        {
        public:
            explicit LineWriter(std::string& text, std::string_view word)
                : mText(text)
            {
                mText.append(word);
            }

            LineWriter(const LineWriter&) = delete;
            LineWriter& operator=(const LineWriter&) = delete;

            ~LineWriter() { mText.push_back('\n'); }

            template <class Number>
            LineWriter& add(Number number)
            {
                std::array<char, 64> digits{};
                const std::to_chars_result result = std::to_chars(digits.data(), digits.data() + digits.size(), number);
                mText.push_back(' ');
                mText.append(digits.data(), result.ptr);
                return *this;
            }

            LineWriter& add(const Spt::Vector2& vector) { return add(vector.mX).add(vector.mY); }
            LineWriter& add(const Spt::Vector3& vector) { return add(vector.mX).add(vector.mY).add(vector.mZ); }

            LineWriter& add(const Spt::Colour& colour)
            {
                for (std::size_t i = 0; i < 3; ++i)
                    add(static_cast<int>(colour.at(i)));
                return *this;
            }

        private:
            std::string& mText;
        };

        void addGeometry(std::string& text, std::string_view name, const Spt::Geometry& geometry)
        {
            LineWriter(text, name).add(geometry.mPositions.size()).add(geometry.mLodStrips.size());
            for (std::size_t i = 0; i < geometry.mPositions.size(); ++i)
                LineWriter(text, "v")
                    .add(geometry.mPositions[i])
                    .add(geometry.mNormals[i])
                    .add(geometry.mBinormals[i])
                    .add(geometry.mTangents[i])
                    .add(geometry.mTextureCoordinates[i])
                    .add(geometry.mColours[i])
                    .add(geometry.mWindWeights[i])
                    .add(geometry.mWindMatrixInputs[i]);
            for (const Spt::TriangleStrip& strip : geometry.mLodStrips)
            {
                LineWriter line(text, "strip");
                line.add(strip.size());
                for (const std::uint32_t vertex : strip)
                    line.add(vertex);
            }
        }
    }

    std::string makeMeshText(const LoadedTree& loaded)
    {
        const Spt::Tree& tree = loaded.mTree;
        std::string text = "sptmesh 1\n";
        text.append(loaded.mGame == Spt::Game::Oblivion ? "game oblivion\n" : "game fallout3\n");
        LineWriter(text, "seed").add(tree.mSeed);
        LineWriter(text, "size").add(tree.mSize);
        LineWriter(text, "bounds").add(tree.mBounds.mMinimum).add(tree.mBounds.mMaximum).add(tree.mBounds.mRadius);
        addGeometry(text, "branches", tree.mBranches);
        addGeometry(text, "fronds", tree.mFronds);
        LineWriter(text, "leaves")
            .add(tree.mLeafLods.size())
            .add(tree.mLeafTextureCoordinatesByMapEntry.size())
            .add(Spt::turnsLeafTextureOver(loaded.mFile) ? 1 : 0);
        for (const Spt::Quad& quad : tree.mLeafTextureCoordinatesByMapEntry)
        {
            LineWriter line(text, "uv");
            for (const Spt::Vector2& corner : quad)
                line.add(corner);
        }
        for (const Spt::LeafLod& lod : tree.mLeafLods)
        {
            LineWriter(text, "leaflod").add(lod.mLeaves.size()).add(lod.mCornersByMapEntry.size()).add(lod.mSizeFactor);
            for (const Spt::Quad& quad : lod.mCornersByMapEntry)
            {
                LineWriter line(text, "card");
                for (const Spt::Vector2& corner : quad)
                    line.add(corner);
            }
            for (const Spt::Leaf& leaf : lod.mLeaves)
                LineWriter(text, "leaf")
                    .add(leaf.mCentre)
                    .add(leaf.mNormal)
                    .add(leaf.mColour)
                    .add(leaf.mMapEntry)
                    .add(leaf.mGroup)
                    .add(leaf.mWindWeight)
                    .add(leaf.mWindMatrixInput);
        }
        return text;
    }
}
