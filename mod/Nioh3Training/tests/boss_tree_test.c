// TASK #154225: [BossTree] edited boss behaviour trees (src/boss_ai/boss_tree.h). No game access. Build + run (asserts on, -O0):
//   py -m ziglang cc -target x86_64-windows-gnu -O0 -fms-extensions -Xclang -fasync-exceptions tests/boss_tree_test.c -o %TEMP%/bt.exe && %TEMP%/bt.exe
// (1) CRC32 = zlib's; ini Edit parse.
// (2) KTBT walk of a synthetic tree that has every field kind (name, name2, debug string, extra array, a node with 130 values = the
//     parser's read 128 + skip path); BtPayloadOf finds the payload inside a TB1G file.
// (3) BtParseWith against a fake native parser that reads like 0x257F68 (vt+0x20 / vt+0x10 only) on a fake game stream with its own
//     vtable and a trailer after the tree: stock (no edit), EDITED (hash + base CRC match), base CRC mismatch, truncated stream, not
//     KTBT. Every path returns what the native parse of the right bytes returns and leaves the game stream exactly at the tree's end.
// (4) BtInstall end to end on a fake image (B moved so B+257F68 / B+71F1B0 are fake sites with the real v2.02 prologue bytes): ini +
//     edit file loaded, both trampolines execute, the purpose hook tags the tree with the character, 71F1B0's agent==0 early return works.
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
static uintptr_t B;
static uintptr_t Grva(uintptr_t rva) { return rva; }
static char g_dir[MAX_PATH];
static char g_last[512]; static int g_nlog;
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); ++g_nlog; printf("  log: %s\n", g_last); }
static int Nioh3Training_BossName(uint32_t chr, char* out, int cap) { if (chr != 22178) return 0; snprintf(out, (size_t)cap, "Yamagata"); return 1; }
#include "../../training/boss_ai/boss_tree.h"

// ---- synthetic tree ----
static uint8_t T[4096]; static size_t TN; static size_t g_off42;
static void P32(uint32_t v) { memcpy(T + TN, &v, 4); TN += 4; }
#define HASH 0xCE07590Du
static void BuildTree(void) {
    TN = 0;
    memcpy(T, "KTBT", 4); TN = 4; P32(1); P32(HASH); P32(0); P32(4);
    P32(0x14); P32(0xF3836309); P32(0x11111111); P32(0x5555); P32((uint32_t)-1); P32(1); P32(0);                   // #0 Root
    P32(0x1C); P32(0x2252B2CB); P32(0x2222); P32(0xABCD); P32(0); P32(2); P32(10);                    // #1 ConditionDecorator, name2, array
    { const uint32_t v[10] = {0, 1, 0, 1, 2, 0, 0x4A2D, 0, 1, 17}; for (int i = 0; i < 10; ++i) P32(v[i]); }
    P32(2); P32(5); P32(7);
    P32(0x07); P32(0x77885BC0); P32(0x3333); P32(1); P32(0); P32(1); g_off42 = TN; P32(42); P32(3); memcpy(T + TN, "abc", 3); TN += 3;  // #2 leaf + dbg
    P32(0x15); P32(0xAD8D2C5D); P32(0x4444); P32(0x6666); P32(1); P32(0); P32(130); for (uint32_t i = 0; i < 130; ++i) P32(i);                 // #3 130 values
}

// ---- fake game stream (own layout + vtable: proves only slots 2 / 4 are used) ----
typedef struct { void* const* vt; uint64_t pad[3]; const uint8_t* d; size_t n, pos; int reads, skips; } GameStream;
static size_t GsRead(void* self, void* buf, size_t off, size_t n) {
    GameStream* g = (GameStream*)self; size_t k = g->n - g->pos; if (n < k) k = n;
    memcpy((uint8_t*)buf + off, g->d + g->pos, k); g->pos += k; ++g->reads; return k;
}
static size_t GsSkip(void* self, size_t n) { GameStream* g = (GameStream*)self; size_t k = g->n - g->pos; if (n < k) k = n; g->pos += k; ++g->skips; return k; }
static size_t GsBad(void* self) { (void)self; assert(!"unused game stream slot called"); return 0; }
static void* const g_gs_vt[8] = {(void*)GsBad, (void*)GsBad, (void*)GsSkip, (void*)GsBad, (void*)GsRead, (void*)GsBad, (void*)GsBad, (void*)GsBad};
static void GsInit(GameStream* g, const uint8_t* d, size_t n) { memset(g, 0, sizeof *g); g->vt = g_gs_vt; g->d = d; g->n = n; }

// ---- fake native parser: same reads as 0x257F68 (head 16, count, per node: flags, kind, [name], [name2], parent, cap, n,
// min(n,128) values read + rest skipped, [len <= 255 + string], [m: m > 128 fails]). Result = hash ^ sum of the values it read. ----
static int g_fake_calls;
static size_t R(void* s, void* b, size_t n) { return BtSRead(s, b, 0, n); }
static void* FakeParse(void* mgr, void* s) {
    ++g_fake_calls; (void)mgr;
    uint8_t h[16]; uint32_t cnt, u, v[128], sum = 0;
    if (!s || R(s, h, 16) != 16 || memcmp(h, "KTBT", 4) || R(s, &cnt, 4) != 4) return 0;
    for (uint32_t i = 0; i < cnt; ++i) {
        uint32_t fl, n;
        if (R(s, &fl, 4) != 4 || R(s, &u, 4) != 4) return 0;
        if ((fl & 4) && R(s, &u, 4) != 4) return 0;
        if ((fl & 0x10) && R(s, &u, 4) != 4) return 0;
        if (R(s, &u, 4) != 4 || R(s, &u, 4) != 4 || R(s, &n, 4) != 4) return 0;
        const uint32_t rd = n > 128 ? 128 : n;
        if (R(s, v, (size_t)rd * 4) != (size_t)rd * 4) return 0;
        for (uint32_t k = 0; k < rd; ++k) sum += v[k];
        if (n > 128) BtSSkip(s, (size_t)(n - 128) * 4);
        if (fl & 2) { char str[256]; if (R(s, &u, 4) != 4 || u > 255 || R(s, str, u) != u) return 0; }
        if (fl & 8) { if (R(s, &u, 4) != 4) return 0; const uint32_t m = u > 128 ? 128 : u; if (R(s, v, (size_t)m * 4) != (size_t)m * 4 || u > 128) return 0; }
    }
    return (void*)(uintptr_t)(0x100000000ull | (BtRd32(h + 8) ^ sum));
}
static void* Direct(const uint8_t* d, size_t n) { GameStream g; GsInit(&g, d, n); return FakeParse(0, &g); }

int main(void) {
    assert(BtCrc32(0, (const uint8_t*)"123456789", 9) == 0xCBF43926u);
    assert(BtCrc32(BtCrc32(0, (const uint8_t*)"1234", 4), (const uint8_t*)"56789", 5) == 0xCBF43926u);
    uint32_t h[8], c[8];
    assert(BtParseEdits("", h, c, 8) == 0 && BtParseEdits(0, h, c, 8) == 0 && BtParseEdits("  ", h, c, 8) == 0);
    assert(BtParseEdits("CE07590D:1234ABCD", h, c, 8) == 1 && h[0] == 0xCE07590D && c[0] == 0x1234ABCD);
    assert(BtParseEdits("0x1:0x2, 3:4 ;5:6\r\n", h, c, 8) == 3 && h[2] == 5 && c[2] == 6);
    assert(BtParseEdits("CE07590D", h, c, 8) == -1 && BtParseEdits("x:1", h, c, 8) == -1 && BtParseEdits("1:2z", h, c, 8) == -1);
    assert(BtParseEdits("1:2,3:4", h, c, 1) == -1);
    printf("crc + ini parse: ok\n");

    BuildTree();
    const uint32_t base = BtCrc32(0, T, TN);
    {   BtMem m; BtMemInit(&m, T, TN); BtBuf b = {0};
        assert(BtBufRead(&m, &b, 16) && BtWalkRest(&m, &b) == 4 && b.n == TN && !memcmp(b.p, T, TN)); free(b.p);
        for (size_t cut = 0; cut < TN; cut += 7) {  // every truncation fails without reading past the end
            BtMemInit(&m, T, cut); BtBuf c2 = {0};
            const long r = BtBufRead(&m, &c2, 16) ? BtWalkRest(&m, &c2) : -1;
            assert(r == -1 && c2.n == cut); free(c2.p);
        }
        uint8_t f[sizeof T + 64]; memcpy(f, "TB1G1000\0\0\0\0ITBG0000", 20); memcpy(f + 20, T, TN); memcpy(f + 20 + TN, "TAIL", 4);
        size_t at, len; uint32_t hh;
        assert(BtPayloadOf(f, 20 + TN + 4, &at, &len, &hh) == 4 && at == 20 && len == TN && hh == HASH);
        assert(BtPayloadOf(f, 20 + TN - 1, &at, &len, &hh) == -1);
        assert(BtPayloadOf((const uint8_t*)"TB1G no tree here", 17, &at, &len, &hh) == -1);
    }
    printf("walk: ok (%zu payload bytes, crc %08X)\n", TN, base);

    // edited payload: leaf #2 value 42 -> 7
    static uint8_t E[sizeof T]; memcpy(E, T, TN); { const uint32_t seven = 7; memcpy(E + g_off42, &seven, 4); }
    BtEdit ed = {HASH, base, BtCrc32(0, E, TN), E, TN, 4};
    // game stream = tree + trailer; every path must stop exactly at the trailer
    static uint8_t G[sizeof T + 16]; memcpy(G, T, TN); memcpy(G + TN, "NEXTSECTION00000", 16);
    void* stock = Direct(T, TN); void* edited = Direct(E, TN);
    assert(stock && edited && stock != edited);
    uint32_t hash, crc; long nodes; int oc; GameStream g;
    GsInit(&g, G, TN + 16);
    assert(BtParseWith(FakeParse, 0, &g, 0, 0, &hash, &crc, &nodes, &oc) == stock && oc == BT_STOCK && g.pos == TN);
    assert(hash == HASH && nodes == 4 && g.skips == 1);  // the skip (values 128..129) went to the game stream
    GsInit(&g, G, TN + 16);
    assert(BtParseWith(FakeParse, 0, &g, &ed, 1, &hash, &crc, &nodes, &oc) == edited && oc == BT_EDITED && g.pos == TN && crc == base && nodes == 4);
    BtEdit other = ed; other.hash = HASH + 1;  // edit for another tree: stock passthrough
    GsInit(&g, G, TN + 16);
    assert(BtParseWith(FakeParse, 0, &g, &other, 1, &hash, &crc, &nodes, &oc) == stock && oc == BT_STOCK && g.pos == TN);
    BtEdit wrong = ed; wrong.base_crc ^= 1;  // stock tree differs from the one the edit was made from
    GsInit(&g, G, TN + 16);
    assert(BtParseWith(FakeParse, 0, &g, &wrong, 1, &hash, &crc, &nodes, &oc) == stock && oc == BT_BASE_MISMATCH && g.pos == TN);
    for (size_t cut = 0; cut < TN; cut += 5) {  // truncated game stream: same result as the native parse of the same bytes
        void* want = Direct(T, cut);
        GsInit(&g, G, cut); assert(BtParseWith(FakeParse, 0, &g, &ed, 1, &hash, &crc, &nodes, &oc) == want && g.pos == cut);
        assert(cut < 16 ? oc == BT_STOCK : oc == BT_SHORT);
        GsInit(&g, G, cut); assert(BtParseWith(FakeParse, 0, &g, 0, 0, &hash, &crc, &nodes, &oc) == want && oc == BT_STOCK && g.pos == cut);
    }
    static uint8_t X[64]; memcpy(X, "XTBT", 4); memcpy(X + 8, &(uint32_t){HASH}, 4);  // not KTBT: native rejects after its first read
    GsInit(&g, X, 64); assert(BtParseWith(FakeParse, 0, &g, &ed, 1, &hash, &crc, &nodes, &oc) == 0 && oc == BT_STOCK && g.pos == 16);
    assert(BtParseWith(FakeParse, 0, 0, &ed, 1, &hash, &crc, &nodes, &oc) == 0);
    assert(g_bt_badslot == 0);
    printf("parse paths: ok\n");

    // ---- (4) BtInstall on a fake image ----
    const size_t span = 0x71F1B0 - 0x257F68 + 0x1000;
    uint8_t* img = (uint8_t*)VirtualAlloc(0, span, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    assert(img); memset(img, 0xCC, span);
    B = (uintptr_t)img - 0x257F68;
    uint8_t* ps = img;  // 257F68: real 16-byte prologue + lea rbp / sub rsp, call FakeParse, unwind
    {   uint8_t* p = ps;
        const uint8_t pro[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
                               0x48, 0x8D, 0xAC, 0x24, 0x10, 0xFB, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0xF0, 0x05, 0x00, 0x00};
        memcpy(p, pro, sizeof pro); p += sizeof pro;
        *p++ = 0x48; *p++ = 0xB8; uint64_t fp = (uint64_t)FakeParse; memcpy(p, &fp, 8); p += 8; *p++ = 0xFF; *p++ = 0xD0;  // call rax
        const uint8_t epi[] = {0x48, 0x81, 0xC4, 0xF0, 0x05, 0x00, 0x00, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0x5E, 0x5D,
                               0x48, 0x8B, 0x5C, 0x24, 0x18, 0xC3};
        memcpy(p, epi, sizeof epi);
    }
    uint8_t* us = img + (0x71F1B0 - 0x257F68);  // 71F1B0: real 12 bytes (je -> +0x926), then sub rsp,28; call FakePurpose; add rsp,28; ret
    {   memcpy(us, kBtPurposePro, 12); uint8_t* p = us + 12;
        *p++ = 0x48; *p++ = 0x83; *p++ = 0xEC; *p++ = 0x28;
        extern void FakePurpose(void*, void*, uint32_t);
        *p++ = 0x48; *p++ = 0xB8; uint64_t fp = (uint64_t)FakePurpose; memcpy(p, &fp, 8); p += 8; *p++ = 0xFF; *p++ = 0xD0;
        *p++ = 0x48; *p++ = 0x83; *p++ = 0xC4; *p++ = 0x28; *p++ = 0xC3;
        us[BT_PURPOSE_RET] = 0xC3;  // native early return (agent == 0)
    }
    GetTempPathA(sizeof g_dir, g_dir); strcat(g_dir, "bt_test_154225"); CreateDirectoryA(g_dir, 0);
    char ini[MAX_PATH], tf[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\t.ini", g_dir); snprintf(tf, sizeof tf, "%s\\Nioh3Training_tree_%08X.tb1g", g_dir, HASH);
    { FILE* f = fopen(tf, "wb"); fwrite("TB1G1000\0\0\0\0ITBG0000", 1, 20, f); fwrite(E, 1, TN, f); fclose(f); }
    // off path (default, TASK #154480): Log = 0 and an empty Edit (written out, and also no [BossTree] section at all) -> state -1,
    // nothing patched: both sites keep their native bytes and the parser site still parses stock through FakeParse.
    {   static uint8_t ps0[64], us0[64]; memcpy(ps0, ps, sizeof ps0); memcpy(us0, us, sizeof us0);
        const char* offs[2] = {"[BossTree]\r\nLog = 0\r\nEdit =\r\n", "[Other]\r\nX = 1\r\n"};
        for (int k = 0; k < 2; ++k) {
            { FILE* f = fopen(ini, "wb"); fputs(offs[k], f); fclose(f); }
            g_bt_state = 0; g_bt_pstate = 0; g_bt_nedits = 0;
            assert(BtInstall(ini) == 0 && g_bt_state == -1 && g_bt_pstate == 0 && g_bt_nedits == 0 && !g_bt_log && strstr(g_last, "BTREE: off"));
            assert(!memcmp(ps, ps0, sizeof ps0) && !memcmp(us, us0, sizeof us0) && !g_bt_orig && !g_bt_porig);
            assert(BtInstall(ini) == 0 && !memcmp(ps, ps0, sizeof ps0));  // a second call stays off, still unpatched
            GsInit(&g, T, TN); const int c0 = g_fake_calls;
            assert(((BtParseFn)ps)(0, &g) == Direct(T, TN) && g_fake_calls == c0 + 2 && g.pos == TN);  // native only (+1 for Direct)
        }
        g_bt_state = 0;
        printf("off path (Log 0, empty Edit / no section): nothing patched: ok\n");
    }
    { FILE* f = fopen(ini, "wb"); fprintf(f, "[BossTree]\r\nLog = 1\r\nEdit = %08X:%08X, DEADBEEF:1\r\n", HASH, base); fclose(f); }
    assert(BtInstall(ini) == 1 && g_bt_nedits == 1 && g_bt_pstate == 1 && strstr(g_last, "parser hooked"));
    assert(!memcmp(ps, "\x48\xB8", 2) && !memcmp(us, "\x48\xB8", 2));  // both entries patched
    GsInit(&g, G, TN + 16);
    assert(((BtParseFn)ps)(0, &g) == edited && g.pos == TN && strstr(g_last, "EDITED"));
    // purpose hook: the parse inside it is tagged with the character; agent 0 takes the native early return
    extern GameStream* g_pstream;
    GameStream g2; GsInit(&g2, G, TN + 16); g_pstream = &g2;
    ((BtPurposeFn)us)(0, (void*)0x1234, 22178);
    assert(g2.pos == TN && strstr(g_last, "purpose tree of chr 22178 (Yamagata)") && strstr(g_last, "EDITED"));
    const int before = g_fake_calls;
    ((BtPurposeFn)us)(0, 0, 22178);
    assert(g_fake_calls == before);
    // stock tree through the hooked site: one log line per new hash, stock result
    static uint8_t S[sizeof T]; memcpy(S, T, TN); { const uint32_t h2 = HASH + 5; memcpy(S + 8, &h2, 4); }
    GsInit(&g, S, TN); const int nl = g_nlog;
    assert(((BtParseFn)ps)(0, &g) == Direct(S, TN) && g_nlog == nl + 1 && strstr(g_last, "-> stock"));
    GsInit(&g, S, TN); assert(((BtParseFn)ps)(0, &g) == Direct(S, TN) && g_nlog == nl + 1);  // logged once
    // per-boss line: tree A def = the edited tree object itself, B def = a wrapper whose 2nd qword is the stock tree, C empty, ctx unknown
    {   static uint64_t ai[0x2000 / 8], wrap[4], junk[4]; static uint8_t plans[2 * 0x44];
        wrap[1] = (uint64_t)(uintptr_t)Direct(S, TN);
        for (int k = 0; k < (int)sizeof plans; ++k) plans[k] = (uint8_t)(k * 7 + 1);
        ai[0x1FE0 / 8] = (uint64_t)(uintptr_t)plans; ((uint8_t*)ai)[0x1FF8] = 2;
        ai[0x28 / 8] = (uint64_t)(uintptr_t)edited; ai[0x38 / 8] = (uint64_t)(uintptr_t)wrap; ai[0x60 / 8] = (uint64_t)(uintptr_t)junk;
        ((int*)ai)[0x1424 / 4] = 0;
        BtLogBoss((uint64_t)(uintptr_t)ai, 22178, "Yamagata");
        assert(strstr(g_last, "BTREE boss Yamagata (chr 22178)") && strstr(g_last, "tree A def +0x28 CE07590D ctx +0x60 0")
               && strstr(g_last, "B def +0x38 CE075912 (via [p+8k])") && strstr(g_last, "C def +0x48 empty") && strstr(g_last, "+0x1424 = 0"));
        {   char want[40]; snprintf(want, sizeof want, "| plans 2 crc %08X", BtCrc32(0, plans, sizeof plans)); assert(strstr(g_last, want)); }
        const int nl2 = g_nlog; BtLogBoss((uint64_t)(uintptr_t)ai, 22178, "Yamagata"); assert(g_nlog == nl2);  // once per agent
        static uint64_t ai2[0x2000 / 8]; BtLogBoss((uint64_t)(uintptr_t)ai2, 1, "x"); assert(g_nlog == nl2);  // trees not built yet: silent
    }
    // TASK #160037: a summon's agent gets chr 0 from the Training side (no slot / Boss Match / fight row). The per-boss line must carry the
    // chr the game passed to 71F1B0 for that agent (Ninja Yoki logs #10305: 597530 and 530144), with no summon special case.
    {   static uint64_t s1[0x2000 / 8], s2[0x2000 / 8]; static uint64_t dummy; s1[0x28 / 8] = s2[0x28 / 8] = (uint64_t)(uintptr_t)&dummy;
        GsInit(&g, T, TN); g_pstream = &g; ((BtPurposeFn)us)(0, s1, 597530);
        GsInit(&g, T, TN); g_pstream = &g; ((BtPurposeFn)us)(0, s2, 530144);
        BtLogBoss((uint64_t)(uintptr_t)s1, 0, "boss on the HP bar"); assert(strstr(g_last, "(chr 597530)") && !strstr(g_last, "chr 0)"));
        BtLogBoss((uint64_t)(uintptr_t)s2, 0, "boss on the HP bar"); assert(strstr(g_last, "(chr 530144)"));
        static uint64_t s3[0x2000 / 8]; s3[0x28 / 8] = (uint64_t)(uintptr_t)&dummy;  // no purpose call seen: caller's chr stays
        BtLogBoss((uint64_t)(uintptr_t)s3, 22178, "Yamagata"); assert(strstr(g_last, "BTREE boss Yamagata (chr 22178)"));
        static uint64_t s4[0x2000 / 8]; s4[0x28 / 8] = (uint64_t)(uintptr_t)&dummy; GsInit(&g, T, TN); g_pstream = &g;
        ((BtPurposeFn)us)(0, s4, 22178); BtLogBoss((uint64_t)(uintptr_t)s4, 0, "x"); assert(strstr(g_last, "BTREE boss Yamagata (chr 22178)"));
        // TASK #160333 (ACTLOG chr 0 in a native Boss Match, pc #160333): ACTLOG takes the actor's chr the same way. Purpose-hook chr of the brain
        // first, then the actor's spawn-record chr, then the arena fallback; never the 0 fallback when the game named the actor.
        assert(BtActorChr((uint64_t)(uintptr_t)s1, 745563, 0) == 597530);   // hook saw the agent: its chr wins over the record
        assert(BtActorChr((uint64_t)(uintptr_t)s3, 745563, 0) == 745563);   // no purpose call (hook off): spawn record chr
        assert(BtActorChr(0, 745563, 22178) == 745563);                       // no brain read: record beats the arena guess
        assert(BtActorChr((uint64_t)(uintptr_t)s3, 0, 22178) == 22178);      // nothing from the game: arena chr as before
        assert(BtActorChr(0, 0, 0) == 0);
    }
    DeleteFileA(tf); DeleteFileA(ini); RemoveDirectoryA(g_dir);
    printf("install + trampolines: ok\nALL OK\n");
    return 0;
}
GameStream* g_pstream;
void FakePurpose(void* mgr, void* agent, uint32_t chr) { (void)agent; (void)chr; ((BtParseFn)(B + 0x257F68))(mgr, g_pstream); }
