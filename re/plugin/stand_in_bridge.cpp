// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

// Takes trees from files that pack_trees.py wrote, to try the plugin before libspt's own bridge exists.

#include "spt_bridge.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
    struct Grown
    {
        std::vector<std::uint8_t> bytes;
        std::vector<SptBridgeBranchLod> branches;
        std::vector<SptBridgeLeafLod> leaves;
    };

    std::uint32_t digest(const void* data, std::uint32_t size)
    {
        const auto* const bytes = static_cast<const std::uint8_t*>(data);
        std::uint32_t value = 2166136261U;
        for (std::uint32_t i = 0; i < size; ++i)
            value = (value ^ bytes[i]) * 16777619U;
        return value;
    }

    std::string folderOfThisLibrary()
    {
        HMODULE module = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<const char*>(&folderOfThisLibrary), &module);
        char path[MAX_PATH] = {};
        GetModuleFileNameA(module, path, MAX_PATH);
        const std::string whole = path;
        return whole.substr(0, whole.find_last_of("\\/") + 1);
    }

    class Reader
    {
    public:
        explicit Reader(const std::uint8_t* bytes)
            : mNext(bytes)
        {
        }

        // Each array is its size in bytes, rounded up to a multiple of four, and then its values.
        template <class T>
        const T* array()
        {
            const std::uint32_t size = number();
            const auto* const values = reinterpret_cast<const T*>(mNext);
            mNext += size;
            return values;
        }

        std::uint32_t number()
        {
            std::uint32_t value = 0;
            std::memcpy(&value, mNext, sizeof(value));
            mNext += sizeof(value);
            return value;
        }

    private:
        const std::uint8_t* mNext;
    };
}

extern "C"
{
    __declspec(dllexport) std::uint32_t __cdecl spt_bridge_version()
    {
        return sptBridgeVersion;
    }

    __declspec(dllexport) std::int32_t __cdecl spt_bridge_grow(const SptBridgeRequest* request, SptBridgeTree* tree)
    {
        char name[64] = {};
        std::snprintf(name, sizeof(name), "trees\\%08x-%u.tree",
            static_cast<unsigned>(digest(request->file, request->fileSize)), static_cast<unsigned>(request->seed));
        std::FILE* const file = std::fopen((folderOfThisLibrary() + name).c_str(), "rb");
        if (file == nullptr)
            return 1;
        auto* const grown = new Grown;
        std::fseek(file, 0, SEEK_END);
        grown->bytes.resize(static_cast<std::size_t>(std::ftell(file)));
        std::fseek(file, 0, SEEK_SET);
        const std::size_t read = std::fread(grown->bytes.data(), 1, grown->bytes.size(), file);
        std::fclose(file);
        if (read != grown->bytes.size())
        {
            delete grown;
            return 2;
        }

        Reader reader(grown->bytes.data());
        tree->owner = grown;
        tree->vertexCount = reader.number();
        tree->positions = reader.array<float>();
        tree->normals = reader.array<float>();
        tree->binormals = reader.array<float>();
        tree->tangents = reader.array<float>();
        tree->textureCoordinates = reader.array<float>();
        tree->colours = reader.array<std::uint8_t>();
        tree->windWeights = reader.array<float>();
        tree->windMatrices = reader.array<std::uint8_t>();
        grown->branches.resize(reader.number());
        for (SptBridgeBranchLod& lod : grown->branches)
        {
            lod.stripCount = reader.number();
            lod.stripLengths = reader.array<std::uint16_t>();
            lod.indices = reader.array<std::uint16_t>();
        }
        grown->leaves.resize(reader.number());
        for (SptBridgeLeafLod& lod : grown->leaves)
        {
            lod.leafCount = reader.number();
            lod.positions = reader.array<float>();
            lod.normals = reader.array<float>();
            lod.colours = reader.array<std::uint8_t>();
            lod.cards = reader.array<std::uint8_t>();
            lod.maps = reader.array<std::uint8_t>();
            lod.corners = reader.array<float>();
            lod.textureCoordinates = reader.array<float>();
            lod.windWeights = reader.array<float>();
            lod.windMatrices = reader.array<std::uint8_t>();
        }
        std::memcpy(tree->bounds, reader.array<float>(), sizeof(tree->bounds));
        tree->branchLodCount = static_cast<std::uint32_t>(grown->branches.size());
        tree->branchLods = grown->branches.data();
        tree->leafLodCount = static_cast<std::uint32_t>(grown->leaves.size());
        tree->leafLods = grown->leaves.data();
        return 0;
    }

    __declspec(dllexport) void __cdecl spt_bridge_free(SptBridgeTree* tree)
    {
        delete static_cast<Grown*>(tree->owner);
        tree->owner = nullptr;
    }
}
