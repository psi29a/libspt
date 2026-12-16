// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "header.hpp"

#include "bytereader.hpp"
#include "fields.hpp"
#include "tags.hpp"

#include <spt/treefile.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Spt
{
    namespace
    {
        Level readLevel(ByteReader& reader)
        {
            expectTag(reader, LevelStart);
            const BlockScope scope(reader, LevelStart);
            Level level;
            readFieldsUntil(reader, LevelEnd, [&](std::int32_t tag) {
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
            readFieldsUntil(reader, TreePropertiesEnd, [&](std::int32_t tag) {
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
            readFieldsUntil(reader, LeafMapEnd, [&](std::int32_t tag) {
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
            readFieldsUntil(reader, LeafDataEnd, [&](std::int32_t tag) {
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
            readFieldsUntil(reader, GeneralWindEnd, [&](std::int32_t tag) {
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
    }

    void readHeader(ByteReader& reader, TreeFile& tree)
    {
        readFieldsUntil(reader, HeaderEnd, [&](std::int32_t tag) {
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
    }
}
