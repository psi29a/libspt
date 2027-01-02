// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

// Oblivion 1.2.0.416: lets libspt grow the trees. See README.md.

#include "spt_bridge.h"

#include <windows.h>

#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
    constexpr std::uintptr_t loadTreeCall = 0x0078e39f;
    constexpr std::uintptr_t loadTree = 0x0078df90;
    constexpr std::uintptr_t growTreeCall = 0x00560888;
    constexpr std::uintptr_t growTree = 0x0078cca0;
    constexpr std::uintptr_t getGeometry = 0x0078c6f0;

    constexpr std::size_t engineLeafDimming = 0x88;
    constexpr std::size_t engineBranchDimming = 0x8c;
    constexpr std::size_t engineSeed = 0x48;
    constexpr std::size_t engineBranchLodCount = 0x70;
    constexpr std::size_t engineLeafLodCount = 0xc0;
    constexpr std::size_t treeBounds = 0x40;

    constexpr std::uint32_t branchParts = 1;
    constexpr std::uint32_t leafParts = 4;
    constexpr std::size_t leafGeometry = 0x78;

    using LoadTree = bool(__thiscall*)(void* tree, const void* file, std::uint32_t size);
    using GrowTree = bool(__thiscall*)(void* tree, const float* transform, std::uint32_t seed, bool composite);
    using GetGeometry = void(__thiscall*)(void* tree, void* out, std::uint32_t parts, std::int32_t branchLod,
        std::int32_t frondLod, std::int32_t leafLod);

    struct Settings
    {
        bool replace = true;
        bool twiceAsWide = false;
    };

    struct Bridge
    {
        SptBridgeGrow grow = nullptr;
        SptBridgeFree free = nullptr;
    };

    struct Differences
    {
        std::uint32_t numbers = 0;
        std::uint32_t otherBits = 0;
    };

    Settings settings;
    Bridge bridge;
    std::string folder;
    CRITICAL_SECTION section;
    std::map<const void*, std::vector<std::uint8_t>> files;
    bool installed = false;

    class Lock
    {
    public:
        Lock() { EnterCriticalSection(&section); }
        ~Lock() { LeaveCriticalSection(&section); }
        Lock(const Lock&) = delete;
        Lock& operator=(const Lock&) = delete;
    };

    class KeepX87ControlWord
    {
    public:
        KeepX87ControlWord() { __asm__ __volatile__("fnstcw %0" : "=m"(mWord)); }
        ~KeepX87ControlWord() { __asm__ __volatile__("fldcw %0" : : "m"(mWord)); }
        KeepX87ControlWord(const KeepX87ControlWord&) = delete;
        KeepX87ControlWord& operator=(const KeepX87ControlWord&) = delete;

    private:
        std::uint16_t mWord = 0;
    };

    void log(const char* format, ...)
    {
        std::FILE* const file = std::fopen((folder + "libspt-trees.log").c_str(), "a");
        if (file == nullptr)
            return;
        va_list arguments;
        va_start(arguments, format);
        std::vfprintf(file, format, arguments);
        va_end(arguments);
        std::fputc('\n', file);
        std::fclose(file);
    }

    class Stopwatch
    {
    public:
        Stopwatch() { QueryPerformanceCounter(&mStart); }

        double milliseconds() const
        {
            LARGE_INTEGER now{};
            LARGE_INTEGER perSecond{};
            QueryPerformanceCounter(&now);
            QueryPerformanceFrequency(&perSecond);
            return 1000.0 * static_cast<double>(now.QuadPart - mStart.QuadPart)
                / static_cast<double>(perSecond.QuadPart);
        }

    private:
        LARGE_INTEGER mStart{};
    };

    template <class T>
    T& at(void* base, std::size_t offset)
    {
        return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(base) + offset);
    }

    class Replacer
    {
    public:
        explicit Replacer(bool write)
            : mWrite(write)
        {
        }

        template <class T>
        void array(const char* name, T* game, const T* ours, std::size_t count)
        {
            Differences& found = mFound[name];
            for (std::size_t i = 0; i < count; ++i)
                one(found, game[i], ours[i]);
        }

        // Each of the game's items has room for `stride` values, of which the first `width` are ours.
        template <class T>
        void spaced(const char* name, T* game, std::size_t stride, const T* ours, std::size_t width, std::size_t count)
        {
            for (std::size_t i = 0; i < count; ++i)
                array(name, game + i * stride, ours + i * width, width);
        }

        std::string report() const
        {
            std::uint32_t numbers = 0;
            std::string different;
            for (const auto& [name, found] : mFound)
            {
                numbers += found.numbers;
                if (found.otherBits != 0)
                    different += "; " + name + ": " + std::to_string(found.otherBits) + " of "
                        + std::to_string(found.numbers);
            }
            return std::to_string(numbers) + " numbers, "
                + (different.empty() ? "all the same bits" : "other bits in" + different.substr(1));
        }

    private:
        template <class T>
        void one(Differences& found, T& game, const T& ours)
        {
            ++found.numbers;
            if (std::memcmp(&game, &ours, sizeof(T)) != 0)
                ++found.otherBits;
            if (mWrite)
                game = ours;
        }

        bool mWrite;
        std::map<std::string, Differences> mFound;
    };

    // The game's own description of a grown tree's arrays, filled by its library.
    struct Geometry
    {
        alignas(16) std::array<std::uint8_t, 0x200> bytes{};

        Geometry(void* tree, std::uint32_t parts, std::int32_t branchLod, std::int32_t leafLod)
        {
            reinterpret_cast<GetGeometry>(getGeometry)(tree, bytes.data(), parts, branchLod, -1, leafLod);
        }

        template <class T>
        T& word(std::size_t index, std::size_t start = 0)
        {
            return at<T>(bytes.data(), start + 4 * index);
        }
    };

    std::string branchShape(void* tree, const SptBridgeTree& ours)
    {
        const auto lods = at<std::uint32_t>(at<void*>(tree, 0), engineBranchLodCount);
        if (lods != ours.branchLodCount)
            return "branch levels " + std::to_string(lods) + " and " + std::to_string(ours.branchLodCount);
        for (std::uint32_t lod = 0; lod < lods; ++lod)
        {
            Geometry game(tree, branchParts, static_cast<std::int32_t>(lod), -1);
            const SptBridgeBranchLod& our = ours.branchLods[lod];
            if (game.word<std::uint16_t>(4) != ours.vertexCount)
                return "vertices " + std::to_string(game.word<std::uint16_t>(4)) + " and "
                    + std::to_string(ours.vertexCount);
            if (game.word<std::uint16_t>(1) != our.stripCount
                || std::memcmp(game.word<void*>(2), our.stripLengths, our.stripCount * sizeof(std::uint16_t)) != 0)
                return "strips of branch level " + std::to_string(lod);
        }
        return {};
    }

    std::string leafShape(void* tree, const SptBridgeTree& ours)
    {
        const auto lods = at<std::uint32_t>(at<void*>(tree, 0), engineLeafLodCount);
        if (lods != ours.leafLodCount)
            return "leaf levels " + std::to_string(lods) + " and " + std::to_string(ours.leafLodCount);
        for (std::uint32_t lod = 0; lod < lods; ++lod)
        {
            Geometry game(tree, leafParts, -1, static_cast<std::int32_t>(lod));
            const std::uint16_t count
                = game.word<std::uint8_t>(0, leafGeometry) != 0 ? game.word<std::uint16_t>(3, leafGeometry) : 0;
            if (count != ours.leafLods[lod].leafCount)
                return "leaves " + std::to_string(count) + " and " + std::to_string(ours.leafLods[lod].leafCount);
        }
        return {};
    }

    void exchangeBranches(Replacer& replacer, void* tree, const SptBridgeTree& ours)
    {
        for (std::uint32_t lod = 0; lod < ours.branchLodCount; ++lod)
        {
            Geometry game(tree, branchParts, static_cast<std::int32_t>(lod), -1);
            const SptBridgeBranchLod& our = ours.branchLods[lod];
            const std::uint16_t* indices = our.indices;
            for (std::uint32_t strip = 0; strip < our.stripCount; ++strip)
            {
                replacer.array("strips", game.word<std::uint16_t**>(3)[strip], indices, our.stripLengths[strip]);
                indices += our.stripLengths[strip];
            }
            if (lod != 0 || ours.vertexCount == 0)
                continue;
            const std::size_t count = ours.vertexCount;
            replacer.array("branch positions", game.word<float*>(9), ours.positions, 3 * count);
            replacer.array("branch normals", game.word<float*>(6), ours.normals, 3 * count);
            replacer.array("branch binormals", game.word<float*>(7), ours.binormals, 3 * count);
            replacer.array("branch tangents", game.word<float*>(8), ours.tangents, 3 * count);
            replacer.array("branch texture coordinates", game.word<float*>(10), ours.textureCoordinates, 2 * count);
            replacer.spaced("branch colours", game.word<std::uint8_t*>(5), 4, ours.colours, 3, count);
            replacer.array("branch wind weights", game.word<float*>(12), ours.windWeights, count);
            replacer.array("branch wind matrices", game.word<std::uint8_t*>(13), ours.windMatrices, count);
        }
    }

    void exchangeLeaves(Replacer& replacer, void* tree, const SptBridgeTree& ours)
    {
        constexpr std::array<std::size_t, 8> cornerValues{ 1, 2, 5, 6, 9, 10, 13, 14 };
        for (std::uint32_t lod = 0; lod < ours.leafLodCount; ++lod)
        {
            const SptBridgeLeafLod& our = ours.leafLods[lod];
            const std::size_t count = our.leafCount;
            if (count == 0)
                continue;
            Geometry game(tree, leafParts, -1, static_cast<std::int32_t>(lod));
            const auto array = [&]<class T>(std::size_t index, T) { return game.word<T>(index, leafGeometry); };
            replacer.array("leaf positions", array(6, static_cast<float*>(nullptr)), our.positions, 3 * count);
            replacer.array("leaf normals", array(10, static_cast<float*>(nullptr)), our.normals, 3 * count);
            replacer.spaced("leaf colours", array(9, static_cast<std::uint8_t*>(nullptr)), 4, our.colours, 3, count);
            replacer.array("leaf cards", array(5, static_cast<std::uint8_t*>(nullptr)), our.cards, count);
            replacer.array("leaf maps", array(4, static_cast<std::uint8_t*>(nullptr)), our.maps, count);
            replacer.array("leaf wind weights", array(13, static_cast<float*>(nullptr)), our.windWeights, count);
            replacer.array(
                "leaf wind matrices", array(14, static_cast<std::uint8_t*>(nullptr)), our.windMatrices, count);
            float** const coordinates = array(7, static_cast<float**>(nullptr));
            float** const corners = array(8, static_cast<float**>(nullptr));
            for (std::size_t leaf = 0; leaf < count; ++leaf)
            {
                replacer.array("leaf texture coordinates", coordinates[leaf], our.textureCoordinates + 8 * leaf, 8);
                for (std::size_t i = 0; i < cornerValues.size(); ++i)
                    replacer.array("leaf corners", corners[leaf] + cornerValues[i], our.corners + 8 * leaf + i, 1);
            }
        }
    }

    void widen(void* tree, const SptBridgeTree& ours)
    {
        const auto twice = [](float* positions, std::size_t count) {
            for (std::size_t i = 0; i < count; ++i)
            {
                positions[3 * i] *= 2;
                positions[3 * i + 1] *= 2;
            }
        };
        if (ours.branchLodCount != 0 && ours.vertexCount != 0)
            twice(Geometry(tree, branchParts, 0, -1).word<float*>(9), ours.vertexCount);
        for (std::uint32_t lod = 0; lod < ours.leafLodCount; ++lod)
            if (ours.leafLods[lod].leafCount != 0)
                twice(Geometry(tree, leafParts, -1, static_cast<std::int32_t>(lod)).word<float*>(6, leafGeometry),
                    ours.leafLods[lod].leafCount);
    }

    void exchange(void* tree, const std::vector<std::uint8_t>& file, double gameTook)
    {
        const KeepX87ControlWord keep;
        void* const engine = at<void*>(tree, 0);
        // Without a seed in the tree's record the game has picked one by now.
        const auto seed = at<std::uint32_t>(engine, engineSeed);
        SptBridgeRequest request{};
        request.structSize = sizeof(request);
        request.file = file.data();
        request.fileSize = static_cast<std::uint32_t>(file.size());
        request.seed = seed;
        request.branchDimming = at<float>(engine, engineBranchDimming);
        request.leafDimming = at<float>(engine, engineLeafDimming);

        SptBridgeTree ours{};
        ours.structSize = sizeof(ours);
        const Stopwatch stopwatch;
        const std::int32_t grown = bridge.grow(&request, &ours);
        const double bridgeTook = stopwatch.milliseconds();
        const std::string name = "file of " + std::to_string(file.size()) + " bytes, seed " + std::to_string(seed);
        if (grown != 0)
        {
            log("%s: not grown by libspt (%d), the game's own tree stays", name.c_str(), static_cast<int>(grown));
            return;
        }
        std::string other = branchShape(tree, ours);
        if (other.empty())
            other = leafShape(tree, ours);
        if (!other.empty())
            log("%s: another shape (%s), the game's own tree stays", name.c_str(), other.c_str());
        else
        {
            Replacer replacer(settings.replace);
            exchangeBranches(replacer, tree, ours);
            exchangeLeaves(replacer, tree, ours);
            replacer.array("bounds", at<float*>(tree, treeBounds), ours.bounds, 7);
            if (settings.replace && settings.twiceAsWide)
                widen(tree, ours);
            log("%s: %s, %s, %.1f ms (the game: %.1f ms)", name.c_str(), settings.replace ? "replaced" : "compared",
                replacer.report().c_str(), bridgeTook, gameTook);
        }
        bridge.free(&ours);
    }

    bool __fastcall loadTreeAndKeepItsFile(void* tree, void*, const void* file, std::uint32_t size)
    {
        {
            const Lock lock;
            const auto* const bytes = static_cast<const std::uint8_t*>(file);
            files[tree].assign(bytes, bytes + size);
        }
        return reinterpret_cast<LoadTree>(loadTree)(tree, file, size);
    }

    bool __fastcall growTreeWithBoth(void* tree, void*, const float* transform, std::uint32_t seed, bool composite)
    {
        const Stopwatch stopwatch;
        const bool grown = reinterpret_cast<GrowTree>(growTree)(tree, transform, seed, composite);
        const double gameTook = stopwatch.milliseconds();
        const Lock lock;
        const auto file = files.find(tree);
        if (file == files.end())
            return grown;
        if (grown)
            exchange(tree, file->second, gameTook);
        files.erase(file);
        return grown;
    }

    std::array<std::uint8_t, 5> callTo(std::uintptr_t from, std::uintptr_t to)
    {
        std::array<std::uint8_t, 5> code{ 0xe8 };
        const auto distance = static_cast<std::uint32_t>(to - from - code.size());
        std::memcpy(code.data() + 1, &distance, sizeof(distance));
        return code;
    }

    bool isCallTo(std::uintptr_t from, std::uintptr_t to)
    {
        std::array<std::uint8_t, 5> there{};
        SIZE_T read = 0;
        return ReadProcessMemory(
                   GetCurrentProcess(), reinterpret_cast<const void*>(from), there.data(), there.size(), &read)
            && there == callTo(from, to);
    }

    bool redirect(std::uintptr_t from, std::uintptr_t to)
    {
        const std::array<std::uint8_t, 5> code = callTo(from, to);
        auto* const place = reinterpret_cast<void*>(from);
        DWORD protection = 0;
        if (!VirtualProtect(place, code.size(), PAGE_EXECUTE_READWRITE, &protection))
            return false;
        std::memcpy(place, code.data(), code.size());
        VirtualProtect(place, code.size(), protection, &protection);
        FlushInstructionCache(GetCurrentProcess(), place, code.size());
        return true;
    }

    template <class T>
    T exported(HMODULE library, const char* name)
    {
        return reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(library, name)));
    }

    bool loadBridge()
    {
        const std::string path = folder + "libspt-trees\\spt-bridge.dll";
        const HMODULE library = LoadLibraryA(path.c_str());
        if (library == nullptr)
        {
            log("can't load %s (error %lu)", path.c_str(), GetLastError());
            return false;
        }
        const auto version = exported<SptBridgeVersion>(library, "spt_bridge_version");
        bridge.grow = exported<SptBridgeGrow>(library, "spt_bridge_grow");
        bridge.free = exported<SptBridgeFree>(library, "spt_bridge_free");
        if (version == nullptr || version() != sptBridgeVersion || bridge.grow == nullptr || bridge.free == nullptr)
        {
            log("%s has another interface than this plugin", path.c_str());
            return false;
        }
        return true;
    }

    bool install()
    {
        if (installed)
            return true;
        if (!isCallTo(loadTreeCall, loadTree) || !isCallTo(growTreeCall, growTree))
        {
            log("this isn't Oblivion 1.2.0.416, or another plugin changed the same place: nothing is changed");
            return false;
        }
        if (!loadBridge())
            return false;
        const std::string ini = folder + "libspt-trees.ini";
        settings.replace = GetPrivateProfileIntA("Trees", "Replace", 1, ini.c_str()) != 0;
        settings.twiceAsWide = GetPrivateProfileIntA("Trees", "TwiceAsWide", 0, ini.c_str()) != 0;
        installed = redirect(loadTreeCall, reinterpret_cast<std::uintptr_t>(&loadTreeAndKeepItsFile))
            && redirect(growTreeCall, reinterpret_cast<std::uintptr_t>(&growTreeWithBoth));
        log("ready: trees are %s", settings.replace ? "replaced" : "only compared");
        return installed;
    }
}

extern "C"
{
    // The parts of OBSE's public PluginAPI.h that are used here.
    struct ObseInterface
    {
        std::uint32_t obseVersion;
        std::uint32_t oblivionVersion;
        std::uint32_t editorVersion;
        std::uint32_t isEditor;
    };

    struct PluginInfo
    {
        std::uint32_t infoVersion;
        const char* name;
        std::uint32_t version;
    };

    __declspec(dllexport) bool OBSEPlugin_Query(const ObseInterface*, PluginInfo* info)
    {
        info->infoVersion = 3;
        info->name = "libspt trees";
        info->version = 1;
        return true;
    }

    __declspec(dllexport) bool OBSEPlugin_Load(const ObseInterface* obse)
    {
        if (obse->isEditor == 0)
            install();
        return true;
    }

    __declspec(dllexport) DWORD WINAPI installWithoutObse(void*)
    {
        return install() ? 1 : 0;
    }
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*)
{
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    InitializeCriticalSection(&section);
    std::array<char, MAX_PATH> path{};
    GetModuleFileNameA(module, path.data(), path.size());
    folder = path.data();
    folder.resize(folder.find_last_of("\\/") + 1);
    return TRUE;
}
