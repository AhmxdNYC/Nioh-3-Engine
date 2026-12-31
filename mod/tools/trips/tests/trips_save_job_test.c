// trips_save_job_test.c - trips_save_job.h on the game's own code (arguments: dumps, raw = mapped; a missing one is skipped): the save job is found on every
// version, the byte that is read is the one the game's tick waits for, and one changed byte is "not there". No game code runs. Exit 0 = PASS.
#include <stdio.h>
#include <stdlib.h>
#include "../trips_save_job.h"
#include "../../../common/writer_calls.h"
#include "../../../common/tests/dump_file.h"
static int g_n, g_f;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_f; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint32_t One(const uint8_t* d, uint32_t lo, uint32_t hi, const char* pat) { uint32_t f = 0; for (uint32_t i = lo; i < hi; ++i) if (SjIs(d + i, pat)) { if (f) return 0; f = i; } return f; }
static void Dump(const char* path, int rolls) {
    FILE* f = DumpOpen(path); if (!f) return;
    fseek(f, 0, SEEK_END); const uint32_t n = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t* d = (uint8_t*)malloc(n + 64); CHECK(d && fread(d, 1, n, f) == n); fclose(f); if (!d) return;
    uint32_t pe, sz, lo; uint16_t opt; memcpy(&pe, d + 0x3C, 4); memcpy(&opt, d + pe + 0x14, 2); memcpy(&sz, d + pe + 0x18 + opt + 8, 4); memcpy(&lo, d + pe + 0x18 + opt + 12, 4); const uint32_t hi = lo + sz - 64;
    const uint32_t a = One(d, lo, hi, "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 8B 00 80 B8 84 00 00 00");
    uint32_t w = One(d, lo, hi, "E8 ?? ?? ?? ?? 8A D8 33 C0 38 05 ?? ?? ?? ?? 75"); if (!w) w = One(d, lo, hi, "E8 ?? ?? ?? ?? 44 38 25 ?? ?? ?? ?? 8A D8 75 2C 44 38 A7 27");
    const uint32_t r = One(d, lo, hi, WC_ROLL_CALL) ? One(d, lo, hi, WC_ROLL_CALL) : 0; uint32_t roll = r;
    if (!roll && rolls) for (uint32_t i = lo; i < hi && !roll; ++i) if (SjIs(d + i, WC_ROLL_CALL)) roll = i;  // two of them: the first
    CHECK(a && w && !roll == !rolls);
    SjJob j, q; const int ok = SjFind(d, n, a, w, roll, &j); CHECK(ok); if (!ok) { printf("  %s: %s\n", path, j.why); free(d); return; }
    printf("  %s: manager +%X, busy +%X\n", path, j.mgr, j.busy);
    // the manager's tick: the job's own step, then "still busy? then nothing"; the very same byte
    uint32_t t = 0; int c = 0; for (uint32_t i = lo; i < hi; ++i) if (SjIs(d + i, "40 53 48 83 EC 30 83 79 10 00 48 8B D9 75 ?? 48 8B 09 E8 ?? ?? ?? ?? 48 8B 03 80 78 ?? 00")) { t = i; ++c; }
    CHECK(c == 1 && d[t + 28] == j.busy);
    // one byte changed anywhere on the way: never half of it
#define BAD(at, v) do { uint8_t* const p_ = d + (at); const uint8_t k_ = *p_; *p_ = (uint8_t)(v); CHECK(!SjFind(d, n, a, w, roll, &q) && q.why && !q.mgr && !q.busy); *p_ = k_; } while (0)
    const uint32_t m = SjAt(d, a, 0x50, "48 8B 0D"), req = SjTo(d, m + 19, n), e = SjAt(d, req, 0x70, "48 8B CE E8 ?? ?? ?? ?? 48 8B 5C 24 40"), enq = SjTo(d, e + 3, n), l = SjAt(d, enq, 0x70, "48 8D 4B 18");
    CHECK(m && req && e && enq && l); BAD(m + 7, 0xB9); BAD(m + 19, 0xE9); BAD(e + 3, 0xE9); BAD(enq, 0xE9); BAD(l + 3, 0x28); BAD(l + 7, 0x10);
    for (uint32_t i = 0; i < 0x40; ++i) if (d[enq + i] == j.busy && d[enq + i + 1] == 0 && d[enq + i + 2] == 0x0F) { BAD(enq + i, j.busy + 1); break; }  // another byte than the one the start sets
    if (roll) { CHECK(!SjFind(d, n, a, w, roll + 0x4000, &q) && !SjFind(d, n, a, w - 0x200, roll, &q)); }
    CHECK(!SjFind(d, n, 0, w, roll, &q) && !SjFind(d, n, a, 0, roll, &q) && SjFind(d, n, a, w, roll, &q) && q.mgr == j.mgr && q.busy == j.busy);
    free(d);
}
int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) Dump(argv[i], !strstr(argv[i], "baseline"));
    printf("%s trips_save_job_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    return g_f != 0;
}
