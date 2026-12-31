// missing_boss_test.c - "Not in this game version" (common/dlc_read.h, chr_present.h, dlc_text.h) on made-up tables in this process, laid out as the
// game's: a mission / character that is not there, a table that cannot be read or is not the one this code knows, a half-filled one.
//   py -m ziglang cc -target x86_64-windows-gnu -mcx16 -fms-extensions -Xclang -fasync-exceptions -Wall missing_boss_test.c -o missing_boss_test.exe
// Optional: <file with the mission ids of a real game version> <file with the ids to look up>, one a line: prints the ones that are missing.
#include <stdio.h>
#include "../chr_present.h"
static int checks, fails;
#define CHECK(c) do { ++checks; if (!(c)) { ++fails; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
enum { CAP = 389, MAXM = 200, CHRS = 300 };
static struct { uint32_t magic, count; uint8_t row[MAXM][0x198]; } tab;
static uint32_t slots[CAP][2];
static struct { uint32_t pad, empty; uint64_t begin, end; } map;
static uint64_t dm[0x40], root[0x200], gdata;
static uint32_t Hash(uint32_t id, uint32_t mul) { const uint32_t h = (id * mul) & 0x7FFFFFFFu, c = h ^ (h >> 11); return (((c << 15) + c) & 0x7FFFFFFFu) % CAP; }
static void Table(const uint32_t* id, int n, int filled, uint32_t mul) {
    memset(&tab, 0, sizeof tab); tab.magic = 0x20042200u; tab.count = (uint32_t)n;
    for (int i = 0; i < CAP; ++i) { slots[i][0] = 0xFFFFFFFFu; slots[i][1] = 0; }
    for (int i = 0; i < n; ++i) tab.row[i][0x160] = (uint8_t)(i % 10);
    for (int i = 0; i < filled; ++i) { uint32_t s = Hash(id[i], mul); while (slots[s][0] != 0xFFFFFFFFu) s = (s + 1) % CAP; slots[s][0] = id[i]; slots[s][1] = (uint32_t)i; }
    map.empty = 0xFFFFFFFFu; map.begin = (uint64_t)slots; map.end = (uint64_t)(slots + CAP);
    dm[0] = (uint64_t)&tab; dm[4] = (uint64_t)&map; root[0] = (uint64_t)dm; gdata = (uint64_t)root;
}
static struct { uint32_t magic, count; uint8_t row[CHRS][0x39C]; } chr398, chr39c;
static uint64_t wrap[1];
static void Chars(void* t, uint32_t stride, int withYamagata) {
    uint32_t* const h = (uint32_t*)t; uint8_t* const r = (uint8_t*)t + 8;
    h[0] = SCN_MAGIC; h[1] = CHRS;
    for (uint32_t i = 0; i < CHRS; ++i) { const uint32_t id = i == 77 && withYamagata ? 307259u : 500000u - i * 7u, nid = (1u << 22) + i + 1; memcpy(r + i * stride + 0x64, &id, 4); memcpy(r + i * stride + 0xA0, &nid, 4); }
    wrap[0] = (uint64_t)t;
}
static int Ids(const char* p, uint32_t* o, int cap) { FILE* f = fopen(p, "r"); int n = 0; char l[64]; if (!f) return 0; while (n < cap && fgets(l, sizeof l, f)) if ((o[n] = (uint32_t)strtoul(l, 0, 0)) != 0) ++n; fclose(f); return n; }
int main(int argc, char** argv) {
    static uint32_t id[MAXM]; const uintptr_t g = (uintptr_t)&gdata;
    for (int i = 0; i < 130; ++i) id[i] = 300u + (uint32_t)i * 487u % 60000u;
    // ---- missions ----
    CHECK(N3MissionEra(g, id[0]) == -1 && N3DlcBlockMission(g, id[0]) == 0);            // nothing loaded yet
    Table(id, 130, 130, 9);
    for (int i = 0; i < 130; ++i) CHECK(N3MissionEra(g, id[i]) == i % 10 && N3MissionRec(g, id[i]) == (uint64_t)tab.row[i]);
    CHECK(N3MissionEra(g, 0xF8CE) == N3_ERA_MISSING && N3MissionRec(g, 0xF8CE) == 0 && N3DlcBlockMission(g, 0xF8CE) == N3_BLOCK_NOT_IN_GAME);
    CHECK(N3DlcBlockMission(g, id[2]) == N3_BLOCK_NONE);
    CHECK(N3MissionEra(g, 0) == -1 && N3MissionEra(g, 307259u) == -1 && N3DlcBlockMission(g, 0) == 0 && N3MissionEra(0, 0xF8CE) == -1);
    { const uint64_t keep = map.begin; map.begin = 0; CHECK(N3MissionEra(g, 0xF8CE) == -1); map.begin = 0x7FFF00000000ull; map.end = map.begin + CAP * 8; CHECK(N3MissionEra(g, 0xF8CE) == -1 && N3DlcBlockMission(g, 0xF8CE) == 0); map.begin = keep; }
    Table(id, 130, 130, 11); map.empty = 0xFFFFFFFFu; tab.count = 129;                   // another hash: nothing is found where this code looks
    CHECK(N3MissionEra(g, 0xF8CE) == -1 && N3DlcBlockMission(g, 0xF8CE) == 0);
    Table(id, 131, 40, 9);                                                              // still being filled
    CHECK(N3MissionEra(g, id[100]) == -1 && N3MissionEra(g, id[3]) == 3);
    Table(id, 130, 130, 9);
    CHECK(N3MissionEra(g, 0xF8CE) == N3_ERA_MISSING);
    // ---- a character by his missions ----
    { const int own[] = {1, 1}, mix[] = {1, 0}, gone[] = {2, 2}, both[] = {2, 1};
      CHECK(N3BlockAll(own, 2) == 1 && N3BlockAll(mix, 2) == 0 && N3BlockAll(gone, 2) == 0 && N3BlockAll(both, 2) == 1 && N3BlockAll(own, 0) == 0 && N3BlockAll(own, -1) == 0);
      CHECK(N3ChrPresent(g, 307259u) == -1 && N3BlockChr(g, 161580u, gone, 2) == 0 && N3BlockChr(g, 307259u, own, 2) == 1); }  // no character table: as before
    // ---- characters, both row sizes ----
    static uint64_t root2[0x200]; uint64_t gd2 = 0; const uintptr_t g2 = (uintptr_t)&gd2;
    Chars(&chr398, 0x398, 1); root2[0x30] = (uint64_t)wrap; gd2 = (uint64_t)root2;
    Sleep(5100);                                                                        // a miss is looked up again after 5 s
    { const int gone[] = {2}, own[] = {1}, open[] = {0};
      CHECK(N3ChrPresent(g2, 307259u) == 1 && N3ChrPresent(g2, 500000u) == 1 && N3ChrPresent(g2, 500000u - 299u * 7u) == 1 && N3ChrPresent(g2, 161580u) == 0 && N3ChrPresent(g2, 0) == -1);
      CHECK(N3BlockChr(g2, 161580u, open, 1) == N3_BLOCK_NOT_IN_GAME && N3BlockChr(g2, 161580u, 0, 0) == N3_BLOCK_NOT_IN_GAME);
      CHECK(N3BlockChr(g2, 500000u, gone, 1) == 0 && N3BlockChr(g2, 500000u, own, 1) == 1 && N3BlockChr(g2, 500000u, 0, 0) == 0); }
    static uint64_t root3[0x200], wrap3[1]; uint64_t gd3 = (uint64_t)root3; Chars(&chr39c, 0x39C, 1); wrap3[0] = wrap[0]; root3[0x31] = (uint64_t)wrap3;
    Sleep(5100);
    CHECK(N3ChrPresent((uintptr_t)&gd3, 307259u) == 1 && N3ChrPresent((uintptr_t)&gd3, 499993u) == 1 && N3ChrPresent((uintptr_t)&gd3, 42u) == 0);
    CHECK(!strcmp(N3BlockWhy(2), "Not in this game version") && !strcmp(N3BlockWhy(1), "Buy DLC support Team Ninja!") && !*N3BlockWhy(0));
    if (argc > 2) {
        static uint32_t look[1000]; const int n = Ids(argv[1], id, MAXM), k = Ids(argv[2], look, 1000); int miss = 0;
        Table(id, n, n, 9);
        for (int i = 0; i < k; ++i) if (N3DlcBlockMission(g, look[i]) == N3_BLOCK_NOT_IN_GAME) { ++miss; printf("0x%X ", look[i]); }
        printf("\n%d missions, %d looked up, %d not in this game version\n", n, k, miss);
    }
    printf("missing_boss_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
