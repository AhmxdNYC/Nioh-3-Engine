// present_vtdisk.h - a vtable slot's ORIGINAL value, read from the module's file on disk (GitHub #38; test: tests/vtdisk_test.c).
// Another overlay can hook the DXGI vtable before this tool and again after it, so its saved "original" is our hook while ours is
// its hook, and Present loops between the two. To cut the loop the real DXGI function is needed. A vtable lies in the module's
// read-only data with an absolute pointer that the loader relocates: real = (value in the file) - (the file's preferred base) +
// (load base). Only used when it lands in an executable section of the same module.
#pragma once
#include "present_calc.h"

static int32_t DiskRead(HANDLE f, uint64_t off, void* dst, DWORD len) {
    LARGE_INTEGER li;
    DWORD got = 0;
    li.QuadPart = (LONGLONG)off;
    return SetFilePointerEx(f, li, NULL, FILE_BEGIN) && ReadFile(f, dst, len, &got, NULL) && got == len;
}
static const IMAGE_SECTION_HEADER* DiskSection(const IMAGE_SECTION_HEADER* s, WORD n, uint64_t rva, uint32_t len, int32_t in_file) {
    for (WORD i = 0; i < n; ++i) {
        const DWORD size = in_file || !s[i].Misc.VirtualSize ? s[i].SizeOfRawData : s[i].Misc.VirtualSize;
        if (rva >= s[i].VirtualAddress && rva + len <= (uint64_t)s[i].VirtualAddress + size) return &s[i];
    }
    return NULL;
}
static void* DiskSlotIn(HANDLE f, const uint8_t* base, uint64_t rva) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 h;
    IMAGE_SECTION_HEADER secs[96];
    const IMAGE_SECTION_HEADER* s;
    uint64_t v;
    WORD n;
    if (!DiskRead(f, 0, &dos, sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || !DiskRead(f, (uint64_t)dos.e_lfanew, &h, sizeof h) ||
        h.Signature != IMAGE_NT_SIGNATURE || h.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        return NULL;
    // the same build as the loaded image (a file replaced after the load would give a wrong value)
    if (h.FileHeader.TimeDateStamp != nt->FileHeader.TimeDateStamp || h.OptionalHeader.SizeOfImage != nt->OptionalHeader.SizeOfImage) return NULL;
    n = h.FileHeader.NumberOfSections;
    if (!n || n > 96) return NULL;
    if (!DiskRead(f, (uint64_t)dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + h.FileHeader.SizeOfOptionalHeader, secs,
                  (DWORD)(n * sizeof secs[0])))
        return NULL;
    s = DiskSection(secs, n, rva, 8, 1);
    if (!s || !DiskRead(f, (uint64_t)s->PointerToRawData + (rva - s->VirtualAddress), &v, 8) || v < h.OptionalHeader.ImageBase) return NULL;
    v -= h.OptionalHeader.ImageBase;
    s = v < h.OptionalHeader.SizeOfImage ? DiskSection(secs, n, v, 1, 0) : NULL;
    return s && (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) ? (void*)(base + v) : NULL;
}
static void* DiskSlot(void* const* slot) {  // NULL when it cannot be proven
    HMODULE m = NULL;
    wchar_t path[MAX_PATH];
    HANDLE f;
    void* r;
    DWORD n;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)slot, &m) || !m) return NULL;
    n = GetModuleFileNameW(m, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return NULL;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    r = DiskSlotIn(f, (const uint8_t*)m, (uint64_t)((const uint8_t*)slot - (const uint8_t*)m));
    CloseHandle(f);
    return r;
}

// ---- DXGI's function without a patch in its first bytes ----
// An overlay that patches DXGI's function in memory and comes back to our hook from there cannot be passed by calling that function.
// Its first instructions as they are in the file, in memory of our own, then a jump behind the patch: that is the same function.
#define PR_CLEAN_HEAD 32
static int32_t DiskCode(const void* fn, uint8_t* out, DWORD len) {  // code without relocations in it: PrMovableLen lets no address through
    HMODULE m = NULL;
    wchar_t path[MAX_PATH];
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 h;
    IMAGE_SECTION_HEADER secs[96];
    const IMAGE_NT_HEADERS64* nt;
    const IMAGE_SECTION_HEADER* s;
    uint64_t rva;
    HANDLE f;
    DWORD n;
    int32_t ok = 0;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)fn, &m) || !m) return 0;
    n = GetModuleFileNameW(m, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    nt = (const IMAGE_NT_HEADERS64*)((const uint8_t*)m + ((const IMAGE_DOS_HEADER*)m)->e_lfanew);
    rva = (uint64_t)((const uint8_t*)fn - (const uint8_t*)m);
    if (DiskRead(f, 0, &dos, sizeof dos) && dos.e_magic == IMAGE_DOS_SIGNATURE && DiskRead(f, (uint64_t)dos.e_lfanew, &h, sizeof h) &&
        h.Signature == IMAGE_NT_SIGNATURE && h.FileHeader.TimeDateStamp == nt->FileHeader.TimeDateStamp &&
        h.OptionalHeader.SizeOfImage == nt->OptionalHeader.SizeOfImage && h.FileHeader.NumberOfSections <= 96 &&
        DiskRead(f, (uint64_t)dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + h.FileHeader.SizeOfOptionalHeader, secs,
                 (DWORD)(h.FileHeader.NumberOfSections * sizeof secs[0]))) {
        s = DiskSection(secs, h.FileHeader.NumberOfSections, rva, len, 1);
        ok = s && DiskRead(f, (uint64_t)s->PointerToRawData + (rva - s->VirtualAddress), out, len);
    }
    CloseHandle(f);
    return ok;
}
static void* CleanMake(void* fn) {  // fn itself when it is not patched, or when the copy cannot be proven
    uint8_t disk[PR_CLEAN_HEAD];
    const uint8_t* const mem = (const uint8_t*)fn;
    uint8_t* page;
    uint32_t need = 0, len;
    DWORD old;
    if (!DiskCode(fn, disk, sizeof disk)) return fn;
    for (uint32_t i = 0; i < sizeof disk; ++i)
        if (mem[i] != disk[i]) need = i + 1;
    if (!need) return fn;
    len = PrMovableLen(disk, sizeof disk, need < 14 ? 14 : need);  // 14: the longest jump, should the patch change
    if (!len) len = PrMovableLen(disk, sizeof disk, need);
    page = len ? VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE) : NULL;
    if (!page) return fn;
    memcpy(page, disk, len);
    page[len] = 0xFF;  // jmp [rip + 0]
    page[len + 1] = 0x25;
    memset(page + len + 2, 0, 4);
    *(UNALIGNED uint64_t*)(page + len + 6) = (uint64_t)(uintptr_t)(mem + len);
    if (!VirtualProtect(page, 64, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(page, 0, MEM_RELEASE);
        return fn;
    }
    FlushInstructionCache(GetCurrentProcess(), page, 64);
    return page;
}
