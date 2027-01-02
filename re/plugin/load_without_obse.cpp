// SPDX-FileCopyrightText: 2026 The libspt contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

// load_without_obse.exe PLUGIN: loads the plugin into the running game, to try it without OBSE.

#include <windows.h>

#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
    DWORD find(const char* name)
    {
        PROCESSENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        DWORD found = 0;
        for (BOOL more = Process32First(all, &entry); more && found == 0; more = Process32Next(all, &entry))
            if (lstrcmpiA(entry.szExeFile, name) == 0)
                found = entry.th32ProcessID;
        CloseHandle(all);
        return found;
    }

    DWORD callInside(HANDLE process, LPTHREAD_START_ROUTINE function, void* argument)
    {
        const HANDLE thread = CreateRemoteThread(process, nullptr, 0, function, argument, 0, nullptr);
        if (thread == nullptr)
            return 0;
        WaitForSingleObject(thread, 20000);
        DWORD result = 0;
        GetExitCodeThread(thread, &result);
        CloseHandle(thread);
        return result;
    }
}

int main(int count, char** arguments)
{
    if (count != 2)
        return 2;
    const HANDLE process = OpenProcess(PROCESS_ALL_ACCESS, FALSE, find("Oblivion.exe"));
    if (process == nullptr)
        return std::puts("the game isn't running"), 1;
    const std::size_t size = std::strlen(arguments[1]) + 1;
    void* const path = VirtualAllocEx(process, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    WriteProcessMemory(process, path, arguments[1], size, nullptr);
    const DWORD there = callInside(process, reinterpret_cast<LPTHREAD_START_ROUTINE>(&LoadLibraryA), path);
    const HMODULE here = LoadLibraryExA(arguments[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    const FARPROC install = GetProcAddress(here, "installWithoutObse@4");
    if (there == 0 || install == nullptr)
        return std::puts("the plugin can't be loaded"), 1;
    const auto offset = reinterpret_cast<std::uintptr_t>(install) - reinterpret_cast<std::uintptr_t>(here);
    const DWORD result = callInside(process, reinterpret_cast<LPTHREAD_START_ROUTINE>(there + offset), nullptr);
    std::puts(result != 0 ? "installed" : "not installed, see libspt-trees.log");
    return result != 0 ? 0 : 1;
}
