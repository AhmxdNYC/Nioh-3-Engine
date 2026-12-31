// grverify_dump_test.c - offline proof for #204525 item 1 (Weather dead all session on DLC2). No game.
//   grverify_dump_test ENC_EXE DUMP_EXE new   Weather's boot order: GrInit, no check spot of shared/code_ready.h on the
//                                              encrypted image and nothing cached, decrypted bytes appear, all spots, GrVerify,
//                                              then the 4 Weather RVAs resolve and the hook site bytes check out.
//   grverify_dump_test ENC_EXE DUMP_EXE old   the old order: Grva() while .text is still encrypted must still be found later (it was 0 for good).
//   grverify_dump_test - DUMP_EXE new         no encrypted exe: map the dump only (ready check, GrVerify, RVAs).
// The image is mapped by section headers (file -> VirtualAddress), so a dump with PointerToRawData == VirtualAddress works too.
// Exit 0 = PASS.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"

static void TLog(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); putchar('\n'); }

static int Spots(void) { int n = 0; for (int i = 0; i < N3CR_SPOTS; ++i) n += GrCwFind(0, n3cr_spots[i]); return n; }
static uint8_t* ReadAll(const char* p, size_t* n) {
    FILE* f = fopen(p, "rb"); if (!f) return 0;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = (uint8_t*)malloc(*n); if (b && fread(b, 1, *n, f) != *n) { free(b); b = 0; }
    fclose(f); return b;
}
// map file sections into img (SizeOfImage bytes, already allocated); returns SizeOfImage or 0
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
// copy only the executable sections' bytes of the decrypted dump (what SteamStub does to .text)
static void DecryptFrom(uint8_t* img, const uint8_t* f, size_t n) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(f + ((const IMAGE_DOS_HEADER*)f)->e_lfanew);
    const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {
        if (!(sh[k].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        size_t raw = sh[k].SizeOfRawData, at = sh[k].PointerToRawData;
        if (at >= n) continue;
        if (at + raw > n) raw = n - at;
        if (raw > sh[k].Misc.VirtualSize && sh[k].Misc.VirtualSize) raw = sh[k].Misc.VirtualSize;
        memcpy(img + sh[k].VirtualAddress, f + at, raw);
    }
}

int main(int argc, char** argv) {
    if (argc < 4) { puts("usage: grverify_dump_test ENC_EXE|- DUMP_EXE new|old"); return 2; }
    const int oldOrder = !strcmp(argv[3], "old");
    size_t nd = 0, ne = 0;
    uint8_t* dump = ReadAll(argv[2], &nd);
    uint8_t* enc = strcmp(argv[1], "-") ? ReadAll(argv[1], &ne) : 0;
    if (!dump) { printf("FAIL: cannot read %s\n", argv[2]); return 1; }
    const uint32_t cap = 0x8000000;
    uint8_t* img = (uint8_t*)VirtualAlloc(0, cap, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!img || !MapInto(img, cap, enc ? enc : dump, enc ? ne : nd)) { puts("FAIL: map"); return 1; }
    const uintptr_t B = (uintptr_t)img;
    GrInit(B, TLog);
    g_gr_mod = "Weather";
    printf("image %s, known build %d, %d exec sections\n", enc ? "ENCRYPTED exe" : "dump", g_gr_known, g_gr_nexec);
    int fails = 0;
    if (enc) {
        if (oldOrder) {
            const uint32_t early = Grva(0x39B67D);  // what the old worker did on its first loop pass
            DecryptFrom(img, dump, nd);
            Sleep(40);
            const uint32_t late = Grva(0x39B67D);
            GrVerify();
            printf("OLD ORDER: Grva(39B67D) before decrypt %X, after decrypt %X, after GrVerify %X -> %s\n", early, late, Grva(0x39B67D),
                   Grva(0x39B67D) ? "resolved" : "STUCK AT 0 (the #204525 bug)");
            return !early && late && Grva(0x39B67D) == late ? 0 : 1;
        }
        const int r0 = Spots();
        const int i0 = GrIndex(0x39B67D), i1 = GrIndex(0x39BEA4);
        printf("encrypted: %d check spots (want 0), cache 39B67D %ld 39BEA4 %ld (want 0 0 = nothing cached)\n", r0, g_gr_cache[i0], g_gr_cache[i1]);
        if (r0 || g_gr_cache[i0] || g_gr_cache[i1]) ++fails;
        DecryptFrom(img, dump, nd);
    }
    const DWORD t0 = GetTickCount();
    const int r1 = Spots();
    printf("decrypted: %d of %d check spots [%lu ms]\n", r1, N3CR_SPOTS, (unsigned long)(GetTickCount() - t0));
    if (r1 != N3CR_SPOTS) ++fails;
    const int bad = GrVerify();
    printf("GrVerify: %d entries missing of %d\n", bad, GR_COUNT);
    const uint32_t rS = Grva(0x39B67D), rT = Grva(0x39BEA4), rE = Grva(0xDA7C0), rG = Grva(0x4751490);
    printf("Weather RVAs: 39B67D -> %X, 39BEA4 -> %X, DA7C0 -> %X, 4751490 -> %X\n", rS, rT, rE, rG);
    if (!rS || !rT || !rE || !rG) { ++fails; puts("FAIL: a Weather RVA is not resolved"); }
    else {
        const uint8_t* site = img + rS;
        int32_t rel = 0; memcpy(&rel, site + 1, 4);
        const int call = site[0] == 0xE8 && (uintptr_t)(site + 5) + rel == B + rT;
        const int pre = !memcmp(site - 3, "\x48\x8B\xCE", 3);
        const int tgt = !memcmp(img + rT, "\x48\x83\xEC\x28\x48\x8B\xD1\x48\x8B\x0D", 10);
        const int ev = !memcmp(img + rE, "\x48\x8B\x0D", 3) && !memcmp(img + rE + 7, "\x48\x85\xC9\x0F\x85", 5);
        printf("hook checks (what WxHookInstall tests): call site->target %d, mov rcx,rsi %d, target prologue %d, event-scene sig %d\n", call, pre, tgt, ev);
        if (!call || !pre || !tgt || !ev) ++fails;
    }
    puts(fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
