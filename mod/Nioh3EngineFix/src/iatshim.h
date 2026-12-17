// iatshim.h - IATS: undo the ASI loader's per-call shims on a few hot kernel32 imports ([Perf] IATS = 1 by default since #203269; #180786,
// notes\cpu-hotspots-ally.md section 9). Header-only so tests\iatshim_test.cpp can run it on a fake image.
// Ultimate ASI Loader (dinput8.dll) re-points some of the game's kernel32 IAT slots at its own wrappers (they exist for its
// file-overload / plugin machinery). Once every ASI is loaded, the slots below only add one extra call per Sleep / SRW acquire /
// time query. For each slot of the image's import directory whose name is in kNames (kernel32 imports only) AND whose current
// pointer lies inside a module that exports IsUltimateASILoader, the slot is set to what GetProcAddress(kernel32, name) returns
// (the pointer an unshimmed IAT holds). Slots that point anywhere else (another mod's hook, kernel32 itself) are left alone, and
// the file / LoadLibrary / GetProcAddress slots are not in kNames (the loader still needs those overloads).
// Slot RVAs are found by import name at run time (nothing hard-coded). Same behaviour as before except one call fewer per use.
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstring>

namespace iatshim {

inline constexpr const char* kNames[] = {"Sleep",         "AcquireSRWLockExclusive", "GetSystemTimeAsFileTime", "GetCurrentProcessId",
                                         "CreateEventW",  "CreateEventA",            "GetSystemInfo"};

struct Hooks {
    // true when `target` points into the ASI loader (a module exporting IsUltimateASILoader)
    bool (*isLoaderCode)(const void* target, void* ctx) = nullptr;
    // GetProcAddress(kernel32, name), or null
    void* (*resolve)(const char* name, void* ctx) = nullptr;
    // makes the slot writable, stores, restores; false on failure
    bool (*store)(void** slot, void* value, void* ctx) = nullptr;
    // one line per slot ("IATS: ..."), may be null
    void (*log)(const char* fmt, ...) = nullptr;
    void* ctx = nullptr;
};

struct Result {
    int found = 0;     // wanted names present in the import directory
    int shimmed = 0;   // slots that pointed into the loader
    int patched = 0;   // slots rewritten
    int failed = 0;    // shimmed slots we could not rewrite (no resolve / store failed)
};

inline bool Wanted(const char* n) {
    for (const char* w : kNames)
        if (!strcmp(w, n)) return true;
    return false;
}

// Slots Undo() found shimmed (slot, loader shim, real kernel32 pointer), for the live switch (#914 LiveCtl Tuning.IATS).
struct Rec {
    void** slot;
    void* shim;
    void* real;
};
inline Rec g_recs[16];
inline int g_nrecs = 0;
inline void Record(void** slot, void* shim, void* real) {
    if (g_nrecs < 16) g_recs[g_nrecs++] = {slot, shim, real};
}

// image = base of a loaded PE (memory layout). Returns counts; changes nothing when hooks.isLoaderCode is null.
// apply = false: find and record the shimmed slots (Live() can switch them later) but change nothing.
inline Result Undo(uint8_t* image, const Hooks& h, bool apply = true) {
    Result r;
    if (!image || !h.isLoaderCode || !h.resolve || !h.store) return r;
    auto dos = (const IMAGE_DOS_HEADER*)image;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return r;
    auto nt = (const IMAGE_NT_HEADERS64*)(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return r;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return r;
    for (auto d = (const IMAGE_IMPORT_DESCRIPTOR*)(image + dir.VirtualAddress); d->Name; ++d) {
        const char* dll = (const char*)(image + d->Name);
        if (_strnicmp(dll, "kernel32", 8) || (dll[8] != '.' && dll[8] != 0)) continue;  // KERNEL32.dll only
        auto ilt = (const IMAGE_THUNK_DATA64*)(image + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        auto iat = (void**)(image + d->FirstThunk);
        for (uint32_t k = 0; ilt[k].u1.AddressOfData; ++k) {
            if (IMAGE_SNAP_BY_ORDINAL64(ilt[k].u1.Ordinal)) continue;
            auto ibn = (const IMAGE_IMPORT_BY_NAME*)(image + (uint32_t)ilt[k].u1.AddressOfData);
            const char* name = (const char*)ibn->Name;
            if (!Wanted(name)) continue;
            ++r.found;
            void* cur = iat[k];
            if (!cur || !h.isLoaderCode(cur, h.ctx)) {
                if (h.log) h.log("IATS: %s slot RVA %X -> %p is not loader code, left alone", name, (unsigned)(d->FirstThunk + 8 * k), cur);
                continue;
            }
            ++r.shimmed;
            void* real = h.resolve(name, h.ctx);
            if (real && real != cur) Record(&iat[k], cur, real);
            if (!apply) {
                if (h.log) h.log("IATS: %s slot RVA %X -> %p (loader shim) recorded, left as is (IATS = 0)", name, (unsigned)(d->FirstThunk + 8 * k), cur);
                continue;
            }
            if (!real || real == cur || !h.store(&iat[k], real, h.ctx)) {
                ++r.failed;
                if (h.log) h.log("IATS: %s slot RVA %X -> %p (loader shim) NOT restored (real %p)", name, (unsigned)(d->FirstThunk + 8 * k), cur, real);
                continue;
            }
            ++r.patched;
            if (h.log) h.log("IATS: %s slot RVA %X: %p (loader shim) -> %p", name, (unsigned)(d->FirstThunk + 8 * k), cur, real);
        }
    }
    return r;
}

// ---- production hooks (the real loader / kernel32 / VirtualProtect) ----
inline bool RealIsLoaderCode(const void* target, void*) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)target, &m) || !m)
        return false;
    return GetProcAddress(m, "IsUltimateASILoader") != nullptr;
}
inline void* RealResolve(const char* name, void*) {
    HMODULE k = GetModuleHandleW(L"kernel32.dll");
    return k ? (void*)GetProcAddress(k, name) : nullptr;
}
inline bool RealStore(void** slot, void* value, void*) {
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(slot, value);
    DWORD tmp;
    VirtualProtect(slot, sizeof(void*), old, &tmp);
    return true;
}

// Live switch (fast-testing only): on = real kernel32 pointers in every recorded slot, off = the loader's shims back.
// Both are plain pointer stores into the IAT; a call in flight finishes through whichever pointer it already loaded.
// Returns the number of slots now in the asked state.
inline int Live(bool on, bool (*store)(void**, void*, void*)) {
    int n = 0;
    for (int i = 0; i < g_nrecs; ++i)
        if (store(g_recs[i].slot, on ? g_recs[i].real : g_recs[i].shim, nullptr)) ++n;
    return n;
}

}  // namespace iatshim
