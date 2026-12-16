// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include "bytereader.hpp"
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

        Vector2 readVectorXY(ByteReader& reader)
        {
            const Vector3 value = reader.readVector();
            return { .mX = value.mX, .mY = value.mY };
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
                        level.mDisturbanceCurve = reader.readString();
                        return true;
                    case GravityCurve:
                        level.mGravityCurve = reader.readString();
                        return true;
                    case FlexibilityCurve:
                        level.mFlexibilityCurve = reader.readString();
                        return true;
                    case FlexibilityProfileCurve:
                        level.mFlexibilityProfileCurve = reader.readString();
                        return true;
                    case LengthCurve:
                        level.mLengthCurve = reader.readString();
                        return true;
                    case RadiusCurve:
                        level.mRadiusCurve = reader.readString();
                        return true;
                    case RadiusProfileCurve:
                        level.mRadiusProfileCurve = reader.readString();
                        return true;
                    case StartAngleCurve:
                        level.mStartAngleCurve = reader.readString();
                        return true;
                    case GravityProfileCurve:
                        level.mGravityProfileCurve = reader.readString();
                        return true;
                    case SegmentsAround:
                        level.mSegmentsAround = reader.readInt();
                        return true;
                    case SegmentsAlong:
                        level.mSegmentsAlong = reader.readInt();
                        return true;
                    case FirstChildPosition:
                        level.mFirstChildPosition = reader.readFloat();
                        return true;
                    case LastChildPosition:
                        level.mLastChildPosition = reader.readFloat();
                        return true;
                    case ChildrenPerLength:
                        level.mChildrenPerLength = reader.readFloat();
                        return true;
                    case TilingAround:
                        level.mTilingAround = reader.readFloat();
                        return true;
                    case TilingAlong:
                        level.mTilingAlong = reader.readFloat();
                        return true;
                    case TilingAroundIsAbsolute:
                        level.mTilingAroundIsAbsolute = reader.readFlag();
                        return true;
                    case TilingAlongIsAbsolute:
                        level.mTilingAlongIsAbsolute = reader.readFlag();
                        return true;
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
                        properties.mBranchTexture = reader.readString();
                        return true;
                    case FarLodDistance:
                        properties.mFarLodDistance = reader.readFloat();
                        return true;
                    case NearLodDistance:
                        properties.mNearLodDistance = reader.readFloat();
                        return true;
                    case Seed:
                        properties.mSeed = reader.readInt();
                        return true;
                    case Size:
                        properties.mSize = reader.readFloat();
                        return true;
                    case SizeVariance:
                        properties.mSizeVariance = reader.readFloat();
                        return true;
                    case LevelListStart:
                        properties.mLevels = readLevels(reader);
                        return true;
                    case UnusedTreeByte:
                        reader.skip(sByteSize);
                        return true;
                    case UnusedTreeInt:
                        reader.skip(sNumberSize);
                        return true;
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
                        map.mIsBlossom = reader.readFlag();
                        return true;
                    case LeafMapColour:
                        map.mColour = reader.readVector();
                        return true;
                    case LeafMapColourVariance:
                        map.mColourVariance = reader.readFloat();
                        return true;
                    case LeafMapTexture:
                        map.mTexture = reader.readString();
                        return true;
                    case LeafMapOrigin:
                        map.mOrigin = readVectorXY(reader);
                        return true;
                    case LeafMapSize:
                        map.mSize = readVectorXY(reader);
                        return true;
                    case UnusedLeafMapVector:
                        reader.skip(sVectorSize);
                        return true;
                    case UnusedLeafMapFloat:
                        reader.skip(sNumberSize);
                        return true;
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
                        leaves.mBlossomStart = reader.readFloat();
                        return true;
                    case OrientationLevelsUp:
                        leaves.mOrientationLevelsUp = reader.readInt();
                        return true;
                    case BlossomShare:
                        leaves.mBlossomShare = reader.readFloat();
                        return true;
                    case CollisionReach:
                        leaves.mCollisionReach = reader.readFloat();
                        return true;
                    case CollisionTest:
                        leaves.mCollisionTest = reader.readInt();
                        return true;
                    case ShadeByDepth:
                        leaves.mShadeByDepth = reader.readFlag();
                        return true;
                    case ShadingAmount:
                        leaves.mShadingAmount = reader.readFloat();
                        return true;
                    case LeafMapListStart:
                        leaves.mMaps = readLeafMaps(reader);
                        return true;
                    case UnusedLeafByte1:
                    case UnusedLeafByte2:
                        reader.skip(sByteSize);
                        return true;
                    case UnusedLeafFloat1:
                    case UnusedLeafFloat2:
                        reader.skip(sNumberSize);
                        return true;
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
                        wind.mSettings = readVectorXY(reader);
                        return true;
                    case WindStrength:
                        wind.mStrength = reader.readFloat();
                        return true;
                    case UnusedWindVector1:
                    case UnusedWindVector2:
                    case UnusedWindVector3:
                    case UnusedWindVector4:
                        reader.skip(sVectorSize);
                        return true;
                    case UnusedWindByte:
                        reader.skip(sByteSize);
                        return true;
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
