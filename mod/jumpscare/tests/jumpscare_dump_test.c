// jumpscare_dump_test.c - offline proof that every address Jumpscare uses resolves by pattern on a decrypted dump. No game.
//   jumpscare_dump_test DUMP_EXE [DUMP_EXE...]
// Per dump: map by section headers, GrInit, the check spots of shared/code_ready.h, GrVerify, then every Jumpscare RVA resolves
// and the byte checks the DLL makes before trusting an address (pump call site, world ray head, event-scene head, online check)
// all hold. Exit 0 = PASS.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
#include "../js_menu_sig.h"

static void TLog(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); putchar('\n'); }

static uint8_t* ReadAll(const char* p, size_t* n) {
    FILE* f = fopen(p, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = (uint8_t*)malloc(*n); if (b && fread(b, 1, *n, f) != *n) { free(b); b = 0; }
    fclose(f); return b;
}
static uint32_t MapInto(uint8_t* img, uint32_t cap, const uint8_t* f, size_t n) {
    const IMAGE_DOS_HEADER* d = (const IMAGE_DOS_HEADER*)f;
    if (n < 0x400 || d->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(f + d->e_lfanew);
    const uint32_t soi = nt->OptionalHeader.SizeOfImage;
    if (soi > cap) return 0;
    memcpy(img, f, nt->OptionalHeader.SizeOfHeaders);
    const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {
        size_t raw = sh[k].SizeOfRawData, at = sh[k].PointerToRawData;
        if (at >= n) continue;
        if (at + raw > n) raw = n - at;
        if (raw > sh[k].Misc.VirtualSize && sh[k].Misc.VirtualSize) raw = sh[k].Misc.VirtualSize;
        if (sh[k].VirtualAddress + raw > soi) raw = soi - sh[k].VirtualAddress;
        memcpy(img + sh[k].VirtualAddress, f + at, raw);
    }
    return soi;
}

// every RVA jumpscare.c / jumpscare_game.h / common/boss_spawn.h / common/scene_read.h / game_readers.h use on its path
static const uint32_t kAll[] = {0x56529C, 0x1C0C5E0, 0x134314, 0x133440, 0x45B9E60, 0x3F9E58, 0x1C1DF80, 0x45B9E40, 0x681E9C,
                                0x4745348, 0x4759910, 0x45B9E58, 0x45BA21C, 0x2BC5DC, 0x19BB08, 0x45B9E50, 0xDA7C0, 0x85930};

static int OneDump(const char* path) {
    size_t nd = 0;
    uint8_t* dump = ReadAll(path, &nd);
    if (!dump) { printf("FAIL: cannot read %s\n", path); return 1; }
    const uint32_t cap = 0x8000000;
    uint8_t* img = (uint8_t*)VirtualAlloc(0, cap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!img || !MapInto(img, cap, dump, nd)) { puts("FAIL: map"); return 1; }
    free(dump);
    const uintptr_t B = (uintptr_t)img;
    for (int i = 0; i < GR_COUNT; ++i) g_gr_cache[i] = 0;  // second dump: resolve again, not from the first one's cache
    GrInit(B, TLog);
    g_gr_mod = "Jumpscare";
    int fails = 0;
    int spots = 0;
    for (int i = 0; i < N3CR_SPOTS; ++i) spots += GrCwFind(0, n3cr_spots[i]);
    const int bad = GrVerify();
    printf("%s: known build %d, check spots %d of %d, GrVerify %d of %d missing\n", path, g_gr_known, spots, N3CR_SPOTS, bad, GR_COUNT);
    if (spots != N3CR_SPOTS) ++fails;
    for (size_t i = 0; i < sizeof kAll / sizeof kAll[0]; ++i) {
        const uint32_t r = Grva(kAll[i]);
        if (!r) { printf("FAIL: %X not resolved\n", kAll[i]); ++fails; }
    }
    // pump call site: 56529C is a rel32 call (N3PumpChain only chains an E8)
    const uint32_t rp = Grva(0x56529C);
    const int pump = rp && img[rp] == 0xE8;
    // world ray head (JsRay)
    static const uint8_t ray[16] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x4C};
    const uint32_t rr = Grva(0x19BB08);
    const int rayOk = rr && !memcmp(img + rr, ray, sizeof ray);
    // event scene head (N3EventSceneCheck)
    const uint32_t re = Grva(0xDA7C0);
    const int ev = re && !memcmp(img + re, "\x48\x8B\x0D", 3) && !memcmp(img + re + 7, "\x48\x85\xC9\x0F\x85", 5);
    // online check (N3OnlineCheck)
    static const uint8_t k2[13] = {0x48, 0x85, 0xC0, 0x74, 0x08, 0x83, 0x78, 0x34, 0x01, 0x0F, 0x94, 0xC0, 0xC3};
    const uint32_t ro = Grva(0x85930);
    const int on = ro && !memcmp(img + ro, "\x48\x8B\x05", 3) && !memcmp(img + ro + 7, k2, sizeof k2);
    // world global sits inside the image, past .text
    const uint32_t rw = Grva(0x45B9E50);
    const int wOk = rw && rw > rp && rw < cap;
    printf("  checks: pump E8 %d, world ray head %d, event-scene head %d, online check %d, world global %X %d\n", pump, rayOk, ev, on, rw, wOk);
    if (!pump || !rayOk || !ev || !on || !wOk) ++fails;
    // own menu signal (js_menu_sig.h, no EngineFix): both getters unique, and each one's rip-relative global lands inside the image
    const uintptr_t ma = JsMenuSigFind(kJsMenuAPat), mb = JsMenuSigFind(kJsMenuBPat);
    int32_t da = 0, db = 0;
    if (ma) memcpy(&da, (const void*)(ma + 9), 4);
    if (mb) memcpy(&db, (const void*)(mb + 3), 4);
    const int64_t ga = ma ? (int64_t)(ma - B) + 13 + da : 0, gb = mb ? (int64_t)(mb - B) + 7 + db : 0;
    // getter A loads the screen global the arena code knows as 45C84A8 (rvas.json): the same slot on this build
    const int menuOk = ma && mb && ga > 0 && ga < (int64_t)cap && gb > 0 && gb < (int64_t)cap && ga == (int64_t)Grva(0x45C84A8);
    printf("  own menu signal: getter A %X (global %llX), getter B %X (global %llX): %s\n", ma ? (unsigned)(ma - B) : 0, (long long)ga,
           mb ? (unsigned)(mb - B) : 0, (long long)gb, menuOk ? "ok" : "FAIL");
    if (!menuOk) ++fails;
    VirtualFree(img, 0, MEM_RELEASE);
    return fails;
}

int main(int argc, char** argv) {
    if (argc < 2) { puts("usage: jumpscare_dump_test DUMP_EXE [DUMP_EXE...]"); return 2; }
    int fails = 0;
    for (int i = 1; i < argc; ++i) fails += OneDump(argv[i]);
    puts(fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
