// iatshim_test.cpp - IATS offline proof on a fake PE image (no game; #180786). Build -O0 -UNDEBUG (asserts are CHECKs anyway).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "../src/iatshim.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

namespace {
uint8_t g_loaderCode[256];   // pretend module exporting IsUltimateASILoader
uint8_t g_otherHook[16];     // another mod's hook
uint8_t g_real[16][16];      // "kernel32" addresses
struct Ctx { int stores = 0; int fail = 0; };
bool IsLoader(const void* t, void*) { return t >= g_loaderCode && t < g_loaderCode + sizeof g_loaderCode; }
void* Resolve(const char* n, void*) {
    static const char* names[] = {"Sleep", "AcquireSRWLockExclusive", "GetSystemTimeAsFileTime", "GetCurrentProcessId", "CreateEventW", "CreateEventA", "GetSystemInfo", "CreateFileW", "LoadLibraryW"};
    for (int i = 0; i < 9; ++i) if (!strcmp(names[i], n)) return g_real[i];
    return nullptr;
}
bool Store(void** slot, void* v, void* c) { auto x = (Ctx*)c; if (x->fail) return false; *slot = v; ++x->stores; return true; }

struct Img {
    std::vector<uint8_t> b = std::vector<uint8_t>(0x2000);
    uint32_t iat = 0x800, ilt = 0x600, names = 0x1000;
    uint32_t put(uint32_t& at, const char* s, bool hint) { uint32_t r = at; if (hint) { at += 2; } memcpy(&b[at], s, strlen(s) + 1); at += (uint32_t)strlen(s) + 1; return r; }
};
}  // namespace

int main() {
    Img im;
    auto dos = (IMAGE_DOS_HEADER*)&im.b[0];
    dos->e_magic = IMAGE_DOS_SIGNATURE; dos->e_lfanew = 0x40;
    auto nt = (IMAGE_NT_HEADERS64*)&im.b[0x40];
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress = 0x400;
    // descriptors: KERNEL32.dll, USER32.dll (also exports a "Sleep" by name: must never be touched), terminator
    auto d = (IMAGE_IMPORT_DESCRIPTOR*)&im.b[0x400];
    uint32_t nameAt = 0x1000;
    uint32_t k32name = nameAt; memcpy(&im.b[nameAt], "KERNEL32.dll", 13); nameAt += 16;
    uint32_t u32name = nameAt; memcpy(&im.b[nameAt], "USER32.dll", 11); nameAt += 16;
    const char* k32[] = {"Sleep", "CreateFileW", "AcquireSRWLockExclusive", "LoadLibraryW", "CreateEventW", "GetSystemInfo"};
    // slots: 0 Sleep(loader) 1 CreateFileW(loader, not wanted) 2 AcquireSRW(other hook) 3 LoadLibraryW(loader, not wanted)
    //        4 CreateEventW(loader) 5 GetSystemInfo(already real) ; then an ordinal import
    d[0].Name = k32name; d[0].OriginalFirstThunk = 0x600; d[0].FirstThunk = 0x800;
    auto ilt = (IMAGE_THUNK_DATA64*)&im.b[0x600];
    auto iat = (void**)&im.b[0x800];
    for (int i = 0; i < 6; ++i) { uint32_t at = nameAt; im.put(at, k32[i], true); ilt[i].u1.AddressOfData = nameAt; nameAt = (at + 3) & ~3u; }
    ilt[6].u1.Ordinal = IMAGE_ORDINAL_FLAG64 | 5;  // by ordinal: skipped
    void* const loaderPtr[] = {g_loaderCode + 0, g_loaderCode + 16, g_otherHook, g_loaderCode + 32, g_loaderCode + 48, g_real[6]};
    // the image is a plain buffer: set pointers as absolute values in the slots
    for (int i = 0; i < 6; ++i) iat[i] = loaderPtr[i];
    iat[6] = g_loaderCode + 64;
    d[1].Name = u32name; d[1].OriginalFirstThunk = 0x700; d[1].FirstThunk = 0x900;
    auto ilt2 = (IMAGE_THUNK_DATA64*)&im.b[0x700];
    auto iat2 = (void**)&im.b[0x900];
    { uint32_t at = nameAt; im.put(at, "Sleep", true); ilt2[0].u1.AddressOfData = nameAt; nameAt = (at + 3) & ~3u; }
    iat2[0] = g_loaderCode + 80;

    Ctx cx;
    iatshim::Hooks h;
    h.isLoaderCode = &IsLoader; h.resolve = &Resolve; h.store = &Store; h.ctx = &cx;
    iatshim::Result r = iatshim::Undo(im.b.data(), h);
    CHECK(r.found == 4);     // Sleep, AcquireSRWLockExclusive, CreateEventW, GetSystemInfo (CreateFileW / LoadLibraryW not wanted)
    CHECK(r.shimmed == 2);   // Sleep, CreateEventW
    CHECK(r.patched == 2 && r.failed == 0 && cx.stores == 2);
    CHECK(iat[0] == (void*)g_real[0]);        // Sleep restored
    CHECK(iat[1] == (void*)(g_loaderCode + 16));  // CreateFileW: loader slot, never touched
    CHECK(iat[2] == (void*)g_otherHook);      // AcquireSRW pointing at another hook: left alone
    CHECK(iat[3] == (void*)(g_loaderCode + 32));  // LoadLibraryW: never touched
    CHECK(iat[4] == (void*)g_real[4]);        // CreateEventW restored
    CHECK(iat[5] == (void*)g_real[6]);        // already real: unchanged
    CHECK(iat[6] == (void*)(g_loaderCode + 64));  // ordinal import
    CHECK(iat2[0] == (void*)(g_loaderCode + 80)); // USER32 "Sleep": different DLL

    // #914 live switch: the two restored slots were recorded; off puts the loader shims back, on the real pointers again
    CHECK(iatshim::g_nrecs == 2);
    auto plain = [](void** slot, void* v, void*) -> bool { *slot = v; return true; };
    CHECK(iatshim::Live(false, plain) == 2 && iat[0] == loaderPtr[0] && iat[4] == loaderPtr[4]);
    CHECK(iat[2] == (void*)g_otherHook && iat[1] == (void*)(g_loaderCode + 16));  // other slots untouched
    CHECK(iatshim::Live(true, plain) == 2 && iat[0] == (void*)g_real[0] && iat[4] == (void*)g_real[4]);
    // record only (IATS = 0 with LiveCtl on): found and recorded, slot unchanged, no store
    iat[0] = loaderPtr[0];
    Ctx c5; h.ctx = &c5;
    r = iatshim::Undo(im.b.data(), h, false);
    CHECK(r.shimmed == 1 && r.patched == 0 && c5.stores == 0 && iat[0] == loaderPtr[0] && iatshim::g_nrecs == 3);
    iat[0] = (void*)g_real[0];

    // second run: nothing left to do (idempotent)
    Ctx c2;
    h.ctx = &c2;
    r = iatshim::Undo(im.b.data(), h);
    CHECK(r.shimmed == 0 && r.patched == 0 && c2.stores == 0);

    // store failure: slot stays shimmed, counted as failed
    iat[0] = g_loaderCode;
    Ctx c3; c3.fail = 1; h.ctx = &c3;
    r = iatshim::Undo(im.b.data(), h);
    CHECK(r.shimmed == 1 && r.patched == 0 && r.failed == 1 && iat[0] == (void*)g_loaderCode);

    // resolve failure (name unknown to kernel32): also untouched
    iat[0] = g_loaderCode; Ctx c4; h.ctx = &c4; h.resolve = [](const char*, void*) -> void* { return nullptr; };
    r = iatshim::Undo(im.b.data(), h);
    CHECK(r.failed == 1 && iat[0] == (void*)g_loaderCode);

    // garbage image / missing hooks change nothing
    std::vector<uint8_t> junk(64, 0xCC);
    r = iatshim::Undo(junk.data(), h); CHECK(r.found == 0);
    iatshim::Hooks none; r = iatshim::Undo(im.b.data(), none); CHECK(r.found == 0);

    // real hooks on the running process: a kernel32 pointer is not loader code; store round-trips on a RW page
    CHECK(!iatshim::RealIsLoaderCode((const void*)&Sleep, nullptr));
    CHECK(iatshim::RealResolve("Sleep", nullptr) != nullptr && iatshim::RealResolve("NoSuchExport", nullptr) == nullptr);
    void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READONLY);
    CHECK(page && iatshim::RealStore((void**)page, (void*)0x1234, nullptr) && *(void**)page == (void*)0x1234);
    MEMORY_BASIC_INFORMATION mbi; VirtualQuery(page, &mbi, sizeof mbi);
    CHECK(mbi.Protect == PAGE_READONLY);  // protection restored

    puts(g_fail ? "FAILED" : "ALL OK");
    return g_fail ? 1 : 0;
}
