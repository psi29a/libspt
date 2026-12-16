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
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Spt
{
    namespace
    {
        constexpr std::size_t sMaterialSize = 13 * sNumberSize;
        constexpr std::size_t sQuadSize = 8 * sNumberSize;

        bool skipString(ByteReader& reader)
        {
            reader.readString();
            return true;
        }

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

        std::vector<Quad> readQuads(ByteReader& reader)
        {
            const std::size_t countOffset = reader.getOffset();
            const std::int32_t count = reader.readInt();
            if (count <= 0)
                return {};
            const auto quadCount = static_cast<std::size_t>(count);
            if (quadCount > reader.getRemaining() / sQuadSize)
                reader.fail(std::format("{} quads don't fit in the rest of the data", count), countOffset);
            std::vector<Quad> quads;
            quads.reserve(quadCount);
            for (std::size_t i = 0; i < quadCount; ++i)
                quads.push_back(readQuad(reader));
            return quads;
        }

        bool readColour(ByteReader& reader, std::optional<std::array<std::uint8_t, 4>>& colour)
        {
            for (std::uint8_t& channel : colour.emplace())
                channel = reader.readByte();
            return skip(reader, sNumberSize);
        }

        bool readShare(ByteReader& reader, std::optional<float>& share)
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

        std::vector<LeafCard> readLeafLod(ByteReader& reader)
        {
            const BlockScope scope(reader, LeafLodStart);
            std::vector<LeafCard> cards;
            readEntriesUntil(reader, LeafLodEnd, [&](std::int32_t tag, std::size_t) {
                if (tag != LeafCardStart)
                    return false;
                cards.push_back(readLeafCard(reader));
                return true;
            });
            return cards;
        }

        LeafLods readLeafLods(ByteReader& reader)
        {
            LeafLods lods;
            const std::size_t countOffset = reader.getOffset();
            lods.mCount = reader.readInt();
            if (lods.mCount < 0)
                reader.fail("negative number of leaf LODs", countOffset);
            readEntriesUntil(reader, LeafLodsEnd, [&](std::int32_t tag, std::size_t tagOffset) {
                if (tag != LeafLodStart)
                    return false;
                if (std::cmp_equal(lods.mLods.size(), lods.mCount))
                    reader.fail("more leaf LODs than their count", tagOffset);
                lods.mLods.push_back(readLeafLod(reader));
                return true;
            });
            return lods;
        }

        LeafLighting readLeafLighting(ByteReader& reader)
        {
            LeafLighting lighting;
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
            return lighting;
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

        Lod readLod(ByteReader& reader)
        {
            Lod lod;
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
            return lod;
        }

        CompositeMap readCompositeMap(ByteReader& reader, const ReadSettings& settings)
        {
            CompositeMap map;
            readFieldsUntil(reader, CompositeMapEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case LeafQuads:
                        map.mLeafQuads = readQuads(reader);
                        return true;
                    case BillboardQuads:
                        map.mBillboardQuads = readQuads(reader);
                        return true;
                    case UnusedQuads:
                        readQuads(reader);
                        return true;
                    case UnusedCompositeMapString:
                        return skipString(reader);
                    case UnusedCompositeMapFlag1:
                    case UnusedCompositeMapFlag2:
                        return skip(reader, sByteSize);
                    default:
                        return false;
                }
            });
            if (settings.mFlipBillboardTextures)
            {
                for (Quad& quad : map.mBillboardQuads)
                    for (Vector2& corner : quad)
                        corner.mY = -corner.mY;
            }
            return map;
        }

        std::int32_t readWindLevel(ByteReader& reader)
        {
            std::int32_t level = 0;
            readFieldsUntil(
                reader, WindEnd, [&](std::int32_t tag) { return tag == WindLevel && readInto(reader, level); });
            return level;
        }

        std::vector<CollisionObject> readCollisionObjects(ByteReader& reader)
        {
            std::vector<CollisionObject> objects;
            readEntriesUntil(reader, CollisionObjectsEnd, [&](std::int32_t tag, std::size_t) {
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
            return objects;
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
            const std::size_t count = readListEntryCount(reader);
            textures.reserve(count);
            for (std::size_t i = 0; i < count; ++i)
                textures.push_back(readFrondTexture(reader));
            return true;
        }

        Fronds readFronds(ByteReader& reader)
        {
            Fronds fronds;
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
            return fronds;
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
        std::vector<Entry> readEntryPerLevel(ByteReader& reader, const TreeFile& tree, std::int32_t endTag)
        {
            const std::size_t levelCount = tree.mProperties.has_value() ? tree.mProperties->mLevels.size() : 0;
            if (levelCount == 0)
                reader.fail("the tree has no levels for this block's entries", reader.getOffset());
            std::vector<Entry> entries(levelCount);
            for (Entry& entry : entries)
                readEntry(reader, entry);
            expectTag(reader, endTag);
            return entries;
        }

        SelfShadow readSelfShadow(ByteReader& reader)
        {
            SelfShadow shadow;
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
            return shadow;
        }

        std::string readUserData(ByteReader& reader)
        {
            std::string userData;
            bool hasUserData = false;
            // An end tag straight after the block's tag doesn't end it: the games take it for an unknown field
            for (bool isFirst = true;; isFirst = false)
            {
                const std::size_t tagOffset = reader.getOffset();
                const std::int32_t tag = reader.readInt();
                if (tag == UserDataEnd && !isFirst)
                    return userData;
                if (tag != UserDataText)
                    continue;
                if (hasUserData)
                    reader.fail("the user data is repeated", tagOffset);
                userData = reader.readString();
                hasUserData = true;
            }
        }

        bool skipGlobalCompositeMap(ByteReader& reader)
        {
            readFieldsUntil(reader, GlobalCompositeMapEnd, [&](std::int32_t tag) {
                switch (tag)
                {
                    case UnusedGlobalMapString:
                        return skipString(reader);
                    case UnusedGlobalMapFlag1:
                    case UnusedGlobalMapFlag2:
                        return skip(reader, sByteSize);
                    case UnusedGlobalMapQuad:
                        return skip(reader, sQuadSize);
                    default:
                        return false;
                }
            });
            return true;
        }

        bool readBlock(ByteReader& reader, std::int32_t tag, const ReadSettings& settings, TreeFile& tree)
        {
            const BlockScope scope(reader, tag);
            switch (tag)
            {
                case LightingStart:
                    tree.mLeafLighting = readLeafLighting(reader);
                    return true;
                case LodStart:
                    tree.mLod = readLod(reader);
                    return true;
                case CompositeMapStart:
                    tree.mCompositeMap = readCompositeMap(reader, settings);
                    return true;
                case WindStart:
                    tree.mWindLevel = readWindLevel(reader);
                    return true;
                case CollisionObjectsStart:
                    tree.mCollisionObjects = readCollisionObjects(reader);
                    return true;
                case FrondsStart:
                    tree.mFronds = readFronds(reader);
                    return true;
                case TextureControlsStart:
                    tree.mTextureControls = readEntryPerLevel<TextureControl>(reader, tree, TextureControlsEnd);
                    return true;
                case FlaresStart:
                    tree.mFlares = readEntryPerLevel<Flares>(reader, tree, FlaresEnd);
                    return true;
                case FlareSeed:
                    return readInto(reader, tree.mFlareSeed);
                case LeafFadeOffset:
                    return readInto(reader, tree.mLeafFadeOffset);
                case SelfShadowStart:
                    tree.mSelfShadow = readSelfShadow(reader);
                    return true;
                case UserDataStart:
                    tree.mUserData = readUserData(reader);
                    return true;
                case GlobalCompositeMapStart:
                    return tree.mCompositeMap.has_value() && skipGlobalCompositeMap(reader);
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
        SeenTags seenTags;
        for (bool isFirst = true; reader.getRemaining() > 0; isFirst = false)
        {
            const std::size_t tagOffset = reader.getOffset();
            const std::int32_t tag = reader.readInt();
            if (isFirst && tag == LeafLodsStart)
            {
                const BlockScope scope(reader, LeafLodsStart);
                tree.mLeafLods = readLeafLods(reader);
                continue;
            }
            seenTags.add(reader, tag, tagOffset);
            if (!readBlock(reader, tag, settings, tree))
                return tagOffset;
        }
        return reader.getOffset();
    }
}
