// writer_calls_test.c - common/writer_calls.h: every way the game writes a save backup is found, or nothing starts. On a made-up exe, then on the
// game's own code (arguments: dumps, raw = mapped; one that is missing is skipped). No game code runs, no save is touched.
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "../writer_calls.h"
#include "dump_file.h"

static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t* g_b; static uint32_t g_size;
static void Code(uint32_t at, const char* pat) { WcPat p; WcParse(pat, &p); memcpy(g_b + at, p.b, p.n); }
static void To(uint32_t at, uint32_t n, uint32_t to) { const uint32_t r = to - (at + n + 4); memcpy(g_b + at + n, &r, 4); }
static int Find(uint32_t a, uint32_t b, WcCalls* w) { return WcFind((uintptr_t)g_b, a, b, w); }

// one more way to reach a function, put over unused bytes for one question
static void Extra(uint32_t at, uint32_t to, uint32_t l1, uint32_t l2, const char* what) {
    static const struct { uint8_t op[3]; uint32_t n; } k[5] = {{{0xE8}, 1}, {{0xE9}, 1}, {{0x0F, 0x85}, 2}, {{0x8D, 0x0D}, 2}, {{0x0F, 0x84}, 2}};
    for (int i = 0; i < 5; ++i) {
        uint8_t was[8]; WcCalls w; memcpy(was, g_b + at, 8);
        memcpy(g_b + at, k[i].op, k[i].n); To(at, k[i].n, to);
        const int r = Find(l1, l2, &w);
        if (r || w.at != at || !w.why) printf("  %s, form %d: %d at %X (%s)\n", what, i, r, w.at, w.why ? w.why : "-");
        CHECK(!r && w.at == at && w.why);
        memcpy(g_b + at, was, 8);
    }
}
// the same questions for the made-up exe and for every dump
static void Ask(uint32_t l1, uint32_t l2, uint32_t spare, int newer) {
    WcCalls w, o; uint8_t was[8];
    CHECK(Find(l1, l2, &o) && !o.why && o.writer && !!o.rollFn == newer && !!o.restoreFn == newer && !!o.roll[0] == newer && !!o.roll[1] == newer && !!o.restore == newer);
    if (!o.writer) return;
    Extra(spare, o.writer, l1, l2, "writer");
    if (newer) { Extra(spare, o.rollFn, l1, l2, "rolling"); Extra(spare, o.restoreFn, l1, l2, "restore"); }
    // another mod holds some or all of the calls already: the same places
    const uint32_t c[5] = {l1, l2, o.roll[0], o.roll[1], o.restore}; uint8_t s[5][5];
    for (int m = 1; m < 32; m += m < 4 ? 1 : 9) {
        for (int i = 0; i < 5; ++i) if (c[i]) { memcpy(s[i], g_b + c[i], 5); if (m >> i & 1) To(c[i], 1, g_size + 0x10000u + (uint32_t)i * 16); }
        CHECK(Find(l1, l2, &w) && w.roll[0] == o.roll[0] && w.roll[1] == o.roll[1] && w.restore == o.restore);
        for (int i = 0; i < 5; ++i) if (c[i]) memcpy(g_b + c[i], s[i], 5);
    }
    // a changed function or call: refused, never "there are none"
    const uint32_t bad[6] = {o.writer + 25, l1, o.rollFn ? o.rollFn + 12 : 0, o.restoreFn ? o.restoreFn + 12 : 0, o.roll[1] ? o.roll[1] + 6 : 0, o.restore ? o.restore + 6 : 0};
    for (int i = 0; i < 6; ++i) if (bad[i]) { was[0] = g_b[bad[i]]; g_b[bad[i]] ^= 0x55; const int r = Find(l1, l2, &w); CHECK(!r && w.why); if (r) printf("  changed byte %d not seen\n", i); g_b[bad[i]] = was[0]; }
    CHECK(!Find(0, l2, &w) && !Find(l1, 0, &w));
    memcpy(was, g_b + l1, 5); To(l1, 1, spare); CHECK(!Find(l1, l2, &w)); memcpy(g_b + l1, was, 5);
    CHECK(Find(l1, l2, &w) && !memcmp(&w, &o, sizeof w));
}
static void MadeUp(int newer) {
    g_size = 0x10000; g_b = (uint8_t*)VirtualAlloc(0, g_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!g_b) { ++g_f; return; }
    ((IMAGE_DOS_HEADER*)g_b)->e_lfanew = 0x80;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(g_b + 0x80); IMAGE_SECTION_HEADER* s; uint32_t* f = (uint32_t*)(g_b + 0x9000);
    nt->FileHeader.NumberOfSections = 1; nt->FileHeader.SizeOfOptionalHeader = sizeof nt->OptionalHeader; nt->OptionalHeader.SizeOfImage = g_size;
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION].VirtualAddress = 0x9000; nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION].Size = 24;
    s = IMAGE_FIRST_SECTION(nt); s->VirtualAddress = 0x1000; s->Misc.VirtualSize = 0x4000; s->Characteristics = IMAGE_SCN_MEM_EXECUTE;
    memset(g_b + 0x1000, 0xCC, 0x4000);
    f[0] = 0x3000; f[1] = 0x3100; f[3] = 0x3200; f[4] = 0x3300;
    Code(0x2000, newer ? WC_WRITER_3 : WC_WRITER_2);
    g_b[0x1100] = g_b[0x1200] = 0xE8; To(0x1100, 1, 0x2000); To(0x1200, 1, 0x2000);
    if (newer) {
        Code(0x3000, WC_ROLL_FN); Code(0x3200, WC_RESTORE_FN); To(0x3000 + 60, 2, 0x3090); To(0x3200 + 58, 1, 0x4000);
        for (uint32_t i = 0; i < 6; ++i) { const uint32_t a = i < 2 ? 0x3060 + i * 8 : 0x3260 + i * 8; g_b[a] = 0xE8; To(a, 1, 0x2000); }
        Code(0x130F, WC_ROLL_CALL); To(0x130F, 1, 0x3000); Code(0x1340, WC_ROLL_CALL); To(0x1340, 1, 0x3000); Code(0x1400, WC_RESTORE_CALL); To(0x1400, 1, 0x3200);
    }
    Ask(0x1100, 0x1200, 0x1800, newer);
    if (newer) { WcCalls w; f[3] = f[4] = 0; CHECK(!Find(0x1100, 0x1200, &w)); }  // which function a call is in is not known
    VirtualFree(g_b, 0, MEM_RELEASE);
}
static uint32_t One(const char* pat) {  // the only place of a pattern in the exe's code
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(g_b + ((IMAGE_DOS_HEADER*)g_b)->e_lfanew); const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    WcPat p; uint32_t at = 0; int n = 0; WcParse(pat, &p);
    for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) if (s[k].Characteristics & IMAGE_SCN_MEM_EXECUTE)
        for (uint32_t a = s[k].VirtualAddress, e = a + s[k].Misc.VirtualSize; a < e; ++a) if (g_b[a] == p.b[0] && WcIs(g_b + a, g_b + e, &p)) { at = a; ++n; }
    CHECK(n == 1); return n == 1 ? at : 0;
}
static void Dump(const char* path) {
    FILE* f = DumpOpen(path); if (!f) return;
    fseek(f, 0, SEEK_END); g_size = (uint32_t)ftell(f); rewind(f);
    g_b = (uint8_t*)VirtualAlloc(0, g_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!g_b || fread(g_b, 1, g_size, f) != g_size) { ++g_f; printf("FAIL: %s not read\n", path); fclose(f); return; }
    fclose(f);
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(g_b + ((IMAGE_DOS_HEADER*)g_b)->e_lfanew); const uint64_t base = nt->OptionalHeader.ImageBase;
    g_size = nt->OptionalHeader.SizeOfImage;
    const uint32_t l1 = One("E8 ?? ?? ?? ?? 4D 8B C7 49 8B D6 48 8B CE E8 ?? ?? ?? ?? 48 8B 07 49 8B D6 48 8B CF FF 50 58 B0 01 EB 02 32 C0");
    const uint32_t l2 = One("E8 ?? ?? ?? ?? 48 8B 8C 24 50 04 00 00 48 33 CC E8 ?? ?? ?? ?? 48 8B 9C 24 98 04 00 00 48 81 C4 60 04 00 00 5F 5E 5D C3");
    const int newer = nt->FileHeader.TimeDateStamp >= 0x6B1FC343; WcCalls w; const DWORD t0 = GetTickCount(); const int r = Find(l1, l2, &w); const DWORD ms = GetTickCount() - t0;
    printf("  %s: %s; writer %X, rolling %X (%X %X), restore %X (%X), %lu ms\n", path, r ? "ok" : w.why, w.writer, w.rollFn, w.roll[0], w.roll[1], w.restoreFn, w.restore, ms);
    // the two calls at a load: the bytes they write (r14, r15 = size) are the SAVEDATA.BIN the same function has just read, and the old BACKUP.BIN is
    // deleted before. Holding only the call would leave no BACKUP.BIN; the holds let it through.
    const uint32_t fn1 = WcFunction((uintptr_t)g_b, nt, l1); uint32_t save = 0, read = 0, back = 0; WcPat rd, arg; CHECK(fn1 && l1 - fn1 < 0x300);
    WcParse("4D 8B C7 48 8D 4C 24 50 48 8B D0 E8 ?? ?? ?? ?? 84 C0 0F 84", &rd);  // read(path, buf, size), and out if it failed: nothing is deleted then
    WcParse("4D 8B CF 48 8D 8D ?? ?? ?? ?? 4D 8B C6", &arg);                      // write(folder, name, r14 = buf, r15 = size)
    for (uint32_t a = fn1; fn1 && a < l1; ++a) {
        if (WcIs(g_b + a, g_b + l1, &rd)) read = a;
        if ((g_b[a] & 0xFB) != 0x48 || g_b[a + 1] != 0x8D || (g_b[a + 2] & 0xC7) != 5) continue;
        int32_t rel; memcpy(&rel, g_b + a + 3, 4); const uint32_t at = a + 7 + (uint32_t)rel; if (at >= g_size - 128) continue;
        const wchar_t* t = (const wchar_t*)(g_b + at); size_t k = 0; while (k < 63 && t[k]) ++k;
        if (k >= 12 && k < 63 && !wcscmp(t + k - 12, L"SAVEDATA.BIN")) save = a;
        if (k == 10 && !wcscmp(t, L"BACKUP.BIN")) back = a;
    }
    CHECK(save && save < read && read < back && back < l1 && (WcIs(g_b + l1 - 13, g_b + l1, &arg) || WcIs(g_b + l1 - 16, g_b + l1, &arg)));
    { int32_t rel; memcpy(&rel, g_b + l1 + 15, 4); CHECK(l1 + 19 + (uint32_t)rel == WcFunction((uintptr_t)g_b, nt, l2)); }  // then the other folder, the same buf and size
    // nothing reaches them through a stored address either
    int stored = 0; for (uint32_t a = 0; a + 8 <= g_size; a += 8) { const uint64_t q = *(uint64_t*)(g_b + a) - base; stored += q && (q == w.writer || q == w.rollFn || q == w.restoreFn); }
    CHECK(!stored);
    if (newer && r) {  // what the answers mean: "failed" is looked at once, the rolling backup's answer by nobody (mov rax, [r14] overwrites it)
        const uint32_t up = One("E8 ?? ?? ?? ?? 49 8B 06 48 8B D6 49 8B CE FF 50 58 F6 DB 1B C0 F7 D0 83 E0 0C"); int32_t rel; memcpy(&rel, g_b + up + 1, 4);
        const uint32_t fn = up + 5 + (uint32_t)rel; CHECK(fn && fn == WcFunction((uintptr_t)g_b, nt, w.roll[0]) && fn == WcFunction((uintptr_t)g_b, nt, w.roll[1]));
    }
    Ask(l1, l2, 0x1800, newer);  // any place will do: put back after each question
    VirtualFree(g_b, 0, MEM_RELEASE);
}
int main(int argc, char** argv) {
    MadeUp(0); MadeUp(1);
    for (int i = 1; i < argc; ++i) Dump(argv[i]);
    printf("%s writer_calls_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}
