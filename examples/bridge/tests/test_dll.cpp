// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "comparison.hpp"
#include "madeupfile.hpp"
#include "sptbridge.hpp"

#include <gtest/gtest.h>

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace
{
    using SptBridge::Request;
    using SptBridge::Tree;

    using ControlWord = std::uint16_t;
    constexpr ControlWord s24Bits = 0x007f; // what the game's main thread has

    ControlWord getControlWord()
    {
        ControlWord word = 0;
        __asm__ volatile("fnstcw %0" : "=m"(word));
        return word;
    }

    void setControlWord(ControlWord word)
    {
        __asm__ volatile("fldcw %0" : : "m"(word));
    }

    std::int32_t growWithStackAt(std::uint32_t bytesPast16, const Request& request, Tree& tree)
    {
        std::int32_t result = 0;
        const Request* requestAddress = &request;
        Tree* treeAddress = &tree;
        __asm__ volatile(
            "movl %%esp, %%ebx\n\t"
            "andl $-16, %%esp\n\t"
            "subl %[past], %%esp\n\t"
            "pushl %[tree]\n\t"
            "pushl %[request]\n\t"
            "call *%[function]\n\t"
            "movl %%ebx, %%esp"
            : "=a"(result), [tree] "+c"(treeAddress), [request] "+d"(requestAddress)
            : [past] "S"(16 - bytesPast16), [function] "D"(&spt_bridge_grow)
            : "ebx", "memory", "cc", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7");
        return result;
    }

    template <class T>
    const T* atAddress(HMODULE library, DWORD address)
    {
        return reinterpret_cast<const T*>(reinterpret_cast<const char*>(library) + address);
    }

    const IMAGE_DATA_DIRECTORY& getDirectory(HMODULE library, std::size_t number)
    {
        const auto* const start = atAddress<IMAGE_DOS_HEADER>(library, 0);
        const auto* const headers = atAddress<IMAGE_NT_HEADERS32>(library, static_cast<DWORD>(start->e_lfanew));
        return headers->OptionalHeader.DataDirectory[number];
    }

    std::size_t countHeapBlocks()
    {
        std::array<HANDLE, 64> heaps{};
        const DWORD heapCount = GetProcessHeaps(static_cast<DWORD>(heaps.size()), heaps.data());
        std::size_t blocks = 0;
        for (DWORD i = 0; i < heapCount && i < heaps.size(); ++i)
        {
            PROCESS_HEAP_ENTRY entry{};
            while (HeapWalk(heaps[i], &entry) != 0)
                blocks += (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0 ? 1u : 0u;
        }
        return blocks;
    }

    class SptBridgeDll : public testing::Test
    {
    protected:
        HMODULE mLibrary = GetModuleHandleA("spt-bridge.dll");
        std::vector<std::byte> mFile = SptTest::madeUpFileWith("");
        Request mRequest = SptBridgeTest::makeRequest(mFile, 0, 77);

        void SetUp() override { ASSERT_NE(mLibrary, nullptr); }
    };

    TEST_F(SptBridgeDll, ExportsTheThreeNamesOnly)
    {
        const auto* const exports = atAddress<IMAGE_EXPORT_DIRECTORY>(
            mLibrary, getDirectory(mLibrary, IMAGE_DIRECTORY_ENTRY_EXPORT).VirtualAddress);
        const auto* const names = atAddress<DWORD>(mLibrary, exports->AddressOfNames);
        std::set<std::string> found;
        for (DWORD i = 0; i < exports->NumberOfNames; ++i)
            found.insert(atAddress<char>(mLibrary, names[i]));
        EXPECT_EQ(found, (std::set<std::string>{ "spt_bridge_free", "spt_bridge_grow", "spt_bridge_version" }));
        EXPECT_EQ(exports->NumberOfFunctions, 3u);
    }

    TEST_F(SptBridgeDll, NeedsOnlyWindowsOwnDlls)
    {
        const auto* import = atAddress<IMAGE_IMPORT_DESCRIPTOR>(
            mLibrary, getDirectory(mLibrary, IMAGE_DIRECTORY_ENTRY_IMPORT).VirtualAddress);
        std::set<std::string> found;
        for (; import->Name != 0; ++import)
            found.insert(atAddress<char>(mLibrary, import->Name));
        EXPECT_EQ(found, (std::set<std::string>{ "KERNEL32.dll", "msvcrt.dll" }));
    }

    TEST_F(SptBridgeDll, GrowsTheSameTreeWhateverTheCallersStackAndPrecision)
    {
        const ControlWord before = getControlWord();
        // A third of the seeds give other trees at 24 bits when the bridge doesn't see to the precision
        for (std::uint32_t seed = 1; seed <= 20; ++seed)
        {
            const Request request = SptBridgeTest::makeRequest(mFile, 0, seed);
            const Spt::Tree expected = SptBridgeTest::growWithLibrary(request);
            for (const ControlWord word : { before, s24Bits })
                for (const std::uint32_t bytesPast16 : { 4u, 8u, 12u, 16u })
                {
                    SCOPED_TRACE("seed " + std::to_string(seed) + ", control word " + std::to_string(word)
                        + ", stack at " + std::to_string(bytesPast16));
                    Tree tree;
                    setControlWord(word);
                    const std::int32_t result = growWithStackAt(bytesPast16, request, tree);
                    const ControlWord after = getControlWord();
                    setControlWord(before);
                    EXPECT_EQ(after, word);
                    ASSERT_EQ(result, 0);
                    SptBridgeTest::expectSameBits(tree, expected);
                    spt_bridge_free(&tree);
                }
        }
    }

    TEST_F(SptBridgeDll, KeepsThePrecisionWhenItRefuses)
    {
        const ControlWord before = getControlWord();
        const Request request = SptBridgeTest::makeRequest({ mFile.data(), mFile.size() / 2 });
        Tree tree;
        setControlWord(s24Bits);
        const std::int32_t result = spt_bridge_grow(&request, &tree);
        const ControlWord after = getControlWord();
        setControlWord(before);
        EXPECT_NE(result, 0);
        EXPECT_EQ(after, s24Bits);
    }

    TEST_F(SptBridgeDll, FreesOnAnotherThread)
    {
        Tree tree;
        std::int32_t result = -1;
        std::thread([&] { result = spt_bridge_grow(&mRequest, &tree); }).join();
        ASSERT_EQ(result, 0);
        SptBridgeTest::expectSameBits(tree, SptBridgeTest::growWithLibrary(mRequest));
        std::thread([&] { spt_bridge_free(&tree); }).join();
        EXPECT_EQ(tree.mOwner, nullptr);
    }

    TEST_F(SptBridgeDll, KeepsNoMemory)
    {
        const auto growAndFree = [&] {
            Tree tree;
            const std::int32_t result = spt_bridge_grow(&mRequest, &tree);
            spt_bridge_free(&tree);
            return result;
        };
        ASSERT_EQ(growAndFree(), 0);
        const std::size_t before = countHeapBlocks();
        ASSERT_GT(before, 0u);
        constexpr std::size_t treeCount = 1000;
        for (std::size_t i = 0; i < treeCount; ++i)
            ASSERT_EQ(growAndFree(), 0);
        // The heap takes some blocks for itself, 26 at most in 10,000 trees. A leak would be one for each tree
        EXPECT_LT(countHeapBlocks(), before + treeCount / 10);
    }
}
