// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LIBSPT_TAGS_HPP
#define LIBSPT_TAGS_HPP

#include <cstdint>

namespace Spt
{
    enum Tag : std::uint16_t
    {
        FileStart = 1000,
        HeaderEnd = 1001,

        TreePropertiesStart = 1002,
        TreePropertiesEnd = 1003,
        BranchTexture = 2000,
        FarLodDistance = 2001,
        UnusedTreeByte = 2002,
        NearLodDistance = 2003,
        UnusedTreeInt = 2004,
        Seed = 2005,
        Size = 2006,
        SizeVariance = 2007,

        LevelListStart = 1014,
        LevelListEnd = 1015,
        LevelStart = 1016,
        LevelEnd = 1017,
        DisturbanceCurve = 6000,
        GravityCurve = 6001,
        FlexibilityCurve = 6002,
        FlexibilityProfileCurve = 6003,
        LengthCurve = 6004,
        RadiusCurve = 6005,
        RadiusProfileCurve = 6006,
        StartAngleCurve = 6007,
        SegmentsAround = 6008,
        SegmentsAlong = 6009,
        FirstChildPosition = 6010,
        LastChildPosition = 6011,
        ChildrenPerLength = 6012,
        TilingAround = 6013,
        TilingAlong = 6014,
        TilingAroundIsAbsolute = 6015,
        TilingAlongIsAbsolute = 6016,
        GravityProfileCurve = 6017,

        LeafDataStart = 1004,
        LeafDataEnd = 1005,
        BlossomStart = 3000,
        OrientationLevelsUp = 3001,
        BlossomShare = 3002,
        UnusedLeafByte1 = 3003,
        UnusedLeafFloat1 = 3004,
        UnusedLeafFloat2 = 3005,
        UnusedLeafByte2 = 3006,
        CollisionReach = 3007,
        CollisionTest = 3008,
        ShadeByDepth = 3009,
        ShadingAmount = 3010,

        LeafMapEnd = 1008,
        LeafMapListStart = 1009,
        LeafMapIsBlossom = 4000,
        LeafMapColour = 4001,
        LeafMapColourVariance = 4002,
        LeafMapTexture = 4003,
        LeafMapOrigin = 4004,
        LeafMapSize = 4005,
        UnusedLeafMapVector = 4006,
        UnusedLeafMapFloat = 4007,

        GeneralWindStart = 1011,
        GeneralWindEnd = 1012,
        UnusedWindVector1 = 5000,
        UnusedWindVector2 = 5001,
        UnusedWindVector3 = 5002,
        UnusedWindVector4 = 5003,
        WindSettings = 5004,
        WindStrength = 5005,
        UnusedWindByte = 5006,
    };
}

#endif
