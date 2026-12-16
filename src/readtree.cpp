// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include "bytereader.hpp"
#include "curvetext.hpp"
#include "tags.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr std::string_view sVersion02 = "__IdvSpt_02_";
        constexpr std::size_t sByteSize = 1;
        constexpr std::size_t sNumberSize = 4;
        constexpr std::size_t sVectorSize = 3 * sNumberSize;
        constexpr std::size_t sSmallestFieldSize = sNumberSize + sByteSize;
        constexpr std::size_t sSmallestListEntrySize = sNumberSize + sSmallestFieldSize + sNumberSize;

        std::string describeError(
            std::string_view problem, std::size_t offset, const std::optional<std::int32_t>& blockTag)
        {
            if (blockTag.has_value())
                return std::format("Can't read .spt data: {} (byte {}, block {})", problem, offset, *blockTag);
            return std::format("Can't read .spt data: {} (byte {})", problem, offset);
        }

        // The specification doesn't say yet what the games do with a repeated tag, a negative count, or an
        // empty sequence other than a block, so all of these are errors.
        template <class ReadField>
        void readUntil(ByteReader& reader, std::int32_t endTag, ReadField&& readField)
        {
            std::vector<std::int32_t> seenTags;
            while (true)
            {
                const std::size_t tagOffset = reader.getOffset();
                const std::int32_t tag = reader.readInt();
                if (tag == endTag)
                {
                    if (seenTags.empty())
                        reader.fail("no fields before the end tag", tagOffset);
                    return;
                }
                if (std::ranges::find(seenTags, tag) != seenTags.end())
                    reader.fail(std::format("tag {} is repeated", tag), tagOffset);
                if (!readField(tag))
                    reader.fail(std::format("unknown tag {}", tag), tagOffset);
                seenTags.push_back(tag);
            }
        }

        void expectTag(ByteReader& reader, std::int32_t expected)
        {
            const std::size_t tagOffset = reader.getOffset();
            const std::int32_t tag = reader.readInt();
            if (tag != expected)
                reader.fail(std::format("expected tag {}, found {}", expected, tag), tagOffset);
        }

        std::size_t readListEntryCount(ByteReader& reader)
        {
            const std::size_t countOffset = reader.getOffset();
            const std::int32_t count = reader.readInt();
            if (count < 0)
                reader.fail(std::format("negative count {}", count), countOffset);
            const auto entries = static_cast<std::size_t>(count);
            if (entries > reader.getRemaining() / sSmallestListEntrySize)
                reader.fail(std::format("{} entries don't fit in the rest of the data", count), countOffset);
            return entries;
        }

        void readValue(ByteReader& reader, std::int32_t& value)
        {
            value = reader.readInt();
        }

        void readValue(ByteReader& reader, float& value)
        {
            value = reader.readFloat();
        }

        void readValue(ByteReader& reader, bool& value)
        {
            value = reader.readFlag();
        }

        void readValue(ByteReader& reader, std::string& value)
        {
            value = reader.readString();
        }

        void readValue(ByteReader& reader, Vector3& value)
        {
            value = reader.readVector();
        }

        void readValue(ByteReader& reader, Vector2& value)
        {
            const Vector3 vector = reader.readVector();
            value = { .mX = vector.mX, .mY = vector.mY };
        }

        void readValue(ByteReader& reader, Curve& value)
        {
            value = readCurve(reader);
        }

        template <class T>
        bool readInto(ByteReader& reader, T& field)
        {
            readValue(reader, field);
            return true;
        }

        template <class T>
        bool readInto(ByteReader& reader, std::optional<T>& field)
        {
            return readInto(reader, field.emplace());
        }

        bool skip(ByteReader& reader, std::size_t size)
        {
            reader.skip(size);
            return true;
        }

        Level readLevel(ByteReader& reader)
        {
            expectTag(reader, LevelStart);
            const BlockScope scope(reader, LevelStart);
            Level level;
            readUntil(reader, LevelEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case DisturbanceCurve:
                        return readInto(reader, level.mDisturbanceCurve);
                    case GravityCurve:
                        return readInto(reader, level.mGravityCurve);
                    case FlexibilityCurve:
                        return readInto(reader, level.mFlexibilityCurve);
                    case FlexibilityProfileCurve:
                        return readInto(reader, level.mFlexibilityProfileCurve);
                    case LengthCurve:
                        return readInto(reader, level.mLengthCurve);
                    case RadiusCurve:
                        return readInto(reader, level.mRadiusCurve);
                    case RadiusProfileCurve:
                        return readInto(reader, level.mRadiusProfileCurve);
                    case StartAngleCurve:
                        return readInto(reader, level.mStartAngleCurve);
                    case GravityProfileCurve:
                        return readInto(reader, level.mGravityProfileCurve);
                    case SegmentsAround:
                        return readInto(reader, level.mSegmentsAround);
                    case SegmentsAlong:
                        return readInto(reader, level.mSegmentsAlong);
                    case FirstChildPosition:
                        return readInto(reader, level.mFirstChildPosition);
                    case LastChildPosition:
                        return readInto(reader, level.mLastChildPosition);
                    case ChildrenPerLength:
                        return readInto(reader, level.mChildrenPerLength);
                    case TilingAround:
                        return readInto(reader, level.mTilingAround);
                    case TilingAlong:
                        return readInto(reader, level.mTilingAlong);
                    case TilingAroundIsAbsolute:
                        return readInto(reader, level.mTilingAroundIsAbsolute);
                    case TilingAlongIsAbsolute:
                        return readInto(reader, level.mTilingAlongIsAbsolute);
                    default:
                        return false;
                }
            });
            return level;
        }

        std::vector<Level> readLevels(ByteReader& reader)
        {
            const BlockScope scope(reader, LevelListStart);
            const std::size_t count = readListEntryCount(reader);
            std::vector<Level> levels;
            levels.reserve(count);
            for (std::size_t i = 0; i < count; ++i)
                levels.push_back(readLevel(reader));
            expectTag(reader, LevelListEnd);
            return levels;
        }

        TreeProperties readTreeProperties(ByteReader& reader)
        {
            const BlockScope scope(reader, TreePropertiesStart);
            TreeProperties properties;
            readUntil(reader, TreePropertiesEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case BranchTexture:
                        return readInto(reader, properties.mBranchTexture);
                    case FarLodDistance:
                        return readInto(reader, properties.mFarLodDistance);
                    case NearLodDistance:
                        return readInto(reader, properties.mNearLodDistance);
                    case Seed:
                        return readInto(reader, properties.mSeed);
                    case Size:
                        return readInto(reader, properties.mSize);
                    case SizeVariance:
                        return readInto(reader, properties.mSizeVariance);
                    case LevelListStart:
                        properties.mLevels = readLevels(reader);
                        return true;
                    case UnusedTreeByte:
                        return skip(reader, sByteSize);
                    case UnusedTreeInt:
                        return skip(reader, sNumberSize);
                    default:
                        return false;
                }
            });
            return properties;
        }

        LeafMap readLeafMap(ByteReader& reader)
        {
            reader.skip(sNumberSize);
            LeafMap map;
            readUntil(reader, LeafMapEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case LeafMapIsBlossom:
                        return readInto(reader, map.mIsBlossom);
                    case LeafMapColour:
                        return readInto(reader, map.mColour);
                    case LeafMapColourVariance:
                        return readInto(reader, map.mColourVariance);
                    case LeafMapTexture:
                        return readInto(reader, map.mTexture);
                    case LeafMapOrigin:
                        return readInto(reader, map.mOrigin);
                    case LeafMapSize:
                        return readInto(reader, map.mSize);
                    case UnusedLeafMapVector:
                        return skip(reader, sVectorSize);
                    case UnusedLeafMapFloat:
                        return skip(reader, sNumberSize);
                    default:
                        return false;
                }
            });
            return map;
        }

        std::vector<LeafMap> readLeafMaps(ByteReader& reader)
        {
            const BlockScope scope(reader, LeafMapListStart);
            reader.skip(sNumberSize);
            const std::size_t count = readListEntryCount(reader);
            std::vector<LeafMap> maps;
            maps.reserve(count);
            for (std::size_t i = 0; i < count; ++i)
                maps.push_back(readLeafMap(reader));
            reader.skip(sNumberSize);
            return maps;
        }

        LeafData readLeafData(ByteReader& reader)
        {
            const BlockScope scope(reader, LeafDataStart);
            LeafData leaves;
            readUntil(reader, LeafDataEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case BlossomStart:
                        return readInto(reader, leaves.mBlossomStart);
                    case OrientationLevelsUp:
                        return readInto(reader, leaves.mOrientationLevelsUp);
                    case BlossomShare:
                        return readInto(reader, leaves.mBlossomShare);
                    case CollisionReach:
                        return readInto(reader, leaves.mCollisionReach);
                    case CollisionTest:
                        return readInto(reader, leaves.mCollisionTest);
                    case ShadeByDepth:
                        return readInto(reader, leaves.mShadeByDepth);
                    case ShadingAmount:
                        return readInto(reader, leaves.mShadingAmount);
                    case LeafMapListStart:
                        leaves.mMaps = readLeafMaps(reader);
                        return true;
                    case UnusedLeafByte1:
                    case UnusedLeafByte2:
                        return skip(reader, sByteSize);
                    case UnusedLeafFloat1:
                    case UnusedLeafFloat2:
                        return skip(reader, sNumberSize);
                    default:
                        return false;
                }
            });
            return leaves;
        }

        GeneralWind readGeneralWind(ByteReader& reader)
        {
            const BlockScope scope(reader, GeneralWindStart);
            GeneralWind wind;
            readUntil(reader, GeneralWindEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case WindSettings:
                        return readInto(reader, wind.mSettings);
                    case WindStrength:
                        return readInto(reader, wind.mStrength);
                    case UnusedWindVector1:
                    case UnusedWindVector2:
                    case UnusedWindVector3:
                    case UnusedWindVector4:
                        return skip(reader, sVectorSize);
                    case UnusedWindByte:
                        return skip(reader, sByteSize);
                    default:
                        return false;
                }
            });
            return wind;
        }

        void readVersion(ByteReader& reader)
        {
            expectTag(reader, FileStart);
            const std::size_t versionOffset = reader.getOffset();
            if (reader.readString() != sVersion02)
                reader.fail("unsupported file version", versionOffset);
        }
    }

    ReadError::ReadError(std::string_view problem, std::size_t offset, std::optional<std::int32_t> blockTag)
        : std::runtime_error(describeError(problem, offset, blockTag))
        , mOffset(offset)
        , mBlockTag(blockTag)
    {
    }

    TreeFile readTree(std::span<const std::byte> data)
    {
        ByteReader reader(data);
        readVersion(reader);

        TreeFile tree;
        readUntil(reader, HeaderEnd, [&](std::int32_t tag) {
            switch (tag)
            {
                case TreePropertiesStart:
                    tree.mProperties = readTreeProperties(reader);
                    return true;
                case LeafDataStart:
                    tree.mLeaves = readLeafData(reader);
                    return true;
                case GeneralWindStart:
                    tree.mWind = readGeneralWind(reader);
                    return true;
                default:
                    return false;
            }
        });
        tree.mBytesRead = reader.getOffset();
        return tree;
    }
}
