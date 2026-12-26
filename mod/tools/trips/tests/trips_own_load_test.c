// trips_own_load_test.c - trips_own_load_calc.h on the game's own code (arguments: dumps, raw = mapped; one that is missing is skipped): everything is found
// on every version, the load is the load and never a save, and one changed byte anywhere in what it reads is "not there". No game code runs.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../trips_own_load_calc.h"
#include "../../../common/tests/dump_file.h"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static const char kAuto[] = "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 8B 00 80 B8 84 00 00 00";  // common/rvas_gen.h, 5B635C
static void Dump(const char* path, uint32_t wantLoad, uint32_t wantAuto) {
    FILE* f = DumpOpen(path); if (!f) return;
    fseek(f, 0, SEEK_END); const size_t n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t* d = (uint8_t*)malloc(n); CHECK(d && fread(d, 1, n, f) == n); fclose(f); if (!d) return;
    uint32_t pe, lo, sz; uint64_t base; uint16_t opt; memcpy(&pe, d + 0x3C, 4); memcpy(&base, d + pe + 0x30, 8); memcpy(&opt, d + pe + 0x14, 2); const uint8_t* const sec = d + pe + 0x18 + opt; memcpy(&sz, sec + 8, 4); memcpy(&lo, sec + 12, 4);
    const uint8_t *const c0 = d + lo, *const c1 = c0 + sz, *a = 0; int autos = 0;
    for (const uint8_t* p = c0; p + 64 < c1; ++p) if (p[0] == 0x48 && p[1] == 0x83 && p[2] == 0xEC && p[3] == 0x28 && N3PsMatch(p, c1, kAuto)) { a = p; ++autos; }
    OlCalls o, q; const char* no = OlFind(d, d + n, c0, c1, base, a, &o); CHECK(autos == 1 && !no);
    if (no) { printf("  %s: not there: %s\n", path, no); free(d); return; }
    printf("  %s: title %X alloc %X request %X ingame %X save %X mgr %X, load is %u, the autosave %u\n", path, (unsigned)(o.title - d), (unsigned)(o.alloc - d), (unsigned)(o.request - d), (unsigned)(o.ingame - d), (unsigned)(o.save - d), (unsigned)(o.mgr - d), o.load, o.autosave);
    CHECK(o.load == wantLoad && o.autosave == wantAuto && o.load != o.autosave && o.ingame[0] == 0x48 && o.ingame[1] == 0x89 && o.ingame[-1] == 0xCC);
    // one byte changed: another mod's hook, another version. Never half of it
#define BAD(at, v) do { uint8_t* const p_ = (uint8_t*)(at); const uint8_t k_ = *p_; *p_ = (uint8_t)(v); const char* w_ = OlFind(d, d + n, c0, c1, base, a, &q); CHECK(w_ && !q.title && !q.load); *p_ = k_; } while (0)
    BAD(o.title, 0xE9); BAD(o.title + 8, 2); BAD(o.title + 72, 0x90); BAD(o.ingame, 0xE9); BAD(o.ingame + 4, 9); BAD(a + 0x36 - 0, a[0x36] ^ 1);
    { const uint8_t* p = c0; for (; p + 8 < c1; ++p) if (N3PsMatch(p, c1, kOlStep) && p[-5] == 0xE8 && N3PsCall(p - 5, 1) == o.save) break; CHECK(p + 8 < c1);
      BAD(p + 3, 8); BAD(p - 1, p[-1] ^ 1); BAD(p - 6, p[-6] ^ 1);  // the step, the call, the reason
      int t = 0; for (int i = 6; i < 40 && !t; ++i) if ((p[-i] == 0xBA && p[1 - i] == o.load) || (p[-i] == 0x8D && p[1 - i] == 0x56)) t = i; CHECK(t); }
    CHECK(OlFind(d, d + n, c0, c1, base, 0, &q) && OlFind(d, d + n, c0, c1, base + 0x1000, a, &q) && !OlFind(d, d + n, c0, c1, base, a, &q) && !memcmp(&o, &q, sizeof o));
    free(d);
}
int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) Dump(argv[i], strstr(argv[i], "baseline") ? 3 : 4, strstr(argv[i], "baseline") ? 2 : 3);
    printf("%s trips_own_load_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}
