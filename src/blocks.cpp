// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "blocks.hpp"

#include "bytereader.hpp"
#include "fields.hpp"
#include "tags.hpp"

#include <spt/readtree.hpp>
#include <spt/treefile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr std::size_t sMaterialSize = 13 * sNumberSize;
        constexpr std::size_t sQuadSize = 8 * sNumberSize;

        Quad readQuad(ByteReader& reader)
        {
            Quad quad;
            for (Vector2& corner : quad)
            {
                corner.mX = reader.readFloat();
                corner.mY = reader.readFloat();
            }
            return quad;
        }

        bool readQuads(ByteReader& reader, std::vector<Quad>& quads)
        {
            quads.clear();
            const std::size_t countOffset = reader.getOffset();
            const std::int32_t count = reader.readInt();
            if (count <= 0)
                return true;
            const auto quadCount = static_cast<std::size_t>(count);
            if (quadCount > reader.getRemaining() / sQuadSize)
                reader.fail(std::format("{} quads don't fit in the rest of the data", count), countOffset);
            quads.reserve(quadCount);
            for (std::size_t i = 0; i < quadCount; ++i)
                quads.push_back(readQuad(reader));
            return true;
        }

        bool readColour(ByteReader& reader, std::array<std::uint8_t, 4>& colour)
        {
            for (std::uint8_t& channel : colour)
                channel = reader.readByte();
            return skip(reader, sNumberSize);
        }

        bool readShare(ByteReader& reader, float& share)
        {
            share = static_cast<float>(reader.readByte()) / 255.f;
            return true;
        }

        LeafCard readLeafCard(ByteReader& reader)
        {
            const BlockScope scope(reader, LeafCardStart);
            LeafCard card;
            readFieldsUntil(reader, LeafCardEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case LeafCardColour:
                        return readColour(reader, card.mColour);
                    case LeafCardGroup:
                        return readInto(reader, card.mGroup);
                    case LeafCardShade:
                        return readInto(reader, card.mShade);
                    case LeafCardNormal:
                        return readInto(reader, card.mNormal);
                    case LeafCardMapEntry:
                        return readInto(reader, card.mMapEntry);
                    case LeafCardWindWeight:
                        return readShare(reader, card.mWindWeight);
                    case LeafCardWindMatrixInput:
                        return readInto(reader, card.mWindMatrixInput);
                    case LeafCardCentre:
                        return readInto(reader, card.mCentre);
                    case UnusedLeafCardFloat:
                        return skip(reader, sNumberSize);
                    default:
                        return false;
                }
            });
            return card;
        }

        LeafCards readLeafLod(ByteReader& reader)
        {
            const BlockScope scope(reader, LeafLodStart);
            LeafCards cards;
            readEntriesUntil(reader, LeafLodEnd, [&](std::int32_t tag) {
                if (tag != LeafCardStart)
                    return false;
                cards.push_back(readLeafCard(reader));
                return true;
            });
            return cards;
        }

        void readLeafLods(ByteReader& reader, TreeFile& tree)
        {
            const BlockScope scope(reader, LeafLodsStart);
            const std::size_t countOffset = reader.getOffset();
            const std::int32_t count = reader.readInt();
            if (count < 0)
                reader.fail("negative number of leaf LODs", countOffset);
            // A LodCountsStart block further on replaces it
            tree.mLod.mLeafLodCount = count;
            std::vector<LeafCards>& lods = tree.mLeafLods.emplace();
            readEntriesUntil(reader, LeafLodsEnd, [&](std::int32_t tag) {
                if (tag != LeafLodStart)
                    return false;
                if (std::cmp_equal(lods.size(), count))
                    reader.fail("more leaf LODs than their count", reader.getOffset() - sNumberSize);
                lods.push_back(readLeafLod(reader));
                return true;
            });
        }

        bool readLeafLighting(ByteReader& reader, LeafLighting& lighting)
        {
            readFieldsUntil(reader, LightingEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case LeafLightingMethod:
                        return readInto(reader, lighting.mMethod);
                    case LeafMaterial:
                        return readInto(reader, lighting.mMaterial);
                    case DarkestLeafLevel:
                        return readInto(reader, lighting.mDarkestLevel);
                    case StaticLeafLightingMethods:
                        return readInto(reader, lighting.mStaticMethods);
                    case UnusedBranchLighting:
                    case UnusedFrondLighting:
                        return skip(reader, sNumberSize);
                    case UnusedBranchMaterial:
                    case UnusedFrondMaterial:
                        return skip(reader, sMaterialSize);
                    default:
                        return false;
                }
            });
            return true;
        }

        bool readLeafMergeThreshold(ByteReader& reader, Lod& lod)
        {
            const float threshold = reader.readFloat();
            lod.mLeafMergeThreshold = threshold == 0 ? 0.1f : threshold;
            return true;
        }

        bool readLodCounts(ByteReader& reader, Lod& lod)
        {
            const BlockScope scope(reader, LodCountsStart);
            readFieldsUntil(reader, LodCountsEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case BranchLodCount:
                        return readInto(reader, lod.mBranchLodCount);
                    case LastBranchLodShare:
                        return readInto(reader, lod.mLastBranchLodShare);
                    case LeafMergeThreshold:
                        return readLeafMergeThreshold(reader, lod);
                    case LeafLodCount:
                        return readInto(reader, lod.mLeafLodCount);
                    case FirstBranchLodShare:
                        return readInto(reader, lod.mFirstBranchLodShare);
                    case BranchRandomness:
                        return readInto(reader, lod.mBranchRandomness);
                    case BigBranchMargin:
                        return readInto(reader, lod.mBigBranchMargin);
                    default:
                        return false;
                }
            });
            return true;
        }

        bool readLod(ByteReader& reader, Lod& lod)
        {
            readFieldsUntil(reader, LodEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case LodChoiceMethod:
                        return readInto(reader, lod.mChoice);
                    case LeafFadeWidth:
                        return readInto(reader, lod.mLeafFadeWidth);
                    case LeafFadeExponent:
                        return readInto(reader, lod.mLeafFadeExponent);
                    case LeafGrowthPerLod:
                        return readInto(reader, lod.mLeafGrowthPerLod);
                    case LodCountsStart:
                        return readLodCounts(reader, lod);
                    default:
                        return false;
                }
            });
            return true;
        }

        bool readBillboardQuads(ByteReader& reader, const ReadSettings& settings, std::vector<Quad>& quads)
        {
            readQuads(reader, quads);
            if (!settings.mFlipTextures)
                return true;
            for (Quad& quad : quads)
                for (Vector2& corner : quad)
                    corner.mY = -corner.mY;
            return true;
        }

        bool readCompositeMap(ByteReader& reader, const ReadSettings& settings, CompositeMap& map)
        {
            readFieldsUntil(reader, CompositeMapEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case LeafQuads:
                        return readQuads(reader, map.mLeafQuads);
                    case BillboardQuads:
                        return readBillboardQuads(reader, settings, map.mBillboardQuads);
                    case FrondQuads:
                        return readQuads(reader, map.mFrondQuads);
                    case CompositeMapTexture:
                        return readInto(reader, map.mTexture);
                    case CompositeMapHasFlatBillboard:
                        return readInto(reader, map.mHasFlatBillboard);
                    case UnusedCompositeMapFlag:
                        return skip(reader, sByteSize);
                    default:
                        return false;
                }
            });
            return true;
        }

        bool readGlobalCompositeMap(ByteReader& reader, CompositeMap& map)
        {
            readFieldsUntil(reader, GlobalCompositeMapEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case GlobalMapTexture:
                        return readInto(reader, map.mTexture);
                    case GlobalMapSelfShadowQuad:
                        map.mSelfShadowQuad = readQuad(reader);
                        return true;
                    case GlobalMapHasFlatBillboard:
                        return readInto(reader, map.mHasFlatBillboard);
                    case UnusedGlobalMapFlag:
                        return skip(reader, sByteSize);
                    default:
                        return false;
                }
            });
            return true;
        }

        bool readWindLevel(ByteReader& reader, std::int32_t& level)
        {
            readFieldsUntil(
                reader, WindEnd, [&](std::int32_t tag) { return tag == WindLevel && readInto(reader, level); });
            return true;
        }

        bool readCollisionObjects(ByteReader& reader, std::vector<CollisionObject>& objects)
        {
            objects.clear();
            readFieldsUntil(reader, CollisionObjectsEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case SphereObject:
                    {
                        CollisionSphere sphere;
                        sphere.mPosition = reader.readVector();
                        sphere.mRadius = reader.readFloat();
                        objects.emplace_back(sphere);
                        return true;
                    }
                    case CapsuleObject:
                    {
                        CollisionCapsule capsule;
                        capsule.mPosition = reader.readVector();
                        capsule.mRadius = reader.readFloat();
                        capsule.mLength = reader.readFloat();
                        objects.emplace_back(capsule);
                        return true;
                    }
                    case BoxObject:
                    {
                        CollisionBox box;
                        box.mPosition = reader.readVector();
                        box.mSize = reader.readVector();
                        objects.emplace_back(box);
                        return true;
                    }
                    default:
                        return false;
                }
            });
            return true;
        }

        FrondTexture readFrondTexture(ByteReader& reader)
        {
            reader.skip(sNumberSize);
            FrondTexture texture;
            readFieldsUntil(reader, FrondTextureEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case FrondTextureName:
                        return readInto(reader, texture.mTexture);
                    case FrondTextureSize:
                        return readInto(reader, texture.mSize);
                    case FrondTextureSizeFactor:
                        return readInto(reader, texture.mSizeFactor);
                    case FrondTextureLowestOffset:
                        return readInto(reader, texture.mLowestOffset);
                    case FrondTextureHighestOffset:
                        return readInto(reader, texture.mHighestOffset);
                    default:
                        return false;
                }
            });
            return texture;
        }

        bool readFrondTextures(ByteReader& reader, std::vector<FrondTexture>& textures)
        {
            const BlockScope scope(reader, FrondTextureListStart);
            const std::size_t count = readListEntryCount(reader, NegativeCount::IsNone);
            textures.clear();
            textures.reserve(count);
            for (std::size_t i = 0; i < count; ++i)
                textures.push_back(readFrondTexture(reader));
            return true;
        }

        bool readFronds(ByteReader& reader, Fronds& fronds)
        {
            readFieldsUntil(reader, FrondsEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case FrondLevel:
                        return readInto(reader, fronds.mLevel);
                    case FrondType:
                        return readInto(reader, fronds.mType);
                    case FrondBladeCount:
                        return readInto(reader, fronds.mBladeCount);
                    case FrondProfileCurve:
                        return readInto(reader, fronds.mProfileCurve);
                    case FrondHalfProfilePoints:
                        return readInto(reader, fronds.mHalfProfilePoints);
                    case FrondsEnabled:
                        return readInto(reader, fronds.mEnabled);
                    case FrondTextureListStart:
                        return readFrondTextures(reader, fronds.mTextures);
                    case FrondLodCount:
                        return readInto(reader, fronds.mLodCount);
                    case FirstFrondLodShare:
                        return readInto(reader, fronds.mFirstLodShare);
                    case LastFrondLodShare:
                        return readInto(reader, fronds.mLastLodShare);
                    case FrondRandomness:
                        return readInto(reader, fronds.mRandomness);
                    case BigFrondMargin:
                        return readInto(reader, fronds.mBigFrondMargin);
                    case FewestFrondRows:
                        return readInto(reader, fronds.mFewestRows);
                    case FewestFrondColumns:
                        return readInto(reader, fronds.mFewestColumns);
                    default:
                        return false;
                }
            });
            return true;
        }

        template <class T>
        void readTagged(ByteReader& reader, std::int32_t tag, T& value)
        {
            expectTag(reader, tag);
            readValue(reader, value);
        }

        void readEntry(ByteReader& reader, TextureControl& control)
        {
            readTagged(reader, RandomTextureOffset, control.mHasRandomOffset);
            readTagged(reader, TextureTwist, control.mTwist);
        }

        void readEntry(ByteReader& reader, Flares& flares)
        {
            readTagged(reader, SectionSpacingExponent, flares.mSectionSpacingExponent);
            readTagged(reader, FlareCount, flares.mCount);
            readTagged(reader, FlareEvenness, flares.mEvenness);
            readTagged(reader, FlareWidth, flares.mWidth);
            readTagged(reader, FlareWidthVariance, flares.mWidthVariance);
            readTagged(reader, FlareExponentAcross, flares.mExponentAcross);
            readTagged(reader, FlareAmplitude, flares.mAmplitude);
            readTagged(reader, FlareAmplitudeVariance, flares.mAmplitudeVariance);
            readTagged(reader, FlareLength, flares.mLength);
            readTagged(reader, FlareLengthVariance, flares.mLengthVariance);
            readTagged(reader, FlareExponentAlong, flares.mExponentAlong);
        }

        template <class Entry>
        bool readEntryPerLevel(
            ByteReader& reader, std::size_t levelCount, std::int32_t endTag, std::vector<Entry>& entries)
        {
            entries.assign(levelCount, {});
            for (Entry& entry : entries)
                readEntry(reader, entry);
            expectTag(reader, endTag);
            return true;
        }

        bool readSelfShadow(ByteReader& reader, SelfShadow& shadow)
        {
            readFieldsUntil(reader, SelfShadowEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case SelfShadowAxisU:
                        return readInto(reader, shadow.mAxisU);
                    case SelfShadowAxisV:
                        return readInto(reader, shadow.mAxisV);
                    case UnusedSelfShadowVector:
                        return skip(reader, sVectorSize);
                    case SelfShadowTexture:
                        return readInto(reader, shadow.mTexture);
                    default:
                        return false;
                }
            });
            return true;
        }

        bool readUserData(ByteReader& reader, std::string& userData)
        {
            // An end tag straight after the block's tag doesn't end it: the games take it for an unknown field
            for (bool isFirst = true;; isFirst = false)
            {
                const std::int32_t tag = reader.readInt();
                if (tag == UserDataEnd && !isFirst)
                    return true;
                if (tag == UserDataText)
                    userData = reader.readString();
            }
        }

        bool readBlock(ByteReader& reader, std::int32_t tag, const ReadSettings& settings, TreeFile& tree)
        {
            const BlockScope scope(reader, tag);
            const std::size_t levelCount = tree.mProperties.mLevels.size();
            switch (tag)
            {
                case LightingStart:
                    return readLeafLighting(reader, tree.mLeafLighting);
                case LodStart:
                    return readLod(reader, tree.mLod);
                case CompositeMapStart:
                    return readCompositeMap(reader, settings, tree.mCompositeMap);
                case WindStart:
                    return readWindLevel(reader, tree.mWindLevel);
                case CollisionObjectsStart:
                    return readCollisionObjects(reader, tree.mCollisionObjects);
                case FrondsStart:
                    return readFronds(reader, tree.mFronds);
                case TextureControlsStart:
                    return readEntryPerLevel(reader, levelCount, TextureControlsEnd, tree.mTextureControls);
                case FlaresStart:
                    return readEntryPerLevel(reader, levelCount, FlaresEnd, tree.mFlares);
                case FlareSeed:
                    return readInto(reader, tree.mFlareSeed);
                case LeafFadeOffset:
                    return readInto(reader, tree.mLeafFadeOffset);
                case SelfShadowStart:
                    if (!tree.mSelfShadow.has_value())
                        tree.mSelfShadow.emplace();
                    return readSelfShadow(reader, *tree.mSelfShadow);
                case UserDataStart:
                    return readUserData(reader, tree.mUserData);
                case GlobalCompositeMapStart:
                    return readGlobalCompositeMap(reader, tree.mCompositeMap);
                case LeafRustleScale:
                    return readInto(reader, tree.mLeafRustleScale);
                case LeafRockScale:
                    return readInto(reader, tree.mLeafRockScale);
                case BranchesAboveWindLevelSway:
                    return readInto(reader, tree.mBranchesAboveWindLevelSway);
                default:
                    return false;
            }
        }
    }

    std::size_t readBlocksAfterHeader(ByteReader& reader, const ReadSettings& settings, TreeFile& tree)
    {
        bool hasCompositeMap = false;
        for (bool isFirst = true; reader.getRemaining() > 0; isFirst = false)
        {
            const std::size_t tagOffset = reader.getOffset();
            const std::int32_t tag = reader.readInt();
            if (isFirst && tag == LeafLodsStart)
            {
                readLeafLods(reader, tree);
                continue;
            }
            hasCompositeMap = hasCompositeMap || tag == CompositeMapStart;
            if (tag == GlobalCompositeMapStart && !hasCompositeMap)
                return tagOffset;
            if (!readBlock(reader, tag, settings, tree))
                return tagOffset;
        }
        return reader.getOffset();
    }
}
