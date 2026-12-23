// dump_image.h - a whole decrypted game image for the guard harnesses, on any game version. Not a game test.
//   uint8_t* img = dumpimg::Load(argv[1]);      // file offset == RVA in our dumps; readable, writable, executable
//   uint32_t at = Grva(0x310698);               // the v2.02 address, found by byte pattern in this image (0 = not found)
// Load ends in gamerva::Init(known = false): every address is found the way the mod finds it on a version it does not know, so
// a harness holds no address of its own. Build with ../src/gamerva.cpp (_harness.py run_on_dumps does).
#pragma once
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../shared/gamerva.h"

namespace dumpimg {

inline size_t g_size = 0;

inline uint8_t* Load(const char* path) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        printf("FAIL cannot open dump %s\n", path);
        return nullptr;
    }
    LARGE_INTEGER sz{};
    GetFileSizeEx(f, &sz);
    g_size = static_cast<size_t>(sz.QuadPart);
    auto* img = static_cast<uint8_t*>(VirtualAlloc(nullptr, g_size + 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    size_t off = 0;
    while (img && off < g_size) {
        DWORD got = 0;
        const size_t left = g_size - off;
        if (!ReadFile(f, img + off, static_cast<DWORD>(left < (1u << 26) ? left : (1u << 26)), &got, nullptr) || !got) break;
        off += got;
    }
    CloseHandle(f);
    if (!img || off != g_size) {
        printf("FAIL dump %s not loaded\n", path);
        return nullptr;
    }
    gamerva::Init(reinterpret_cast<uintptr_t>(img), false, nullptr);
    return img;
}

// The version our notes give addresses for: a harness may compare what was found with them there.
inline bool IsV202(const uint8_t* img) {
    return reinterpret_cast<const IMAGE_NT_HEADERS64*>(img + reinterpret_cast<const IMAGE_DOS_HEADER*>(img)->e_lfanew)->FileHeader.TimeDateStamp ==
           0x6AA7C106;
}

// Target RVA of the rel32 that sits `at` bytes into an instruction ending at `end` (call: 1, 5; jcc: 2, 6; lea: 3, 7).
inline uint32_t RelTarget(const uint8_t* img, uint32_t rva, uint32_t at, uint32_t end) {
    int32_t d = 0;
    memcpy(&d, img + rva + at, 4);
    return static_cast<uint32_t>(rva + end + d);
}

}  // namespace dumpimg
