// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

// The interface of docs/spec/tree-bridge.md.

#pragma once

#include <cstdint>

extern "C"
{
    inline constexpr std::uint32_t sptBridgeVersion = 1;

    struct SptBridgeRequest
    {
        std::uint32_t structSize;
        std::uint32_t game;
        const void* file;
        std::uint32_t fileSize;
        std::uint32_t seed;
        float branchDimming;
        float leafDimming;
    };

    struct SptBridgeBranchLod
    {
        std::uint32_t stripCount;
        const std::uint16_t* stripLengths;
        const std::uint16_t* indices;
    };

    struct SptBridgeLeafLod
    {
        std::uint32_t leafCount;
        const float* positions;
        const float* normals;
        const std::uint8_t* colours;
        const std::uint8_t* cards;
        const std::uint8_t* maps;
        const float* corners;
        const float* textureCoordinates;
        const float* windWeights;
        const std::uint8_t* windMatrices;
    };

    struct SptBridgeTree
    {
        std::uint32_t structSize;
        std::uint32_t vertexCount;
        const float* positions;
        const float* normals;
        const float* binormals;
        const float* tangents;
        const float* textureCoordinates;
        const std::uint8_t* colours;
        const float* windWeights;
        const std::uint8_t* windMatrices;
        std::uint32_t branchLodCount;
        const SptBridgeBranchLod* branchLods;
        std::uint32_t leafLodCount;
        const SptBridgeLeafLod* leafLods;
        float bounds[7];
        void* owner;
    };

    using SptBridgeVersion = std::uint32_t(__cdecl*)();
    using SptBridgeGrow = std::int32_t(__cdecl*)(const SptBridgeRequest*, SptBridgeTree*);
    using SptBridgeFree = void(__cdecl*)(SptBridgeTree*);
}
