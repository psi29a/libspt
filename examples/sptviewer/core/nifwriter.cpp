// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "nifwriter.hpp"

#include <spt/treefile.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace SptViewer
{
    namespace
    {
        constexpr std::int32_t sNoBlock = -1;

        class Bytes
        {
        public:
            template <std::integral Number>
            void add(Number number)
            {
                const auto bits = std::uint64_t{ static_cast<std::make_unsigned_t<Number>>(number) };
                for (std::size_t i = 0; i < sizeof(Number); ++i)
                    mBytes.push_back(static_cast<std::byte>(bits >> (8 * i)));
            }

            void add(float number) { add(std::bit_cast<std::uint32_t>(number)); }

            void add(const Spt::Vector2& vector)
            {
                add(vector.mX);
                add(vector.mY);
            }

            void add(const Spt::Vector3& vector)
            {
                add(vector.mX);
                add(vector.mY);
                add(vector.mZ);
            }

            template <class Value>
            void addAll(const std::vector<Value>& values)
            {
                for (const Value& value : values)
                    add(value);
            }

            void addCharacters(std::string_view text)
            {
                for (const char character : text)
                    add(character);
            }

            void addText(std::string_view text)
            {
                addCount32(text.size());
                addCharacters(text);
            }

            void addCount16(std::size_t count) { add(static_cast<std::uint16_t>(count)); }
            void addCount32(std::size_t count) { add(static_cast<std::uint32_t>(count)); }
            void addFlag(bool isSet) { add(static_cast<std::uint8_t>(isSet)); }
            void append(const Bytes& other) { mBytes.insert(mBytes.end(), other.mBytes.begin(), other.mBytes.end()); }

            std::vector<std::byte> take() && { return std::move(mBytes); }

        private:
            std::vector<std::byte> mBytes;
        };

        double getSquaredLength(const Spt::Vector3& vector)
        {
            const double x = vector.mX;
            const double y = vector.mY;
            const double z = vector.mZ;
            return x * x + y * y + z * z;
        }

        void check(const NifPart& part)
        {
            const std::size_t vertexCount = part.mPositions.size();
            if (vertexCount > sNifPartLimit || part.mStrips.size() > sNifPartLimit)
                throw std::length_error("a part of a NIF is too large");
            for (const std::size_t count : { part.mNormals.size(), part.mDirectionsOfV.size(),
                     part.mDirectionsOfU.size(), part.mTextureCoordinates.size() })
                if (count != vertexCount)
                    throw std::invalid_argument("a part of a NIF has lists of different lengths");
            if (!part.mShades.empty() && part.mShades.size() != vertexCount)
                throw std::invalid_argument("a part of a NIF has lists of different lengths");
        }

        std::size_t countTriangles(const NifPart& part)
        {
            constexpr std::size_t verticesBeforeTheFirst = 2;
            std::size_t count = 0;
            for (const std::vector<std::uint16_t>& strip : part.mStrips)
            {
                if (strip.size() > sNifPartLimit)
                    throw std::length_error("a strip of a NIF is too long");
                count += std::max(strip.size(), verticesBeforeTheFirst) - verticesBeforeTheFirst;
            }
            if (count > sNifPartLimit)
                throw std::length_error("a part of a NIF is too large");
            return count;
        }

        class Blocks
        {
        public:
            explicit Blocks(std::span<const NifObject> objects)
            {
                begin("NiNode");
                addSceneObject("Scene Root", {}, {}, sNoBlock);
                mBytes.addCount32(objects.size());
                std::int32_t block = 1;
                for (const NifObject& object : objects)
                {
                    mBytes.add(block);
                    block += countBlocks(object);
                }
                addNoEffects();
                for (const NifObject& object : objects)
                    std::visit([this](const auto& shown) { addObject(shown); }, object);
            }

            std::vector<std::byte> makeFile() &&
            {
                constexpr std::uint32_t version = 0x14000004; // 20.0.0.4
                constexpr std::uint8_t littleEndian = 1;
                constexpr std::uint32_t userVersion = 11;
                constexpr std::uint32_t secondUserVersion = 11;
                Bytes file;
                file.addCharacters("Gamebryo File Format, Version 20.0.0.4\n");
                file.add(version);
                file.add(littleEndian);
                file.add(userVersion);
                file.addCount32(mKindOfBlock.size());
                file.add(secondUserVersion);
                constexpr int emptyTexts = 3; // the author and two scripts
                for (int i = 0; i < emptyTexts; ++i)
                {
                    file.add(std::uint8_t{ 1 });
                    file.add('\0');
                }
                file.addCount16(mKinds.size());
                for (const std::string_view kind : mKinds)
                    file.addText(kind);
                file.addAll(mKindOfBlock);
                file.addCount32(0); // groups
                file.append(mBytes);
                constexpr std::int32_t root = 0;
                file.addCount32(1);
                file.add(root);
                return std::move(file).take();
            }

        private:
            static std::int32_t countBlocks(const NifPart& part) { return part.mKeepsAlphaAbove.has_value() ? 8 : 6; }
            static std::int32_t countBlocks(const NifBillboard& billboard) { return 1 + countBlocks(billboard.mPart); }
            static std::int32_t countBlocks(const NifObject& object)
            {
                return std::visit([](const auto& shown) { return countBlocks(shown); }, object);
            }

            std::int32_t getNextBlock() const { return static_cast<std::int32_t>(mKindOfBlock.size()); }

            void begin(std::string_view kind)
            {
                const auto known = std::ranges::find(mKinds, kind);
                mKindOfBlock.push_back(static_cast<std::uint16_t>(known - mKinds.begin()));
                if (known == mKinds.end())
                    mKinds.push_back(kind);
            }

            void addNamedObject(std::string_view name, std::int32_t extraData = sNoBlock)
            {
                mBytes.addText(name);
                mBytes.addCount32(extraData == sNoBlock ? 0 : 1);
                if (extraData != sNoBlock)
                    mBytes.add(extraData);
                mBytes.add(sNoBlock); // controller
            }

            void addSceneObject(std::string_view name, const Spt::Vector3& translation,
                const std::vector<std::int32_t>& properties, std::int32_t extraData)
            {
                constexpr std::uint16_t flags = 16;
                addNamedObject(name, extraData);
                mBytes.add(flags);
                mBytes.add(translation);
                mBytes.add(Spt::Vector3{ .mX = 1, .mY = 0, .mZ = 0 });
                mBytes.add(Spt::Vector3{ .mX = 0, .mY = 1, .mZ = 0 });
                mBytes.add(Spt::Vector3{ .mX = 0, .mY = 0, .mZ = 1 });
                mBytes.add(1.f); // scale
                mBytes.addCount32(properties.size());
                mBytes.addAll(properties);
                mBytes.add(sNoBlock); // collision
            }

            void addNoEffects() { mBytes.addCount32(0); }

            void addObject(const NifBillboard& billboard)
            {
                constexpr std::uint16_t uprightAndParallelToTheScreen = 2;
                begin("NiBillboardNode");
                addSceneObject(billboard.mPart.mName + " billboard", billboard.mCentre, {}, sNoBlock);
                mBytes.addCount32(1);
                mBytes.add(getNextBlock());
                addNoEffects();
                mBytes.add(uprightAndParallelToTheScreen);
                addObject(billboard.mPart);
            }

            void addObject(const NifPart& part)
            {
                check(part);
                begin("NiTriStrips");
                const std::int32_t tangents = getNextBlock();
                const std::int32_t material = tangents + 1;
                const std::int32_t texturing = material + 1;
                const std::int32_t texture = texturing + 1;
                std::vector<std::int32_t> properties{ material, texturing };
                std::int32_t data = texture + 1;
                if (part.mKeepsAlphaAbove.has_value())
                {
                    properties.push_back(data++);
                    properties.push_back(data++);
                }
                addSceneObject(part.mName, {}, properties, tangents);
                mBytes.add(data);
                mBytes.add(sNoBlock); // skin
                mBytes.addFlag(false); // shader

                addTangents(part);
                addMaterial();
                addTexturing(texture);
                addTexture(part.mTexture);
                if (part.mKeepsAlphaAbove.has_value())
                {
                    addAlphaTest(*part.mKeepsAlphaAbove);
                    addBothSides();
                }
                addData(part);
            }

            void addTangents(const NifPart& part)
            {
                constexpr std::size_t bytesPerVertex = 2 * sizeof(Spt::Vector3);
                begin("NiBinaryExtraData");
                mBytes.addText("Tangent space (binormal & tangent vectors)");
                mBytes.addCount32(part.mPositions.size() * bytesPerVertex);
                mBytes.addAll(part.mDirectionsOfV);
                mBytes.addAll(part.mDirectionsOfU);
            }

            void addMaterial()
            {
                constexpr Spt::Vector3 white{ .mX = 1, .mY = 1, .mZ = 1 };
                constexpr Spt::Vector3 black{ .mX = 0, .mY = 0, .mZ = 0 };
                constexpr float glossiness = 10;
                constexpr float opaque = 1;
                begin("NiMaterialProperty");
                addNamedObject("Material"); // Oblivion can crash on one without a name
                mBytes.add(white); // ambient
                mBytes.add(white); // diffuse
                mBytes.add(black); // specular
                mBytes.add(black); // emissive
                mBytes.add(glossiness);
                mBytes.add(opaque);
            }

            void addTexturing(std::int32_t texture)
            {
                constexpr std::uint32_t modulate = 2;
                constexpr std::uint32_t textureCount = 7;
                constexpr std::uint32_t wrapBothWays = 3;
                constexpr std::uint32_t trilinear = 2;
                begin("NiTexturingProperty");
                addNamedObject("");
                mBytes.add(modulate);
                mBytes.add(textureCount);
                mBytes.addFlag(true);
                mBytes.add(texture);
                mBytes.add(wrapBothWays);
                mBytes.add(trilinear);
                mBytes.addCount32(0); // the set of texture coordinates
                mBytes.addFlag(false); // transform
                for (std::uint32_t i = 1; i < textureCount; ++i)
                    mBytes.addFlag(false);
                mBytes.addCount32(0); // shader textures
            }

            void addTexture(std::string_view path)
            {
                constexpr std::uint32_t defaultPixelLayout = 6;
                constexpr std::uint32_t useMipmaps = 1;
                constexpr std::uint32_t defaultAlphaFormat = 3;
                begin("NiSourceTexture");
                addNamedObject("");
                mBytes.addFlag(true); // a file of its own
                mBytes.addText(path);
                mBytes.add(sNoBlock); // pixels
                mBytes.add(defaultPixelLayout);
                mBytes.add(useMipmaps);
                mBytes.add(defaultAlphaFormat);
                mBytes.addFlag(true); // static
                mBytes.addFlag(true); // direct rendering
            }

            void addAlphaTest(std::uint8_t keepsAlphaAbove)
            {
                constexpr std::uint16_t testsForGreaterWithoutBlending = 4844;
                begin("NiAlphaProperty");
                addNamedObject("");
                mBytes.add(testsForGreaterWithoutBlending);
                mBytes.add(keepsAlphaAbove);
            }

            void addBothSides()
            {
                constexpr std::uint32_t greater = 4;
                constexpr std::uint32_t allBits = std::numeric_limits<std::uint32_t>::max();
                constexpr std::uint32_t keep = 0;
                constexpr std::uint32_t increment = 3;
                constexpr std::uint32_t both = 3;
                begin("NiStencilProperty");
                addNamedObject("");
                mBytes.addFlag(false); // the test itself
                mBytes.add(greater);
                mBytes.addCount32(0); // reference
                mBytes.add(allBits);
                mBytes.add(keep); // when the test fails
                mBytes.add(keep); // when the depth test fails
                mBytes.add(increment);
                mBytes.add(both);
            }

            void addBoundingSphere(const std::vector<Spt::Vector3>& positions)
            {
                Spt::Vector3 middle;
                double squaredRadius = 0;
                if (!positions.empty())
                {
                    Spt::Vector3 lowest = positions.front();
                    Spt::Vector3 highest = positions.front();
                    for (const Spt::Vector3& position : positions)
                        for (float Spt::Vector3::* const axis :
                            { &Spt::Vector3::mX, &Spt::Vector3::mY, &Spt::Vector3::mZ })
                        {
                            lowest.*axis = std::min(lowest.*axis, position.*axis);
                            highest.*axis = std::max(highest.*axis, position.*axis);
                        }
                    middle = (lowest + highest) * 0.5f;
                    for (const Spt::Vector3& position : positions)
                        squaredRadius = std::max(squaredRadius, getSquaredLength(position - middle));
                }
                mBytes.add(middle);
                mBytes.add(static_cast<float>(std::sqrt(squaredRadius)));
            }

            void addData(const NifPart& part)
            {
                constexpr std::uint16_t oneSetOfTextureCoordinates = 1;
                constexpr float opaque = 1;
                begin("NiTriStripsData");
                mBytes.addCount32(0); // group
                mBytes.addCount16(part.mPositions.size());
                mBytes.add(std::uint8_t{ 0 }); // flags for keeping
                mBytes.add(std::uint8_t{ 0 }); // flags for compressing
                mBytes.addFlag(true);
                mBytes.addAll(part.mPositions);
                mBytes.add(oneSetOfTextureCoordinates);
                mBytes.addFlag(true);
                mBytes.addAll(part.mNormals);
                addBoundingSphere(part.mPositions);
                mBytes.addFlag(!part.mShades.empty());
                for (const float shade : part.mShades)
                {
                    mBytes.add(Spt::Vector3{ .mX = shade, .mY = shade, .mZ = shade });
                    mBytes.add(opaque);
                }
                mBytes.addAll(part.mTextureCoordinates);
                mBytes.add(std::uint16_t{ 0 }); // consistency
                mBytes.add(sNoBlock); // additional data
                mBytes.addCount16(countTriangles(part));
                mBytes.addCount16(part.mStrips.size());
                for (const std::vector<std::uint16_t>& strip : part.mStrips)
                    mBytes.addCount16(strip.size());
                mBytes.addFlag(true);
                for (const std::vector<std::uint16_t>& strip : part.mStrips)
                    mBytes.addAll(strip);
            }

            Bytes mBytes;
            std::vector<std::string_view> mKinds;
            std::vector<std::uint16_t> mKindOfBlock;
        };
    }

    std::vector<std::byte> makeNif(std::span<const NifObject> objects)
    {
        return Blocks(objects).makeFile();
    }
}
