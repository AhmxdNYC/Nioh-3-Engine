// trips_run_test.c - a run with another character in the player's place (trips_run_calc.h, trips_run_game.h): the rules, then the whole tool on the made-up
// game of trips_scroll_test.c with real files in a temp folder and a made-up character that is loaded from them. Whatever happens, his file is either
// untouched or holds exactly his character. LOCALAPPDATA points into the temp folder: no real save path is ever built. Exit 0 = PASS.
#define N3_SCROLL_GAME_ONLY
#include "trips_scroll_test.c"

// ---- a save: play time, a clock, level, money, items, gear, skills, ninjutsu, cores, clears, storehouse, then one large record up to the end
enum { SAVE = N3SV_HDR + N3SV_BODY, BLOCKS = 9 };
typedef struct { uint32_t time, clock, uses, slotId; uint8_t block[BLOCKS][96]; } Hero;
static const uint32_t kHash[BLOCKS] = {0x1001, 0x1002, 0x1003, 0x1004, 0x1005, 0x1006, 0x1007, 0x1008, 0x1009};
static uint8_t g_buf[SAVE]; static uint32_t g_rnd = 77;
static uint8_t* Rec(uint8_t* p, uint32_t hash, const void* d, uint32_t n) { memcpy(p, &hash, 4); memcpy(p + 4, &n, 4); if (d) memcpy(p + 8, d, n); return p + 8 + n; }
static void Plain(const Hero* h, uint8_t* s, const char* magic) {
    memset(s, 0, SAVE); memcpy(s, magic, 6); for (int i = 0x49; i < 0x89; ++i) s[i] = (uint8_t)((g_rnd = g_rnd * 1103515245u + 12345u) >> 16);  // new keys every time
    const uint32_t v = N3SV_VERSION, seed = g_rnd; memcpy(s + N3SV_HDR, &v, 4);
    uint8_t* p = s + N3SV_RECS; p = Rec(p, 0x0F01, &h->time, 4); p = Rec(p, 0x0F02, &h->clock, 4); p = Rec(p, 0x0F03, &h->slotId, 4);
    for (int i = 0; i < BLOCKS; ++i) p = Rec(p, kHash[i], h->block[i], 96);
    p = Rec(p, 0xBBFB81A6, &h->uses, 4); p = Rec(p, 0x0F05, 0, 1); p = Rec(p, 0x0F06, 0, (uint32_t)(s + N3SV_SEED - 5 - p - 8));
    memcpy(s + N3SV_SEED, &seed, 4); { const uint32_t c = N3SvChecksum(s); memcpy(s + N3SV_SEED + 4, &c, 4); }
}
static void Seal(const Hero* h, uint8_t* s) { Plain(h, s, "RNNUSR"); N3SvSeal(s, SAVE); }
static int Unseal(uint8_t* s, uint32_t n, Hero* h) {
    if (N3SvOpen(s, n) != N3SV_USER || !N3SvWhole(s, n)) return 0;
    const uint8_t* p = s + N3SV_RECS; memcpy(&h->time, p + 8, 4); memcpy(&h->clock, p + 20, 4); memcpy(&h->slotId, p + 32, 4); p += 36;
    for (int i = 0; i < BLOCKS; ++i, p += 104) memcpy(h->block[i], p + 8, 96);
    memcpy(&h->uses, p + 8, 4); return 1;
}
static int SameHero(const Hero* a, const Hero* b) { return !memcmp(a->block, b->block, sizeof a->block) && a->slotId == b->slotId; }

// ---- the rules
static void ToldReal(void* c, uint32_t rec, const RnRec* a, const RnRec* b, uint32_t off) { (void)c; (void)b; printf("  capture: record %u (%08X) from byte %u on\n", rec, a->hash, off); }
static int g_diffs; static void Told(void* c, uint32_t rec, const RnRec* a, const RnRec* b, uint32_t off) { (void)c; (void)rec; (void)a; (void)b; (void)off; ++g_diffs; }
// ---- 12-26, 10:00 AM: he left a run and landed on the title screen twice. The bytes are the real ones of the two saves that were compared (records 145, 151,
// 160 and 221 of 93843): one soul core use spent before the run, given back by the world start; one counter gone up by one because he struck after the load
typedef struct { uint8_t uses[4 + 200 * 232], bag[4 + 6 * 232], store[4 + 4 * 232], count[4 + 900 * 8], odd[4]; uint64_t num; } World;
static void WorldSave(const World* w, uint8_t* d) {
    memset(d, 0, SAVE); uint8_t* p = d + N3SV_RECS; p = Rec(p, 0x36F6C11E, w->count, sizeof w->count); p = Rec(p, 0xBBFB81A6, w->uses, sizeof w->uses); p = Rec(p, 0xE255E585, w->bag, sizeof w->bag);
    p = Rec(p, 0x7E3D5D38, w->store, sizeof w->store); p = Rec(p, 0x7BF6F8B4, &w->num, 8); p = Rec(p, 0xDB652E89, w->odd, 4); Rec(p, 0x78, 0, (uint32_t)(d + N3SV_SEED - 5 - p - 8));
}
static void Item(uint8_t* list, int at, uint16_t id, uint32_t n, uint64_t num) { uint8_t* e = list + 4 + at * 232; memset(e, 0, 232); memcpy(e, &id, 2); memcpy(e + 2, &id, 2); memcpy(e + 4, &n, 4); memcpy(e + 0x28, &num, 8); if (id) e[0xE0] = 16; }
static void WorldRules(void) {
    static uint8_t a[SAVE], b[SAVE]; static World w, v; RnResult r; const uint32_t size[4] = {200 * 232, 6 * 232, 4 * 232, 900}; uint64_t c = 8884;
    enum { NL = sizeof kRnLoad / sizeof kRnLoad[0] }; RnFree f = {3, {{0x5E7, 8}, {0xA70B, 5}, {0xF3EE, 0}}};
    memcpy(w.uses, &size[0], 4); memcpy(w.bag, &size[1], 4); memcpy(w.store, &size[2], 4); memcpy(w.count, &size[3], 4); memcpy(w.count + 4 + 159 * 8, &c, 8); w.num = 0x134BC9;
    Item(w.uses, 0, 0x9843, 1, 0x134B58); Item(w.uses, 1, 0x1111, 2, 0x134B59); Item(w.uses, 2, 0x2222, 2, 0x134B5A);
    Item(w.bag, 0, 0x5E7, 8, 850672); Item(w.bag, 1, 0xA70B, 8, 733); Item(w.bag, 2, 0xF3EE, 13, 731); Item(w.bag, 3, 0x7777, 4, 900);
    Item(w.store, 0, 0xF3EE, 448, 11747); Item(w.store, 1, 0x5E7, 10, 24013); Item(w.store, 2, 0x7777, 9, 901); WorldSave(&w, a);
#define AFTER (WorldSave(&v, b), RnSameIn(a, b, 0, 0, kRnLoad, NL, &f, 0, 0, &r))
#define START do { v = w; Item(v.uses, 0, 0x9843, 2, 0x134CAA); Item(v.uses, 1, 0x1111, 2, 0x134CAB); Item(v.uses, 2, 0x2222, 2, 0x134CAC); v.num = 0x134D19; } while (0)
#define COUNT(list, at, n) do { const uint32_t n_ = (n); memcpy(v.list + 4 + (at) * 232 + 4, &n_, 4); } while (0)
    START; CHECK(AFTER && r.excused == 2 && !r.differ);                                   // the first load of that morning
    c = 8885; memcpy(v.count + 4 + 159 * 8, &c, 8); CHECK(AFTER && r.counted == 1);       // and he struck once
    c = 8883; memcpy(v.count + 4 + 159 * 8, &c, 8); CHECK(!AFTER && r.differ == 1);       // a counter that fell
    START; v.odd[2] = 0x20; v.odd[3] = 0x41; CHECK(!AFTER && r.differ == 1);              // record 221: nobody knows what it is, so it counts
    // elixirs and ammo spent before the run: up to the free number, above it only what is gone from the storehouse
    Item(w.bag, 0, 0x5E7, 3, 850672); WorldSave(&w, a);
    START; COUNT(bag, 0, 8); CHECK(AFTER && r.topped == 1); START; COUNT(bag, 0, 9); CHECK(!AFTER && r.why); START; COUNT(bag, 0, 9); COUNT(store, 1, 9); CHECK(AFTER && r.topped == 2);
    START; COUNT(bag, 0, 10); COUNT(store, 1, 9); CHECK(!AFTER); START; COUNT(store, 1, 9); CHECK(!AFTER); START; COUNT(bag, 0, 2); CHECK(!AFTER); START; COUNT(store, 1, 11); CHECK(!AFTER);
    START; COUNT(bag, 0, 18); Item(v.store, 1, 0, 0, 0); CHECK(AFTER);                     // the storehouse's last ones
    START; COUNT(bag, 3, 5); CHECK(!AFTER); START; COUNT(bag, 3, 5); COUNT(store, 2, 8); CHECK(!AFTER);  // another item, never
    START; COUNT(bag, 0, 8); v.bag[4 + 100] ^= 1; CHECK(!AFTER); START; COUNT(bag, 0, 8); v.bag[4] ^= 1; CHECK(!AFTER);
    START; COUNT(bag, 0, 8); { WorldSave(&v, b); CHECK(!RnSame(a, b, 0, 0, kRnLoad, NL, 0, 0, &r)); }     // the free numbers are not known: strict
    Item(w.bag, 0, 0, 0, 0); WorldSave(&w, a); START; Item(v.bag, 0, 0x5E7, 8, 0x134CB0); CHECK(AFTER && r.topped == 1); START; Item(v.bag, 0, 0x5E7, 8, 850672); CHECK(!AFTER);  // all used up: a new stack
    START; Item(v.bag, 0, 0x7777, 1, 0x134CB0); CHECK(!AFTER);
    // the captures themselves, where they are kept (a private save, so not in here): what is left without the learnt clocks is told
    const char* dir = getenv("N3_RUN_CAPTURE"); if (!dir) return;
    wchar_t p[420]; uint32_t n = 0, m = 0; _snwprintf(p, 419, L"%hs\\compare-own.dec", dir); uint8_t* x = RnReadFile(p, &n); _snwprintf(p, 419, L"%hs\\compare-now.dec", dir); uint8_t* y = RnReadFile(p, &m);
    CHECK(x && y && n == m); if (x && y && n == m) { RnSame(x, y, 0, 0, kRnLoad, NL, ToldReal, 0, &r); printf("  captures: %d records, %d differ, %d may, %d in another order, %d counters\n", r.records, r.differ, r.excused, r.order, r.counted); }
    free(x); free(y);
}
static void RnRules(void) {
    RnPath p;
    CHECK(RnPathOf(L"C:\\u\\KoeiTecmo\\NIOH3\\Savedata\\765\\SAVEDATA01\\", &p) && !wcscmp(p.slot, L"C:\\u\\KoeiTecmo\\NIOH3\\Savedata\\765\\SAVEDATA01") && !wcscmp(p.account, L"C:\\u\\KoeiTecmo\\NIOH3\\Savedata\\765") && !wcscmp(p.root, L"C:\\u\\KoeiTecmo\\NIOH3\\Savedata") && !wcscmp(p.name, L"SAVEDATA01"));
    CHECK(!RnPathOf(L"C:\\u\\Savedata\\abc\\SAVEDATA01\\", &p) && !RnPathOf(L"SAVEDATA01\\", &p) && !RnPathOf(L"", &p) && !RnPathOf(0, &p) && !RnPathOf(L"\\\\\\\\\\\\\\\\\\\\", &p));
    CHECK(RnIsSaveSlot(L"SAVEDATA00") && RnIsSaveSlot(L"savedata17") && !RnIsSaveSlot(L"SYSTEMSAVEDATA00") && !RnIsSaveSlot(L"SAVEDATA") && !RnIsSaveSlot(L"SAVEDATA0x"));
    const wchar_t* r = L"C:\\u\\Savedata";
    CHECK(RnUnder(L"c:/U/savedata/765/x.bin", r) && RnUnder(L"C:\\u\\Savedata", r) && RnUnder(L"\\\\?\\C:\\u\\Savedata\\a", r) && !RnUnder(L"C:\\u\\Savedata_backup\\a", r) && !RnUnder(L"C:\\u\\Save", r) && !RnUnder(0, r) && !RnUnder(L"C:\\x", L""));
    CHECK(!RnOpenWrites(GENERIC_READ, OPEN_EXISTING, 0) && RnOpenWrites(GENERIC_READ, OPEN_ALWAYS, 0) && RnOpenWrites(GENERIC_READ | GENERIC_WRITE, OPEN_EXISTING, 0) && RnOpenWrites(DELETE, OPEN_EXISTING, 0) && RnOpenWrites(GENERIC_READ, OPEN_EXISTING, FILE_FLAG_DELETE_ON_CLOSE) && !RnOpenWrites(FILE_READ_ATTRIBUTES, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS));
    // the file: there and back again, and its kinds
    static Hero h, g; for (int i = 0; i < BLOCKS; ++i) for (int j = 0; j < 96; ++j) h.block[i][j] = (uint8_t)(i * 7 + j);
    h.time = 255; h.clock = 1000; h.uses = 3; static uint8_t a[SAVE], b[SAVE];
    Seal(&h, a); CHECK(N3SvKind(a, SAVE) == N3SV_USER && N3SvKind(a, 100) == N3SV_NONE); memcpy(b, a, SAVE); CHECK(Unseal(b, SAVE, &g) && SameHero(&h, &g) && g.time == 255);
    N3SvSeal(b, SAVE); CHECK(!memcmp(a, b, SAVE)); a[0x5000] ^= 1; memcpy(b, a, SAVE); CHECK(!Unseal(b, SAVE, &g)); a[0] ^= 9; CHECK(N3SvKind(a, SAVE) == N3SV_NONE);
    Plain(&h, a, "RNNSYS"); N3SvSeal(a, SAVE); CHECK(N3SvKind(a, SAVE) == N3SV_SYSTEM);
    // what changes by itself, in whole words
    static RnMask m[RN_MASKS]; RnResult res; g = h; Plain(&h, a, "RNNUSR"); g.time = 256; g.clock = 1001; Plain(&g, b, "RNNUSR");
    CHECK(RnCount(a) == 15 && RnLearn(a, b, m) == 2 && m[0].rec == 0 && m[0].hash == 0xF01 && m[0].off == 0 && m[0].len == 4 && m[1].rec == 1); CHECK(RnLearn(a, a, m + 5) == 0);
    g.time = 0x01020304; g.clock = 99999; Plain(&g, b, "RNNUSR"); CHECK(RnSame(a, b, m, 2, 0, 0, Told, 0, &res) && res.excused == 2 && res.records == 15 && !g_diffs);  // hours later
    CHECK(!RnSame(a, b, m, 1, 0, 0, Told, 0, &res) && res.differ == 1 && g_diffs == 1 && res.why);
    // one byte in any block is enough; the last byte of the last record too
    for (int i = 0; i < BLOCKS; ++i) for (int j = 0; j < 96; j += 95) { g = h; g.block[i][j] ^= 1; Plain(&g, b, "RNNUSR"); CHECK(!RnSame(a, b, m, 2, 0, 0, 0, 0, &res) && res.differ == 1); }
    memcpy(b, a, SAVE); b[N3SV_SEED - 6] ^= 1; CHECK(!RnSame(a, b, m, 2, 0, 0, 0, 0, &res));
    // what a load sets anew, by hash
    const RnMask load[2] = {{0, 0xBBFB81A6, 0, 0}, {0, 0x1001, 90, 4}}; g = h; g.uses = 9; Plain(&g, b, "RNNUSR"); CHECK(!RnSame(a, b, m, 2, 0, 0, 0, 0, &res) && RnSame(a, b, m, 2, load, 2, 0, 0, &res));
    g.block[0][91] ^= 1; Plain(&g, b, "RNNUSR"); CHECK(RnSame(a, b, m, 2, load, 2, 0, 0, &res)); g.block[0][89] ^= 1; Plain(&g, b, "RNNUSR"); CHECK(!RnSame(a, b, m, 2, load, 2, 0, 0, &res));
    const RnMask none[1] = {{0, 0, 0, 0}}; g = h; g.uses = 9; Plain(&g, b, "RNNUSR"); CHECK(!RnSame(a, b, m, 2, none, 1, 0, 0, &res));  // the empty table excuses nothing
    // what the game's own load changes (12-25): lists in another order, item numbers. Everything beside that still counts
    {
        enum { E = 19, N = 40, ITEMS = 5 }; static uint8_t c[SAVE]; const uint32_t n = N; uint64_t from = 1000, to = 1336; uint32_t ic = ITEMS * 232;
        for (int t = 0; t < 14; ++t) {
            static uint8_t la[4 + N * E], lb[4 + N * E], ia[4 + ITEMS * 232], ib[4 + ITEMS * 232]; memset(la, 0, sizeof la); memset(ia, 0, sizeof ia); memcpy(la, &n, 4); memcpy(ia, &ic, 4);
            for (int i = 0; i < 30; ++i) { la[4 + i * E] = (uint8_t)(i + 1); la[4 + i * E + 18] = (uint8_t)(i * 5); }  // the rest is empty
            for (int i = 0; i < ITEMS; ++i) { uint64_t id = i < 3 ? 900u + (uint64_t)i : ~0ull; ia[4 + i * 232] = (uint8_t)(i + 1); memcpy(ia + 4 + i * 232 + 0x28, &id, 8); }
            memcpy(lb, la, sizeof la); memcpy(ib, ia, sizeof ia); uint64_t t2 = to;
#define SWAP(i, j) do { uint8_t k_[E]; memcpy(k_, lb + 4 + (i) * E, E); memcpy(lb + 4 + (i) * E, lb + 4 + (j) * E, E); memcpy(lb + 4 + (j) * E, k_, E); } while (0)
#define NUM(i, v) do { const uint64_t id_ = (v); memcpy(ib + 4 + (i) * 232 + 0x28, &id_, 8); } while (0)
            SWAP(3, 7); SWAP(7, 20); SWAP(8, 35); NUM(0, 1100); NUM(1, 1101); NUM(2, 1335);  // as a load does it; 8 <-> an empty place
            const int good = t < 2 || (t >= 7 && t <= 12);  // 7 to 11: the list of soul core uses is made anew at every world start, whatever the save said (12-26)
            if (t == 1) { SWAP(1, 2); SWAP(29, 0); }
            if (t == 2) lb[4 + 7 * E + 18] ^= 1;                         // one byte of an entry that moved
            if (t == 3) lb[4 + 12 * E + 5] ^= 1;                        // ... and of one that did not
            if (t == 4) memcpy(lb + 4 + 3 * E, lb + 4 + 4 * E, E);      // one entry twice, one gone
            if (t == 5) lb[0] ^= 1;
            if (t == 6) { memcpy(la + 4 + 5 * E, la + 4 + 6 * E, E); memcpy(lb, la, sizeof la); SWAP(5, 30); SWAP(6, 31); }  // two of a kind moved
            if (t == 7) NUM(0, 1336);                                   // a number that was not given out yet
            if (t == 8) NUM(0, 999);
            if (t == 9) NUM(3, 1200);                        // an empty place that has an item's number now
            if (t == 10) ib[4 + 232] ^= 1;                              // another item
            if (t == 11) ib[4 + 2 * 232 + 0x30] ^= 1;
            if (t == 12) t2 = 1000;                                     // the counter did not move
            // 13: it went back
            if (t == 13) t2 = 990;
            for (int s = 0; s < 2; ++s) {
                uint8_t* const d = s ? c : a; memset(d, 0, SAVE); uint8_t* p = d + N3SV_RECS;
                p = Rec(p, 0x77, s ? lb : la, sizeof la); p = Rec(p, 0xBBFB81A6, s ? ib : ia, sizeof ia); p = Rec(p, 0x7BF6F8B4, s ? &t2 : &from, 8); Rec(p, 0x78, 0, (uint32_t)(d + N3SV_SEED - 5 - p - 8));
            }
            const int r = RnSame(a, c, 0, 0, kRnLoad, (int)(sizeof kRnLoad / sizeof kRnLoad[0]), 0, 0, &res); CHECK(r == good); if (r != good) printf("  case %d\n", t); if (good) CHECK(res.order == 1 && res.excused == (t == 12 ? 1 : 2) && !res.differ);
        }
        // small entries keep their place: switches, slots
        uint8_t sa[4 + 8 * 15] = {8}, sb[sizeof sa]; for (int i = 0; i < 8; ++i) sa[4 + i * 15] = (uint8_t)(i + 1); memcpy(sb, sa, sizeof sa); sb[4] = 2; sb[19] = 1; CHECK(!RnReordered(sa, sb, sizeof sa));
        Plain(&h, a, "RNNUSR");
    }
    // record 73EA6E74 (12-25, 5:16 PM): {2, two entries of 14 fields {key, size, value}}, the grave and beside it the place he stood on last. The load puts him
    // down and writes that place anew. Only those three numbers of the open field's entry may differ; the grave, its Amrita and every key still count
    {
        static const uint32_t key[14] = {0x3026987E, 0x7A5831BF, 0xC489CB00, 0x76AD36D5, 0x34120F07, 0xD7F224B6, 0xC8C32C15, 0xB9943374, 0x39D20B9E, 0xE6FA6C98, 0xCDB15D0C, 0xEF517385, 0x1DFDAC90, 0xDEA7CA04}, two = 2;
        static const uint8_t len[14] = {4, 4, 4, 1, 1, 4, 4, 4, 8, 4, 4, 1, 1, 2}; static uint8_t c[SAVE]; uint8_t ra[320], rb[320]; uint32_t at = 4, free_ = 0; memcpy(ra, &two, 4);
        for (int e = 0; e < 2; ++e) for (int f = 0; f < 14; ++f) { const uint32_t s = len[f]; memcpy(ra + at, &key[f], 4); memcpy(ra + at + 4, &s, 4); for (uint32_t i = 0; i < s; ++i) ra[at + 8 + i] = (uint8_t)(at + i * 3 + 1); at += 8 + s; }
        CHECK(at == sizeof ra);
        const float was[3] = {132984.1875f, 23389.2265625f, 214894.15625f}, is[3] = {132925.140625f, 23421.439453125f, 215347.0f}; for (int i = 0; i < 3; ++i) memcpy(ra + 66 + i * 12, &was[i], 4);
        for (int t = -1; t < 324; ++t) {
            uint32_t hash = 0x73EA6E74, size = sizeof ra; memcpy(rb, ra, sizeof ra); for (int i = 0; i < 3; ++i) memcpy(rb + 66 + i * 12, &is[i], 4);  // what the real load did
            if (t >= 0 && t < 320) rb[t] ^= 0x40;                       // and any other byte beside it
            if (t == 320) hash = 0x73EA6E75;
            if (t == 321) size = 319;
            uint8_t keep[320]; memcpy(keep, ra, sizeof ra); if (t == 322) ra[58] = rb[58] ^= 1;  // another field stands there in both: not the place he stood on
            if (t == 323) ra[62] = rb[62] = 8;
            for (int s = 0; s < 2; ++s) { uint8_t* const d = s ? c : a; memset(d, 0, SAVE); uint8_t* p = d + N3SV_RECS; p = Rec(p, hash, s ? rb : ra, size); Rec(p, 0x78, 0, (uint32_t)(d + N3SV_SEED - 5 - p - 8)); }
            memcpy(ra, keep, sizeof ra);
            const int good = t < 0 || (t >= 66 && t < 70) || (t >= 78 && t < 82) || (t >= 90 && t < 94), r = RnSame(a, c, 0, 0, kRnLoad, (int)(sizeof kRnLoad / sizeof kRnLoad[0]), 0, 0, &res); free_ += r;
            CHECK(r == good); if (r != good) printf("  73EA6E74 case %d\n", t); if (good && r) CHECK(res.excused == 1 && !res.differ);
        }
        CHECK(free_ == 13); Plain(&h, a, "RNNUSR");
    }
    WorldRules(); Plain(&h, a, "RNNUSR");
    // other shapes
    { uint32_t x = 0x99; memcpy(b, a, SAVE); memcpy(b + N3SV_RECS, &x, 4); CHECK(!RnSame(a, b, m, 2, 0, 0, 0, 0, &res) && RnLearn(a, b, m + 5) == -1); x = 0xFFFFFF; memcpy(b + N3SV_RECS + 4, &x, 4); CHECK(RnCount(b) == -1 && !RnSame(a, b, m, 2, 0, 0, 0, 0, &res)); }
    { memcpy(b, a, SAVE); for (uint32_t i = 0; i < 9000; ++i) b[N3SV_SEED - 20000 + i] ^= 1; CHECK(RnLearn(a, b, m + 5) == -2); }
    // the marker
    RnMark k, l; char t[2200]; memset(&k, 0, sizeof k); strcpy(k.file, "C:\\\xC3\xBC\\SAVEDATA.BIN"); strcpy(k.copy, "D:\\c"); k.hash = 0xF123456789ABCDEFull; k.size = SAVE; k.when = 1234567;
    const int n = RnMarkWrite(&k, t, sizeof t); CHECK(n > 0 && RnMarkRead(t, &l) && !strcmp(k.file, l.file) && !strcmp(k.copy, l.copy) && l.hash == k.hash && l.size == k.size && !l.next && l.when == k.when);
    for (int i = 0; i < n - 1; ++i) { char c[2200]; memcpy(c, t, (size_t)i); c[i] = 0; CHECK(!RnMarkRead(c, &l)); }  // cut anywhere: no marker
    CHECK(RnMarkJudge(&k, 1, k.hash, k.size) == RN_M_CLEAN && RnMarkJudge(&k, 1, 5, k.size) == RN_M_CHANGED && RnMarkJudge(&k, 1, k.hash, 5) == RN_M_CHANGED && RnMarkJudge(&k, 0, 0, 0) == RN_M_GONE && RnMarkJudge(&k, 1, 0, k.size) == RN_M_CHANGED);
    k.next = 5; CHECK(RnMarkJudge(&k, 1, 5, k.size) == RN_M_CLEAN);
}

// ---- the made-up game's files, through its own import table
static wchar_t g_top[260], g_root[300]; static const wchar_t* const kAcc = L"76561190000000000";
enum { IAT = 0x2A00000, I_CREATE = 0, I_MOVE, I_DEL, I_ATTR, I_LINK, I_HARD, I_COPY, I_OTHER, I_N };
static void* Imp(int i) { return ((void**)(B + IAT + 0x800))[i]; }
static void Imports(void) {
    static const char* const nm[I_N] = {"CreateFileW", "MoveFileExW", "DeleteFileW", "SetFileAttributesW", "CreateSymbolicLinkW", "CreateHardLinkW", "CopyFileW", "Sleep"}; void* fn[I_N] = {(void*)CreateFileW, (void*)MoveFileExW, (void*)DeleteFileW, (void*)SetFileAttributesW, (void*)CreateSymbolicLinkW, (void*)CreateHardLinkW, (void*)CopyFileW, (void*)Sleep};
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(B + 0x100); nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress = IAT;
    IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(B + IAT); d->Name = IAT + 0x100; strcpy((char*)(B + IAT + 0x100), "KERNEL32.dll"); d->OriginalFirstThunk = IAT + 0x400; d->FirstThunk = IAT + 0x800;
    for (int i = 0; i < I_N; ++i) { ((uint64_t*)(B + IAT + 0x400))[i] = IAT + 0x1000 + (uint64_t)i * 64; strcpy((char*)(B + IAT + 0x1000 + i * 64 + 2), nm[i]); ((void**)(B + IAT + 0x800))[i] = fn[i]; }
}
static int GWrite(const wchar_t* path, const void* d, uint32_t n) {  // 5B7BB4: a new file beside it, then over the old one
    wchar_t t[400]; _snwprintf(t, 399, L"%ls.tmp", path); DWORD put = 0;
    HANDLE h = ((HANDLE (WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE))Imp(I_CREATE))(t, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    const int ok = WriteFile(h, d, n, &put, 0) && put == n; CloseHandle(h);
    return ok && ((BOOL (WINAPI*)(LPCWSTR, LPCWSTR, DWORD))Imp(I_MOVE))(t, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
static int GDel(const wchar_t* p) { return ((BOOL (WINAPI*)(LPCWSTR))Imp(I_DEL))(p); }
static wchar_t* Slot(int slot, const wchar_t* file) { static wchar_t p[4][400]; static int k; k = (k + 1) & 3; _snwprintf(p[k], 399, slot < 0 ? L"%ls\\%ls\\SYSTEMSAVEDATA00\\%ls" : L"%ls\\%ls\\SAVEDATA%02d\\%ls", g_root, kAcc, slot < 0 ? (const void*)file : (const void*)(uintptr_t)slot, file); return p[k]; }
static Hero g_hero, g_other; static int g_slot, g_sysSaves, g_keep = -1;  // the character in memory; g_keep: the block a load forgets to set back
static int g_kindSys, g_written, g_lose;
static uint8_t RealSave(void* dir, void* name, void* buf, uint32_t n, uint32_t* e) {  // what the main writer does
    wchar_t p[420]; ++g_saves; *e = g_saveErr;
    if (g_saveErr) return 0;
    if (g_lose) return 1;  // somebody below us kept it back
    _snwprintf(p, 419, L"%ls%ls", (wchar_t*)dir, (wchar_t*)name);
    if (!GWrite(p, buf, n)) { *e = GetLastError(); return 0; }
    ++g_written; g_disk = (uint32_t)g_saves; return 1;
}
static void GameSave(int sys) {  // the save step: build, write, and after a success the rolling backups
    wchar_t dir[400], name[] = L"SAVEDATA.BIN"; uint32_t e = 9; const int r0 = g_rolls, w0 = g_written;
    ++g_hero.time; g_hero.clock += 3; g_hero.slotId = (uint32_t)g_slot;
    if (sys) { Plain(&g_hero, g_buf, "RNNSYS"); N3SvSeal(g_buf, SAVE); ++g_sysSaves; } else Seal(&g_hero, g_buf);
    _snwprintf(dir, 399, L"%ls", Slot(sys ? -1 : g_slot, L""));
    const int r = ((uint8_t (*)(void*, void*, void*, uint32_t, uint32_t*))SiteFn(B + 0x5B6F37))(dir, name, g_buf, SAVE, &e); CHECK(g_saveErr || (r == 1 && e == 0));
    if (r && !sys) { CHECK(Roll(0) == 1 && Roll(1) == 1); if (!g_lose) CHECK(g_rolls - r0 == (g_written - w0) * 2); }  // the rolling backup goes with a written save, never with a held one
}
static void AutoSave(void) { ++g_autos; if (g_autoMode) return; if (g_kindSys) GameSave(1); else GameSave(0); }
static int LoadHero(int slot) {  // Continue: the file into memory, then BACKUP.BIN deleted and written again with the same bytes
    HANDLE h = ((HANDLE (WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE))Imp(I_CREATE))(Slot(slot, L"SAVEDATA.BIN"), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); DWORD got = 0; static uint8_t raw[SAVE], pl[SAVE]; Hero n;
    if (h == INVALID_HANDLE_VALUE || !ReadFile(h, raw, SAVE, &got, 0)) return 0;
    CloseHandle(h); memcpy(pl, raw, SAVE); if (!Unseal(pl, got, &n)) return 0;
    if (g_keep >= 0) memcpy(n.block[g_keep], g_hero.block[g_keep], 96);  // the game forgot one
    g_hero = n; g_slot = slot; g_reserved = 0;
    GDel(Slot(slot, L"BACKUP.BIN")); const int b = g_baks; uint32_t mark = 1;
    ((uint8_t (*)(void*, void*, void*, uint32_t))SiteFn(B + 0x1FDF2D0))((void*)1, 0, &mark, 4); if (g_baks > b) GWrite(Slot(slot, L"BACKUP.BIN"), raw, SAVE);
    ((uint8_t (*)(void*, void*, void*, uint32_t))SiteFn(B + 0x1FDF62A))((void*)2, 0, &mark, 4);
    return 1;
}
// every file of the save folder and the backup folder beside it: names, sizes, bytes, times
static int SumOne(void* c, const wchar_t* from, const wchar_t* rel, const WIN32_FIND_DATAW* f) {
    uint64_t* s = (uint64_t*)c; wchar_t p[600]; uint32_t n = 0; if (!from || !f) return 1;
    RnJoin(p, 600, from, rel); uint8_t* d = RnReadFile(p, &n); s[0] += RnHash((const uint8_t*)rel, wcslen(rel) * 2) * 3 + (d ? RnHash(d, n) : 7) + ((uint64_t)f->ftLastWriteTime.dwHighDateTime << 32 | f->ftLastWriteTime.dwLowDateTime); ++s[1]; free(d); return 1;
}
static uint64_t Sum(int* files) { uint64_t s[2] = {0, 0}; wchar_t p[320]; RnWalk(g_root, L"", SumOne, s, 0); _snwprintf(p, 319, L"%ls_backup", g_root); RnWalk(p, L"", SumOne, s, 0); if (files) *files = (int)s[1]; return s[0]; }

// ---- achievements, Steam, the stash, the title
static int g_trophies, g_steam, g_stashes, g_stashBad, g_titles; static uint32_t g_trophyId;
static void FakeTrophy(uint32_t id, uint8_t f) { (void)f; ++g_trophies; g_trophyId = id; }
static uint8_t SteamCall(void* self, const char* n, uint64_t v) { (void)self; (void)n; (void)v; ++g_steam; return 1; }
static uint8_t SteamFloat(void* self, const char* n, float v) { (void)self; (void)n; g_steam += v == 2.5f ? 1 : 1000; return 1; }
static void* g_vt[16]; static void** g_steamObj = g_vt; static int g_steamOff;
static void* FakeSteam(void) { return g_steamOff ? 0 : (void*)&g_steamObj; }
static int Steam(int slot) { const int n = g_steam; const int r = slot == 2 ? ((uint8_t (*)(void*, const char*, float))g_vt[2])(&g_steamObj, "KILLS", 2.5f) : ((uint8_t (*)(void*, const char*, uint64_t))g_vt[slot])(&g_steamObj, "A", 7); CHECK(r == 1); return g_steam - n; }
static void FakeStash(uint64_t g, uint32_t mode) { CHECK(g == 0x99 && mode == 3); ++g_stashes; if (g_stashBad == 1) return; if (g_stashBad == 2) RaiseException(0xE0000001, 0, 0, 0); g_reserved = 1; memset(g_hero.block[2], 0, 96); memset(g_hero.block[3], 0, 96); }
static void FakeTitle(uint64_t g) { CHECK(g == 0xAA); ++g_titles; }
enum { TROPHY = 0x430000 };
static int Trophy(uint32_t id) { const int n = g_trophies; ((void (*)(uint32_t, uint8_t))(B + TROPHY))(id, 1); return g_trophies - n; }
static void MoreGame(void) {
    uint64_t* t = (uint64_t*)(B + 0x300000); int at = GD_N + 2 + SG_NATS; static const char* const nm[2] = {"System::GotoTitleMode", "System::Trophy::RequestUnlock"};
    for (int i = 0; i < 2; ++i) { char* s = (char*)(B + 0x250000 + i * 64); strcpy(s, nm[i]); t[(at + i) * 2] = (uint64_t)(uintptr_t)s; t[(at + i) * 2 + 1] = B + 0x1A0000 + (uintptr_t)i * 0x600; Binding(B + 0x1A0000 + (uintptr_t)i * 0x600, 0); }
    static const uint8_t mov[] = {0x48, 0x8B, 0x0D}, edo[] = {0x66, 0x85, 0xC0, 0x75, 0x0A, 0xBA, 3, 0, 0, 0, 0xE8}, tro[] = {0xB2, 0x01, 0x8B, 0xC8, 0xE8};
    uint8_t* q = (uint8_t*)(B + 0x1A0000 + 0x48); PUT(mov); q = Rel(q, B + 0x500018); *q++ = 0xE8; Rel(q, B + 0x4000A0); Jump(B + 0x4000A0, (void*)FakeTitle); *(uint64_t*)(B + 0x500018) = 0xAA;
    q = (uint8_t*)(NATIVE(2) + 0x48); PUT(mov); q = Rel(q, B + 0x500010); *q++ = 0xE8; q = Rel(q, B + 0x400060); PUT(edo); Rel(q, B + 0x4000C0); Jump(B + 0x4000C0, (void*)FakeStash); *(uint64_t*)(B + 0x500010) = 0x99;
    q = (uint8_t*)(B + 0x1A0600 + 0x48); PUT(tro); Rel(q, B + TROPHY);
    static const uint8_t u0[] = {0x85, 0xC9, 0x0F, 0x84}, u1[] = {0x53, 0x48, 0x83, 0xEC, 0x20, 0x90, 0x48, 0x83, 0xC4, 0x20, 0x5B};
    q = (uint8_t*)(B + TROPHY); PUT(u0); q = Rel(q, B + TROPHY + 0x40); PUT(u1); Jump((uintptr_t)q, (void*)FakeTrophy); *(uint8_t*)(B + TROPHY + 0x40) = 0xC3;
    for (int i = 0; i < 16; ++i) g_vt[i] = (void*)SteamCall;
    g_vt[2] = (void*)SteamFloat; g_rn_steam = FakeSteam;
    Jump(B + 0x420000, (void*)RealSave); Jump(B + 0x5B635C, (void*)AutoSave);
}

// ---- the made-up game's modes (trips_own_load.h): the title's own step, the queue, the allocator, the save manager, "in the game"
enum { TITLE = 0x440000, INGAME = 0x441000 };
static uint64_t *g_mode, *g_next; static int g_nextIs, g_realTitles, g_ingames, g_loads, g_loadLeft, g_freed, g_loadSlot, g_bad, g_modeAt;  // g_nextIs: 1 a mode, 2 the title, 3 the world
enum { BAD_NOTHING = 1, BAD_RAISE, BAD_RESULT, BAD_USER, BAD_NEVER, BAD_ALLOC, BAD_QUEUE, BAD_INGAME, BAD_NOMGR, BAD_BUSY, BAD_N };
static uint8_t g_mgrUser[0x80]; static struct { void* user; uint64_t pad; uint32_t res; } g_mgr = {g_mgrUser, 0, 1}; static void* g_mgrAt = &g_mgr;
static void RealTitle(void) { ++g_realTitles; g_nextIs = 2; }
static void* FakeAlloc(void* a, uint64_t n, const uint32_t* tag) { CHECK(a && n == 0x20 && tag[0] == 0x35); uint8_t* p = (uint8_t*)malloc(n); memset(p, 0xEE, n); return g_bad == BAD_ALLOC ? 0 : p; }
static void* g_allocVt[8]; static void** g_allocObj = g_allocVt; static void* ModeAllocator(void) { g_allocVt[5] = (void*)FakeAlloc; return &g_allocObj; }
static void ModeRequest(const uint64_t* e) { GAME_ALIGNED(e, 16); if (g_bad == BAD_QUEUE) RaiseException(0xE0000002, 0, 0, 0); CHECK((uint32_t)e[0] == 4 && e[1]); g_next = (uint64_t*)(uintptr_t)e[1]; g_nextIs = 1; }
static uint32_t* Mode(void) { return (uint32_t*)(g_ms + 0x24); }  // 2 = inside a mission
static int g_worldMoves, g_earlyMode, g_early;  // the save asked for before the world: 0 done by the save thread, 1 the game does not take it, 2 it raises, 3 the disk refuses it
static void FakeIngame(void) {
    if (g_bad == BAD_INGAME) RaiseException(0xE0000003, 0, 0, 0);
    ++g_ingames; g_nextIs = 3;
    g_hero.uses += 9;  // the soul core uses are given back (12-26)
    if (*Mode() == 2 || g_worldMoves) g_hero.block[6][11] ^= 0x55;  // 2237244 -> 215FDE4: the mission starts anew, what it had counted is gone
}
static DWORD WINAPI EarlySave(LPVOID p) { Sleep(20); GameSave(0); return (void)p, 0; }
static void MgrLoad(void* m, uint32_t type, uint32_t reason, uint8_t f) {
    if (type == 3) {  // the autosave's
        CHECK(m == (void*)&g_mgr && reason == 0x31 && f == 1 && g_nextIs != 3); ++g_early;
        if (g_earlyMode == 1) return;
        if (g_earlyMode == 2) RaiseException(0xE0000005, 0, 0, 0);
        CloseHandle(CreateThread(0, 0, EarlySave, 0, 0, 0)); return;
    }
    CHECK(m == (void*)&g_mgr && type == 4 && reason == 0x31 && f == 1); ++g_loads;
    if (g_bad == BAD_NOTHING) return;
    if (g_bad == BAD_RAISE) RaiseException(0xE0000004, 0, 0, 0);
    g_mgr.res = 0; g_loadLeft = 5;
}
static const char* Calls(OlCalls* c) { c->title = (const uint8_t*)(B + TITLE); c->alloc = (const uint8_t*)ModeAllocator; c->request = (const uint8_t*)ModeRequest; c->ingame = (const uint8_t*)(B + INGAME); c->save = (const uint8_t*)MgrLoad; c->mgr = (const uint8_t*)&g_mgrAt; c->load = 4; c->autosave = 3; return 0; }
static const char* NoCalls(OlCalls* c) { (void)c; return "the way to the title"; }
static void ModeFrame(void) {  // what the game does with its modes in one frame
    typedef uint64_t (*Fn)(uint64_t*, uint64_t);
    if (g_loadLeft && g_bad != BAD_NEVER && !--g_loadLeft) { CHECK(LoadHero(g_loadSlot)); g_mgrUser[0x41] = g_bad == BAD_USER; g_mgr.res = g_bad == BAD_RESULT ? 7 : 1; }
    if (g_mode) for (int i = 4; i < 12; ++i) ((Fn)(uintptr_t)((uint64_t*)(uintptr_t)g_mode[0])[i])(g_mode, 0);
    if (!g_nextIs) return;
    if (g_mode) { ((Fn)(uintptr_t)((uint64_t*)(uintptr_t)g_mode[0])[3])(g_mode, 0); CHECK(((Fn)(uintptr_t)((uint64_t*)(uintptr_t)g_mode[0])[0])(g_mode, 0) == (uint64_t)(uintptr_t)g_mode); free(g_mode); ++g_freed; }
    g_mode = g_nextIs == 1 ? g_next : 0; const int is = g_nextIs; g_nextIs = 0; g_modeAt = is;
    if (is == 3) Now(0, 1, 0, HOME); else Now(0, 0, 0, SCROLL);  // the world is gone
    if (g_mode) ((Fn)(uintptr_t)((uint64_t*)(uintptr_t)g_mode[0])[1])(g_mode, 0);
}
static float FakeYaw(uint64_t pl) { (void)pl; return 1.0f; }
static void TitleCode(void) {
    static const uint8_t k[] = {0x48, 0x83, 0xEC, 0x78, 0xC7, 0x44, 0x24, 0x30, 4, 0, 0, 0, 0x48, 0x83, 0xC4, 0x78}; memcpy((void*)(B + TITLE), k, sizeof k); Jump(B + TITLE + sizeof k, (void*)RealTitle); g_ol_find = NoCalls;
    static const uint8_t in[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x48, 0x8D, 0x6C, 0x24, 0xA9, 0x5D}; memcpy((void*)(B + INGAME), in, sizeof in); Jump(B + INGAME + sizeof in, (void*)FakeIngame);
}

// ---- time and places
static void Age(uint32_t ms) {
    g_olm.t -= ms; g_olc.t0 -= ms; g_olh.t0 -= ms;
    AGE(ms); g_sw_w.okAt -= ms; g_rn.t0 -= ms; OLD(g_rn.tAsk, ms); g_rn.tLook -= ms; OLD(g_rn.tTold, ms); OLD(g_rn.tOut, ms); OLD(g_rn.tSeen, ms); g_rn.tDone -= ms; g_rn.sw.t0 -= ms; g_rn.sw.tAsk -= ms; OLD(g_rn.title.tGone, ms); OLD(g_rn.title.tBlind, ms);
    g_svs.sw.t0 -= ms; g_svs.sw.tAsk -= ms; g_svs.tLast -= ms; g_sv_beat -= ms;
}
static void Tk(void) { RnTick(); OlTick(); PwTick(RnState(0, 0) == N3RUN_IN || OlHoming()); SgTick(); SvTick(); ScTick(); __try { KeepGearTick(); } __except (EXCEPTION_EXECUTE_HANDLER) {} GdTick(KeepGearLevel() != 0); RnWatch(); }
static void Wt(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { Age(250); Tk(); if (g_rn_job == 1) while (g_rn_job == 1) Sleep(1); } }
static uint8_t* Stage(void) { return (uint8_t*)(uintptr_t)StageMgr(); }
static int Begin(void) { Taken(); N3ScrollArenaReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.mission = SCROLL; r.record = 4; r.name = "Hamamatsu"; return T->run_begin("Roguelike", &r); }
static int St(void) { return T->run_state(0, 0); }
static const char* RWhy(void) { static char w[200]; T->run_state(w, sizeof w); return w; }
static Hero g_real; static uint64_t g_before; static int g_files;
static void Fresh(void) {  // at home, everything his, the files as a normal game leaves them
    g_ol_way = g_ol_home = g_ol_failed = 0; g_olc.on = 0; g_mode = g_next = 0; g_nextIs = g_modeAt = g_bad = g_loadLeft = g_loadSlot = 0; g_mgr.res = 1; g_mgrUser[0x41] = 0; g_pw.st = 0;
    g_rn_hold.on = g_rn_files.on = 0; g_rn_st = RN_OFF; g_rn_job = g_rn_over = 0; RnReset(); g_reserved = 0; g_gd_net.due = g_gd_net.trip = 0; g_sa.st = SA_OFF; g_sa_st = SA_OFF; g_sh_armed = 0; g_sh_home = 0; g_sa_mission = 0; SvSet(SV_OFF);
    g_keep = -1; g_kindSys = g_autoMode = g_lose = g_stashBad = 0; g_saveErr = 0; g_slot = 0; Now(0, 0, 1, HOME); Stage()[0x889] = 5; g_hero = g_other; GameSave(0); GameSave(1); CHECK(LoadHero(0)); g_real = g_hero;
}
static void Into(void) {  // begun, saved, copied, travelled, put away
    const int a = g_autos, w = g_written, q = g_reqs, s = g_stashes; CHECK(Begin() == 1 && St() == N3RUN_SAVING && !T->run_ready("Roguelike"));
    Wt(1500); CHECK(g_autos >= a + 1 && g_written == w + 1); Wt(4000); CHECK(g_written == w + 1 && g_reqs == q + 1 && g_rn_st == RN_TRAVEL && g_stashes == s && St() == N3RUN_COMING); g_before = Sum(&g_files); g_real = g_hero;
    Taken(); Now(0, 1, 0, HOME); Wt(500); Now(1, 1, 0, SCROLL); g_ch[0x2BEF] = kBytes[4]; Wt(500); CHECK(g_stashes == s && !T->run_ready("Roguelike")); Now(1, 0, 1, SCROLL); Wt(250); Wt(250);
    CHECK(g_stashes == s + 1 && g_reserved == 1 && St() == N3RUN_IN && T->run_ready("Roguelike") && !T->run_ready("Other") && !T->run_ready(0));
}
static void Kit(void) { for (int i = 0; i < BLOCKS; ++i) for (int j = 0; j < 96; ++j) g_hero.block[i][j] ^= (uint8_t)(0x5A + i); g_hero.uses += 5; }  // another character
static void ToTitle(void) { CHECK(g_titles > 0 && St() == N3RUN_LEAVING && !T->run_ready("Roguelike")); Now(0, 0, 0, SCROLL); Wt(3000); CHECK(g_rn_st == RN_LOAD && strstr(g_rn.tell, "Choose Continue")); }
static int OwnFile(int slot, Hero* h) { uint32_t n = 0; uint8_t* d = RnReadFile(Slot(slot, L"SAVEDATA.BIN"), &n); const int ok = d && Unseal(d, n, h); free(d); return ok; }
static void Untouched(void) { int n = 0; CHECK(Sum(&n) == g_before && n == g_files); }
static void Back(void) {  // Continue: compared, written once, over
    const int w = g_written; Hero f; CHECK(LoadHero(0)); Now(0, 1, 0, HOME); Wt(500); Untouched(); Now(0, 0, 1, HOME); Wt(9000);
    CHECK(St() == N3RUN_NONE && !g_rn_hold.on && !g_rn_files.on && g_written == w + 1 && OwnFile(0, &f) && SameHero(&f, &g_real)); wchar_t p[420]; CHECK(RnMarkPath(p, 420) && GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES);
    CHECK(Trophy(5) == 1 && Steam(6) == 1 && Steam(2) == 1); const int w2 = g_written; GameSave(0); CHECK(g_written == w2 + 1); CHECK(T->can_start(0, 0, 0));
}
static void Hours(int h) {  // everything the game tries meanwhile
    for (int i = 0; i < h * 4; ++i) {
        Wt(1000); Age(899000); GameSave(0); if (i % 3 == 0) GameSave(1);
        if (i % 7 == 0) { Now(1, 1, 0, SCROLL); Wt(3000); Now(1, 0, 1, SCROLL); Wt(500); }  // a death: the arena loads again
        CHECK(Trophy(9) == 0); for (int k = 2; k <= 12; ++k) if (k != 5 && k != 8 && k != 10 && k != 11) CHECK(Steam(k) == 0);
        const int r = g_restores; CHECK(Restore() == 0 && g_restores == r);
    }
}
static void Whole(void) {
    Fresh(); CHECK(Trophy(3) == 1 && Trophy(0) == 0 && Steam(9) == 1); Into(); Kit(); Hours(8); CHECK(St() == N3RUN_IN && T->run_ready("Roguelike")); Untouched();
    // the game's own file calls, one by one
    CHECK(!GDel(Slot(0, L"SAVEDATA.BIN")) && GetLastError() == ERROR_ACCESS_DENIED && !GWrite(Slot(0, L"x.bin"), "x", 1) && !((BOOL (WINAPI*)(LPCWSTR, DWORD))Imp(I_ATTR))(Slot(1, L"SAVEDATA.BIN"), FILE_ATTRIBUTE_HIDDEN)); Untouched();
    CHECK(!((BOOLEAN (WINAPI*)(LPCWSTR, LPCWSTR, DWORD))Imp(I_LINK))(Slot(0, L"l.bin"), Slot(0, L"SAVEDATA.BIN"), 0) && GetLastError() == ERROR_ACCESS_DENIED && !((BOOL (WINAPI*)(LPCWSTR, LPCWSTR, LPSECURITY_ATTRIBUTES))Imp(I_HARD))(Slot(0, L"h.bin"), Slot(0, L"SAVEDATA.BIN"), 0) && !((BOOL (WINAPI*)(LPCWSTR, LPCWSTR, BOOL))Imp(I_COPY))(Slot(0, L"SAVEDATA.BIN"), Slot(1, L"SAVEDATA.BIN"), FALSE)); Untouched();
    { wchar_t p[320]; _snwprintf(p, 319, L"%ls\\else.txt", g_top); CHECK(GWrite(p, "x", 1) && GDel(p)); }  // anywhere else: as always
    CHECK(Steam(5) == 1 && Steam(8) == 1);  // asking is allowed
    // nobody else starts anything, and Trips' own ways end nothing by accident
    { char w[200]; N3TripReq r = Req(0x34); CHECK(!T->can_start(0, w, sizeof w) && strstr(w, "a run is on") && !T->fight_now(&r) && !T->rush_fight(&r) && !T->travel(&r) && T->gear_refusal(0x34, 0xB1) && !Pick(3) && !Begin());
      N3ScrollKey k; memset(&k, 0, sizeof k); k.size = sizeof k; CHECK(!T->scroll_prepare(&k, w, sizeof w) && T->scroll_request(&k) == 1 && T->saves_hold("ComboTrials", 1) == N3SAVES_HELD && T->saves_state() == 0); T->saves_hold("ComboTrials", 0); CHECK(!T->run_end("Other", "x") && St() == N3RUN_IN); }
    { const int r = g_restoreN; g_gd_net.due = 1; Wt(20000); CHECK(g_restoreN == r && g_reserved == 1 && !g_gd_net.due); }  // the gear safety net gives nothing back in a run
    CHECK(T->run_end("Roguelike", "you died") == 1 && St() == N3RUN_LEAVING && !T->run_ready("Roguelike")); const int t = g_titles; Wt(250); CHECK(g_titles == t + 1 && !strcmp(RWhy(), "you died")); Wt(9000); CHECK(g_titles == t + 1); Wt(2000); CHECK(g_titles == t + 2);  // he still stands there
    ToTitle(); GameSave(1); Untouched(); Back(); CHECK(g_gd_net.atStart == -1);
    { wchar_t p[420], q[460]; Hero f; uint32_t n = 0; RnJoin(p, 420, g_rn.copy, L"SAVEDATA00"); RnJoin(q, 460, p, L"SAVEDATA.BIN"); uint8_t* d = RnReadFile(q, &n); CHECK(d && Unseal(d, n, &f) && SameHero(&f, &g_real)); free(d); }  // the copy
}
static void OwnGear(void) {  // "My build": the same hold and the same way out, and his things stay where they are
    N3ScrollArenaReq r; memset(&r, 0, sizeof r); r.size = sizeof r; r.mission = SCROLL; r.record = 4; r.name = "Hamamatsu";
    Fresh(); for (int k = -1; k < 5; ++k) if (k != N3RUN_OTHER && k != N3RUN_OWN_GEAR) CHECK(!T->run_begin_as("Roguelike", &r, k) && strstr(RWhy(), "unknown kind") && St() == N3RUN_NONE);
    for (int k = 0; k < 7; ++k) {
        Fresh(); const int s = g_stashes, w = g_written; Taken(); CHECK(T->run_begin_as("Roguelike", &r, N3RUN_OWN_GEAR) == 1 && !T->run_ready("Roguelike"));
        Wt(5500); CHECK(g_rn_st == RN_TRAVEL && g_written == w + 1); g_before = Sum(&g_files); g_real = g_hero; Now(1, 1, 0, SCROLL); g_ch[0x2BEF] = kBytes[4]; Wt(500);
        if (k == 1) g_reserved = 1;                                                    // the game holds something already
        if (k == 2) *(void**)(B + IAT + 0x800 + I_DEL * 8) = (void*)DeleteFileW;        // a guard is gone
        const int t = g_titles; Now(1, 0, 1, SCROLL); Wt(500); CHECK(g_stashes == s && SameHero(&g_hero, &g_real));
        if (k == 1 || k == 2) { CHECK(g_titles == t + 1 && !T->run_ready("Roguelike") && St() == N3RUN_LEAVING && strstr(RWhy(), k == 1 ? "holds items already" : "cannot be protected")); Untouched(); g_reserved = 0; ToTitle(); if (k == 2) g_rn_slot[RF_DELW][0] = kRnF[RF_DELW].fn; Back(); continue; }
        CHECK(St() == N3RUN_IN && T->run_ready("Roguelike") == 2 && !T->run_ready("Other") && g_rn_hold.on && g_rn_files.on);
        Wt(5000); CHECK(St() == N3RUN_IN && T->run_ready("Roguelike") == 2); Kit(); Hours(k ? 1 : 8); CHECK(T->run_ready("Roguelike") == 2); Untouched();
        if (k == 3) { g_reserved = 1; Wt(1500); CHECK(g_titles == t + 1 && strstr(RWhy(), "put your items away")); g_reserved = 0; }
        else if (k == 4) { g_net[0x1DC] = 1; Wt(500); g_net[0x1DC] = 0; CHECK(g_titles == t + 1 && strstr(RWhy(), "online")); }
        else { CHECK(T->run_end("Roguelike", "you died")); Wt(250); CHECK(g_titles == t + 1); }
        CHECK(!T->run_ready("Roguelike")); Untouched(); ToTitle();
        if (k == 5) { g_keep = 3; CHECK(LoadHero(0)); g_keep = -1; Now(0, 0, 1, HOME); Wt(40000); CHECK(St() == N3RUN_BROKEN); Untouched(); continue; }  // compared as strictly
        Back(); CHECK(g_stashes == s);
        Into(); CHECK(g_stashes == s + 1 && T->run_ready("Roguelike") == 1); Kit(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); Back();  // the next one is the normal kind again
    }
}
static void SystemSave(void) {  // told, not judged: held in the run, and the first one after it
    Fresh(); Into(); GameSave(1); CHECK(g_rn_sysTold == 1 && !g_rn_sysAfter); Untouched(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); Back(); CHECK(g_rn_sysAfter == 1);
    const int w = g_written; GameSave(1); CHECK(!g_rn_sysAfter && g_written == w + 1); GameSave(1); CHECK(g_written == w + 2);
}
static void Exits(void) {
    for (int k = 0; k < 9; ++k) {
        Fresh(); Into(); Kit(); int t = g_titles;
        if (k == 0) CHECK(T->return_home() == 1);
        if (k == 1) CHECK(T->leave_arena() == 1);
        if (k == 2) g_pmo[0x34] = 1;
        if (k == 3) g_net[0x1DC] = 1;
        if (k == 4) { Now(0, 1, 0, HOME); Wt(1000); Now(0, 0, 1, HOME); }                               // the game led him out
        if (k == 5) { N3TripReq r = Req(0x34); T->trip_began(&r); KeepGearEnd("test"); }              // another mod's own mission request
        if (k == 6) g_reserved = 0;                                                                   // the game gave the items back
        if (k == 7) *(void**)(B + IAT + 0x800 + I_DEL * 8) = (void*)DeleteFileW;                       // somebody took a guard away
        if (k == 8) { Now(0, 0, 0, SCROLL); Wt(11000); CHECK(g_rn_st == RN_LOAD); Untouched(); Back(); continue; }  // he quit to the title himself
        Wt(1500); CHECK(g_titles == t + 1 && St() == N3RUN_LEAVING && g_rn_hold.on); g_pmo[0x34] = g_net[0x1DC] = 0; GameSave(0);
        if (k == 7) { Untouched(); CHECK(!g_rn_st || g_rn_hold.on); ToTitle(); g_rn_slot[RF_DELW][0] = kRnF[RF_DELW].fn; } else { Untouched(); ToTitle(); }
        Back();
    }
}
static void OtherMap(void) {  // the run went on to another map with the game's switch: the mission reads 0 from then on (trips_run_move.h; the change itself: trips_move_test.c)
    for (int k = 0; k < 3; ++k) {  // 0 played on and left; 1 a real mission begins; 2 mission 0, but not by our switch
        Fresh(); Into(); Kit(); const int t = g_titles; if (k != 2) { InterlockedExchange(&g_rm_moved, 1); InterlockedExchange(&g_rm_away, 1); }
        Now(0, 1, 1, SCROLL); Wt(4000); Now(0, 1, 1, 0); Wt(8000); Now(0, 0, 1, 0); Wt(250);
        if (k == 2) { CHECK(g_titles == t + 1 && St() == N3RUN_LEAVING && strstr(RWhy(), "arena was left")); ToTitle(); Back(); continue; }
        Now(0, 1, 1, 0); Wt(1000); Now(0, 0, 1, 0); Wt(20000);
        CHECK(St() == N3RUN_IN && T->run_ready("Roguelike") == 1 && g_titles == t && g_sa_st == SA_IN && g_sh_armed && g_reserved == 1); CHECK(Wave(0) == 0 && Progress() == 0); GameSave(0); GameSave(1); Untouched();
        if (k == 1) { Now(0, 0, 1, HOME); Wt(1500); CHECK(g_titles == t + 1 && strstr(RWhy(), "arena was left")); ToTitle(); Back(); continue; }
        CHECK(T->run_end("Roguelike", "over") == 1); Wt(1500); CHECK(g_titles == t + 1); Untouched(); ToTitle();
        Hero f; const int w = g_written; CHECK(LoadHero(0)); Now(0, 1, 0, 0); Wt(500); Now(0, 0, 1, 0); Wt(9000); CHECK(St() == N3RUN_NONE && !g_rn_hold.on && !RmAway() && g_written == w + 1 && OwnFile(0, &f) && SameHero(&f, &g_real));  // his own mission reads 0 too
    }
}
static void Leaks(void) {  // one block survives the load: never saved, never played on
    for (int k = 0; k < BLOCKS; ++k) {
        Fresh(); Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); g_keep = k; CHECK(LoadHero(0)); g_keep = -1; Now(0, 1, 0, HOME); Wt(500); Now(0, 0, 1, HOME); Wt(40000); const int t = g_titles;
        CHECK(St() == N3RUN_BROKEN && g_rn_hold.on && g_rn_files.on && strstr(g_rn.tell, "start the game again")); Untouched(); Wt(120000); CHECK(g_titles == t); GameSave(0); GameSave(1); Untouched(); CHECK(!Begin() && strstr(Why(), "start the game again") && !T->can_start(0, 0, 0) && !T->run_end("Roguelike", "x"));
        Now(0, 0, 0, HOME); Wt(5000); CHECK(LoadHero(0)); Now(0, 0, 1, HOME); Wt(60000); CHECK(St() == N3RUN_BROKEN && g_titles == t); Untouched();  // it stays so until the game is started again
    }
    // the user's own case (12-26): a soul core use spent before the run, and the world start gives it back
    { Fresh(); Into(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); CHECK(LoadHero(0)); g_hero.uses = 77; Now(0, 0, 1, HOME); const int t = g_titles, w = g_written; Wt(9000); CHECK(St() == N3RUN_NONE && !g_rn_hold.on && g_written == w + 1 && g_titles == t); }
}
static void Slots(void) {
    // another character of his: compared with its own file
    Fresh(); g_slot = 1; Hero two = g_other; two.block[1][0] = 99; g_hero = two; GameSave(0); g_slot = 0; CHECK(LoadHero(0)); Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); CHECK(LoadHero(1)); g_real = g_hero;
    { Hero f; const int w = g_written; Now(0, 0, 1, HOME); Wt(9000); CHECK(St() == N3RUN_NONE && g_written == w + 1 && OwnFile(1, &f) && SameHero(&f, &g_real) && f.block[1][0] == 99 && OwnFile(0, &f) && f.block[1][0] != 99); }
    Fresh(); Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); g_keep = 5; CHECK(LoadHero(1)); g_keep = -1; Now(0, 0, 1, HOME); Wt(40000); CHECK(St() == N3RUN_BROKEN); Untouched();  // with something of the run in it
    // a new game: no file to compare with
    Fresh(); Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); g_slot = 7; memset(&g_hero, 0, sizeof g_hero); Now(0, 0, 1, HOME); Wt(9000); CHECK(St() == N3RUN_BROKEN); Untouched();
    // the file was changed by somebody else during the run (Steam Cloud, another device)
    Fresh(); Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); { static uint8_t s[SAVE]; Hero x = g_real; x.block[0][3] ^= 4; Seal(&x, s); CHECK(RnWriteFile(Slot(0, L"SAVEDATA.BIN"), s, SAVE)); } CHECK(LoadHero(0)); Now(0, 0, 1, HOME); Wt(40000); CHECK(St() == N3RUN_BROKEN);
}
static void NotStarted(void) {  // the character was not touched: all his again at once, and the game saves as ever
#define OVER(text) do { CHECK(St() == N3RUN_NONE && !g_rn_hold.on && !g_rn_files.on && strstr(RWhy(), text)); if (!strstr(RWhy(), text)) printf("  %s\n", RWhy()); const int w_ = g_written; GameSave(0); CHECK(g_written == w_ + 1 && Trophy(1) == 1 && Steam(6) == 1); CHECK(g_stashes == s); } while (0)
    int s;
    Fresh(); s = g_stashes; g_pmo[0x34] = 1; CHECK(!Begin()); g_pmo[0x34] = 0; OVER("online"); g_net[0x1DC] = 1; CHECK(!Begin()); g_net[0x1DC] = 0; OVER("co-op");
    g_reserved = 1; CHECK(!Begin()); g_reserved = 0; OVER("holds some of your items"); g_gd_net.due = 1; CHECK(!Begin()); g_gd_net.due = 0; OVER("holds some of your items");
    Now(1, 0, 1, SCROLL); CHECK(!Begin()); Now(0, 1, 0, HOME); CHECK(!Begin()); Now(0, 0, 0, HOME); CHECK(!Begin()); Now(0, 0, 1, HOME); OVER("no player");
    g_matchHeld = (int64_t)GetTickCount64(); CHECK(!Begin()); g_matchHeld = 0; OVER("boss fight"); SvSet(SV_HELD); CHECK(!Begin()); SvSet(SV_OFF); OVER("another mode"); CHECK(Pick(4) == 1 && !Begin()); g_sa.st = SA_OFF; g_sa_st = SA_OFF; OVER("Picture Scroll");
    { N3ScrollArenaReq r; memset(&r, 0, sizeof r); r.size = sizeof r; CHECK(!T->run_begin("Roguelike", &r) && !T->run_begin("", 0)); r.mission = SCROLL; r.size = 8; CHECK(!T->run_begin("Roguelike", &r)); }
    // inside a mission, and his way back could not be proven there: refused, all his again. (With it: OwnMission)
    { const uint32_t was = *Mode(); const LONG p = g_ol_proof; const int q = g_reqs; *Mode() = 2; g_ol_proof = 0; CHECK(Begin()); Wt(9000); OVER("inside a mission is not possible"); CHECK(g_reqs == q); *Mode() = was; g_ol_proof = p; }
    // the save before it does not come, or is not the character's
    g_autoMode = 1; CHECK(Begin()); Wt(16000); g_autoMode = 0; OVER("could not save"); g_saveErr = 5; CHECK(Begin()); Wt(16000); g_saveErr = 0; OVER("could not save"); g_kindSys = 1; CHECK(Begin()); Wt(30000); g_kindSys = 0; OVER("not your character");
    CHECK(Begin()); g_lose = 1; Wt(9000); g_lose = 0; OVER("not the one just written");                                          // the writer said yes, the file says no
    CHECK(Begin()); Wt(1250); CHECK(g_rn_hold.on); g_autoMode = 1; Wt(30000); g_autoMode = 0; OVER("does not save right now");   // no second save
    // called off, or a load comes, in every early state
    for (int k = 0; k < 14; ++k) { CHECK(Begin()); Wt((uint32_t)k * 250); if (RnTouched((int)g_rn_st) || g_rn_st >= RN_TRAVEL) { g_sa.st = SA_OFF; g_sa_st = SA_OFF; Wt(250); Fresh(); continue; } if (k & 1) T->run_end("Roguelike", "changed my mind"); else Now(0, 1, 0, HOME); Wt(250); Now(0, 0, 1, HOME); OVER(k & 1 ? "changed my mind" : "a load came"); }
    // the arena does not open
    g_reqMode = 1; CHECK(Begin()); Wt(5000); Wt(20000); g_reqMode = 0; OVER(""); CHECK(St() == N3RUN_NONE);
    // paused by the menu that asked for it: waited for
    { const int a = g_autos; g_game[0x58B] = 1; CHECK(Begin()); Wt(20000); CHECK(g_autos == a); g_game[0x58B] = 0; Wt(1500); CHECK(g_autos > a); T->run_end("Roguelike", "x"); Wt(500); OVER("x"); }
}
static void BadStash(void) {
    for (int k = 1; k <= 2; ++k) {  // it does nothing / it raises: what it did is not known, so the way out is the title
        Fresh(); CHECK(Begin()); Wt(5500); Taken(); g_before = Sum(&g_files); g_real = g_hero; g_stashBad = k; const int t = g_titles; Now(1, 1, 0, SCROLL); g_ch[0x2BEF] = kBytes[4]; Wt(500); Now(1, 0, 1, SCROLL); Wt(500); g_stashBad = 0;
        CHECK(g_titles == t + 1 && !T->run_ready("Roguelike") && strstr(RWhy(), "could not be put away")); Untouched(); ToTitle(); Back();
    }
}
static void FirstSave(void) {  // the compared save does not reach the disk: held on, tried again
    Fresh(); Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); CHECK(LoadHero(0)); g_saveErr = 112; Now(0, 0, 1, HOME); Wt(7000); CHECK(g_rn_hold.on && g_rn_files.on && St() == N3RUN_LEAVING); Untouched(); g_saveErr = 0; Wt(9000); Hero f; CHECK(St() == N3RUN_NONE && OwnFile(0, &f) && SameHero(&f, &g_real));
    // the game saves by itself first: that one is compared too, and the run is over with it
    Fresh(); Into(); Kit(); GameSave(0); T->run_end("Roguelike", "over"); Wt(250); ToTitle(); CHECK(LoadHero(0)); Now(0, 1, 0, HOME); Wt(500); GameSave(0); CHECK(!g_rn_hold.on && OwnFile(0, &f) && SameHero(&f, &g_real)); Now(0, 0, 1, HOME); Wt(500); CHECK(St() == N3RUN_NONE);
    // a save with the run's character while the title is on its way
    Fresh(); Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); GameSave(0); Untouched(); ToTitle(); GameSave(0); Untouched(); CHECK(g_rn_hold.on); Back();
}
static void Guarded(void) {  // what is missing means no run, before anything is asked of the game
#define NO(text) do { const int a_ = g_autos; CHECK(!Begin() && g_autos == a_ && St() == N3RUN_NONE); if (!strstr(RWhy(), text)) { CHECK(!text); printf("  %s\n", RWhy()); } } while (0)
    Fresh();
    { uint64_t* o = (uint64_t*)(B + IAT + 0x400) + I_OTHER; char* n = (char*)(B + *o + 2); strcpy(n, "CreateFile2"); NO("not held"); strcpy(n, "Sleep"); }
    { uint8_t k = *g_rn_trophyAt; *g_rn_trophyAt = 0x90; NO("achievement guard"); *g_rn_trophyAt = k; }
    { void** v = &g_vt[6]; void* mine = *v; *v = (void*)SteamCall; NO("Steam guard"); *v = mine; }
    { void** v = (void**)(B + IAT + 0x800) + I_MOVE; void* mine = *v; *v = (void*)MoveFileExW; NO("cannot be held"); *v = mine; }
    { uint8_t* c = (uint8_t*)(B + 0x5B6F37), k[5]; memcpy(k, c, 5); Rel(c + 1, B + WRITER); NO("save guard"); memcpy(c, k, 5); }
    CHECK(Begin()); Wt(250); T->run_end("Roguelike", "x"); Wt(250);
}
static void Before(void) {  // the first run of all: nothing was hooked yet
    Fresh(); uint8_t* const at = SiteFn(B + 0x5B6F37); void* const del = Imp(I_DEL), *const ach = g_vt[6]; uint64_t* t = (uint64_t*)(B + 0x300000) + (GD_N + 2 + SG_NATS) * 2; const uint64_t was = t[0];
    { uint8_t* u = (uint8_t*)(B + UNKNOWN); *u = 0xE8; Rel(u + 1, B + WRITER); NO("save backups cannot be protected"); CHECK(SiteFn(B + 0x5B6F37) == at && Imp(I_DEL) == del); memset(u, 0, 5); }
    t[0] = t[2]; NO("not found"); t[0] = was; CHECK(Imp(I_DEL) == del && g_vt[6] == ach);
    { uint8_t* e = (uint8_t*)(NATIVE(2) + 0x48 + 17); const uint8_t k = *e; *e = 0xBB; NO("not recognised"); *e = k; }
    { uint8_t* e = (uint8_t*)(B + TROPHY + 8); const uint8_t k = *e; *e = 0x90; NO("achievements cannot be held"); *e = k; }
    g_steamOff = 1; NO("Steam"); g_steamOff = 0; CHECK(Trophy(4) == 1 && Steam(6) == 1);
}
static void Cut(void) {  // the game is killed: what the next start finds
    wchar_t p[420], q[420]; Fresh(); CHECK(RnLookBack() == -1);
    for (int k = 0; k < 7; ++k) {
        Fresh(); CHECK(Begin()); Hero f;
        if (k == 0) { Wt(250); }                                                              // before the save
        if (k == 1) { Wt(1500); }                                                             // held, not copied yet
        if (k >= 2) { g_rn_hold.on = g_rn_files.on = 0; g_rn_st = RN_OFF; Fresh(); Into(); Kit(); }
        if (k >= 3) { T->run_end("Roguelike", "over"); Wt(250); ToTitle(); }
        if (k == 4) CHECK(LoadHero(0));
        if (k >= 5) { CHECK(LoadHero(0)); g_rn.stageMs = 60000; Now(0, 0, 1, HOME); Wt(9000); CHECK(!g_rn_hold.on && RnMarkPath(p, 420) && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES); g_rn.stageMs = 0; }  // between the first save and the marker's end
        if (k == 6) { static uint8_t s[SAVE]; Seal(&g_other, s); CHECK(RnWriteFile(Slot(0, L"SAVEDATA.BIN"), s, SAVE)); }  // ... and then somebody else changed it
        g_rn.tell[0] = 0; const int j = RnLookBack(); CHECK(j == (k < 2 ? -1 : k == 6 ? RN_M_CHANGED : RN_M_CLEAN) && (g_rn.tell[0] != 0) == (k == 6)); if (k < 6) CHECK(OwnFile(0, &f) && SameHero(&f, &g_real));
        CHECK(RnMarkPath(p, 420) && GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES && RnLookBack() == -1); g_rn.tell[0] = 0;
    }
    CHECK(RnJoin(q, 420, g_rn.home, L"run.marker.last") && GetFileAttributesW(q) != INVALID_FILE_ATTRIBUTES);
    Fresh(); Into(); CHECK(DeleteFileW(Slot(0, L"SAVEDATA.BIN")) && RnLookBack() == RN_M_GONE && strstr(g_rn.tell, "copy")); g_rn.tell[0] = 0;
    CHECK(RnMarkPath(p, 420) && RnWriteFile(p, "nioh3 run hold 1\nfile=x", 23) && RnLookBack() == -1 && GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES);
    // three copies at most
    { wchar_t c[420]; int n = 0; WIN32_FIND_DATAW f; RnJoin(c, 420, g_rn.home, L"copies\\run-*"); HANDLE h = FindFirstFileW(c, &f); if (h != INVALID_HANDLE_VALUE) { do ++n; while (FindNextFileW(h, &f)); FindClose(h); } CHECK(n == 3); }
}
// ---- the way out without the title screen
#define HE ((float*)(uintptr_t)(PlayerChar() + 0x110))
static int g_covers, g_coverOn, g_lifts, g_saveOn; static char g_saveT[96]; static int FakeCover(int on, const char* t, const char* s) { (void)s; if (!strstr(t, "Back to your character")) { g_saveOn = on; if (on) snprintf(g_saveT, sizeof g_saveT, "%s", s); return 1; } if (on) ++g_covers; else ++g_lifts; g_coverOn = on; return 1; }
static uint8_t g_cell[16][0x200], g_cobj[16][0x200]; static uint64_t FakeCell(uint64_t t, uint64_t i) { (void)t; return i < 16 ? (uint64_t)(uintptr_t)g_cell[i] : 0; }
static int g_homePuts; static void HomePut(uint64_t pl, const float* p, float yaw) { GAME_ALIGNED(p, 16); (void)pl; memcpy(HE, p, 12); g_at[3] = yaw; ++g_homePuts; }
static void OwnWorld(void) {
    static uint8_t am[0x200]; *(uint64_t*)(g_ch + 0x48) = (uint64_t)(uintptr_t)am; *(uint64_t*)(Stage() + 0x560) = 9;
    for (int i = 0; i < 16; ++i) { *(uint64_t*)(g_cell[i] + 0x30) = (uint64_t)(uintptr_t)g_cobj[i]; g_cobj[i][0x1F0] = 1; }
    Jump(B + 0x1C27010, (void*)HomePut); Jump(B + 0xD3B9C, (void*)FakeCell); Jump(B + 0x3A083C, (void*)FakeNop); Jump(B + 0xA429B4, (void*)FakeNop); Jump(B + 0x1C2A3CC, (void*)FakeNop); p_osdLoad = FakeCover;
}
static void OwnInto(void) { Fresh(); HE[0] = 1000; HE[1] = 50; HE[2] = 2000; g_covers = g_lifts = g_coverOn = g_homePuts = 0; Into(); HE[0] = 90000; Kit(); }
static int g_byReturn;
static void OwnAsk(void) { const int t = g_titles; CHECK(g_byReturn ? T->return_home() == 1 : T->run_end("Roguelike", "you died") == 1); Wt(250); CHECK(g_titles == t + 1 && St() == N3RUN_LEAVING && g_ol_way == OL_ASKED && !g_covers); ((void (*)(void))(B + TITLE))(); }  // the fade is over: the title's own step
static int Frames(int n) { for (int i = 0; i < n && g_modeAt != 3 && g_modeAt != 2; ++i) { ModeFrame(); Age(50); Tk(); GameSave(1); if (g_modeAt != 3) GameSave(0); } return g_modeAt; }  // the game tries to save all the while
static void Stand(float x) { Wt(500); g_homePuts = 0; Now(0, 0, 1, HOME); HE[0] = x; HE[1] = 50; HE[2] = 2000; }
static void OwnBack(int w) {  // compared, written once, over, in his place
    Hero f; for (int i = 0; i < 1500 && St() != N3RUN_NONE; ++i) { Age(20); Tk(); if (g_pw.st) Sleep(5); }
    CHECK(St() == N3RUN_NONE && !g_rn_hold.on && !g_rn_files.on && g_written == w + 1 && OwnFile(0, &f) && SameHero(&f, &g_real) && fabsf(HE[0] - 1000) < OL_NEAR && !g_coverOn && !g_olc.on && g_covers == 1 && g_ol_way == OL_OFF);
    wchar_t p[420]; CHECK(RnMarkPath(p, 420) && GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES && T->can_start(0, 0, 0) && Trophy(5) == 1); GameSave(0); CHECK(g_written == w + 2);
}
static void OwnTitle(const char* why) {  // the emergency exit: the title is there, and Continue is him
    CHECK(g_ol_way == OL_OFF && g_ol_failed && g_rn_st == RN_TITLE && g_rn_hold.on && g_rn_files.on && !g_olc.on); Untouched(); (void)why; g_bad = 0; g_loadLeft = 0;
    for (int i = 0; i < 4 && g_modeAt != 2; ++i) ModeFrame();
    CHECK(g_modeAt == 2 && !g_mode); Wt(3000); CHECK(g_rn_st == RN_LOAD && strstr(g_rn.tell, "Choose Continue") && strstr(g_rn.tell, "this time")); Untouched(); Back();
}
static void Own(void) {
    g_ol_find = Calls; OwnWorld();
    // the game's own save job: his save is written, its backups may still come: the files are not held before that job is over
    { static uint64_t m[8]; static uint8_t j[0x80]; m[0] = (uint64_t)(uintptr_t)j; *(uint64_t*)(B + 0x47F0000) = (uint64_t)(uintptr_t)m; g_sj.mgr = 0x47F0000; g_sj.busy = 0x3C; j[0x3C] = 0;
      Fresh(); const int a = g_autos; CHECK(Begin() == 1); Tk(); CHECK(g_autos == a + 1 && g_rn_hold.on); j[0x3C] = 1; Wt(3000); CHECK(g_rn_st == RN_SAVE && !g_rn_files.on); j[0x3C] = 0; Tk(); CHECK(g_rn_st != RN_SAVE && g_rn_files.on);
      for (int i = 0; i < 60 && g_rn_st != RN_TRAVEL; ++i) Wt(250); CHECK(g_rn_st == RN_TRAVEL); Wt(500); TsEnd("test"); memset(&g_sj, 0, sizeof g_sj); *(uint64_t*)(B + 0x47F0000) = 0; }
    // the loading screen from the click on: through both saves and the copy, until the scroll's own; a run that does not begin takes it down
    Fresh(); g_saveOn = 0; CHECK(Begin() == 1 && !g_saveOn); Tk(); CHECK(g_saveOn && !strcmp(g_saveT, "Hamamatsu") && St() == N3RUN_SAVING);
    for (int i = 0; i < 60 && g_rn_st != RN_TRAVEL; ++i) { CHECK(g_saveOn && g_sc_up); Wt(250); } Wt(500); CHECK(g_rn_st == RN_TRAVEL && g_saveOn && !g_sc_up && g_ts.active); TsEnd("test"); CHECK(!g_saveOn);
    Fresh(); g_autoMode = 1; CHECK(Begin() == 1); Wt(1000); CHECK(g_saveOn); Wt(30000); CHECK(St() == N3RUN_NONE && !g_saveOn && !g_sc_up); g_autoMode = 0;
    Fresh(); CHECK(Begin() == 1); Wt(500); CHECK(g_saveOn && T->run_end("Roguelike", "called off")); Wt(500); CHECK(St() == N3RUN_NONE && !g_saveOn); g_earlyMode = 2;  // from here to OwnLeaks the compare before the world gives no answer: the one in the world decides
    for (int k = 0; k < 4; ++k) {  // again and again, with what the first left behind
        OwnInto(); CHECK(g_ol_ready == 1); if (k == 2) Hours(8); g_byReturn = k == 2;  // Return is the same way
        const int r = g_realTitles, w = g_written, in = g_ingames, fr = g_freed, l = g_loads; OwnAsk(); CHECK(g_ol_way == OL_LOADING && g_covers == 1 && g_coverOn && g_nextIs == 1);
        CHECK(Frames(2) == 1 && g_rn_st == RN_TITLE); if (k == 3) { g_loadLeft = 100; for (int i = 0; i < 80; ++i) Frames(1); CHECK(g_rn_st == RN_TITLE && g_ol_way == OL_LOADING); }  // slow: nobody takes it for the title
        CHECK(Frames(100) == 3 && g_ingames == in + 1 && g_loads == l + 1 && g_freed == fr + 1 && g_rn_st == RN_LOAD && g_ol_way == OL_USED && g_coverOn && St() == N3RUN_LEAVING && g_sa_st == SA_OFF); Untouched();
        Stand(k == 1 ? 40000.f : 1100.f); Wt(1500); Untouched(); CHECK(g_rn_hold.on && g_coverOn);
        OwnBack(w); CHECK(g_realTitles == r && (g_homePuts > 0) == (k == 1));
        if (k == 1) CHECK(g_at[3] > 57 && g_at[3] < 58);
        if (k == 0) { Into(); Kit(); T->run_end("Roguelike", "over"); Wt(250); CHECK(g_ol_way == OL_ASKED); g_ol_way = 0; ToTitle(); Back(); }  // straight into the next one
    }
    g_byReturn = 0;
    // another map, or a place he cannot be put: said in the log, he stands where the game put him, and it is over
    OwnInto(); int w = g_written; OwnAsk(); CHECK(Frames(100) == 3); Stage()[0x500] = 0x96; Stand(40000); Wt(9000); CHECK(St() == N3RUN_NONE && !g_homePuts && !g_coverOn && g_written == w + 1); Stage()[0x500] = 0xB1;
    // a moment is waited for (paused), and not for ever. No other start meanwhile
    OwnInto(); OwnAsk(); CHECK(Frames(100) == 3); Stand(40000); for (int i = 0; i < 600 && g_rn_hold.on; ++i) { Age(20); RnTick(); } g_game[0x58B] = 1; Wt(5000); CHECK(g_ol_home == 1); CHECK(St() == N3RUN_LEAVING && !g_homePuts && g_coverOn && !Begin()); Wt(30000); g_game[0x58B] = 0; CHECK(St() == N3RUN_NONE && !g_coverOn);
}
static void OwnFails(void) {  // whatever goes wrong: the title, a line in the log, and his character from the untouched file
    for (int k = 1; k < BAD_N; ++k) {
        OwnInto(); const int r = g_realTitles; g_bad = k; if (k == BAD_NOMGR) g_mgrAt = 0; if (k == BAD_BUSY) g_mgr.res = 0;
        OwnAsk(); if (k != BAD_ALLOC && k != BAD_QUEUE) { CHECK(g_ol_way == OL_LOADING); for (int i = 0; i < 1500 && g_ol_way != OL_OFF; ++i) Frames(1); }
        CHECK(g_realTitles == r + 1); g_mgrAt = &g_mgr; g_mgr.res = 1; g_mgrUser[0x41] = 0; OwnTitle("");
    }
    // asked, and before the last step: online, a guard gone, the file changed, torn or gone
    for (int k = 0; k < 6; ++k) {
        OwnInto(); const int r = g_realTitles, l = g_loads; static uint8_t s[SAVE]; uint32_t n = 0; uint8_t* own = 0; void* del = Imp(I_DEL);
        CHECK(T->run_end("Roguelike", "over")); Wt(250); CHECK(g_ol_way == OL_ASKED);
        if (k == 0) g_net[0x1DC] = 1;
        if (k == 1) *(void**)(B + IAT + 0x800 + I_DEL * 8) = (void*)DeleteFileW;
        if (k >= 2) own = RnReadFile(Slot(0, L"SAVEDATA.BIN"), &n);
        if (k == 2) { Hero x = g_real; x.block[0][3] ^= 4; Seal(&x, s); RnWriteFile(Slot(0, L"SAVEDATA.BIN"), s, SAVE); }
        if (k == 3) { memcpy(s, own, SAVE); s[0x5000] ^= 1; RnWriteFile(Slot(0, L"SAVEDATA.BIN"), s, SAVE); }
        if (k == 4) RnWriteFile(Slot(0, L"SAVEDATA.BIN"), own, SAVE / 2);
        if (k == 5) DeleteFileW(Slot(0, L"SAVEDATA.BIN"));
        ((void (*)(void))(B + TITLE))(); CHECK(g_ol_way == OL_OFF && g_realTitles == r + 1 && g_loads == l && !g_covers && g_rn_hold.on);
        g_net[0x1DC] = 0; *(void**)(B + IAT + 0x800 + I_DEL * 8) = del; if (own) { RnWriteFile(Slot(0, L"SAVEDATA.BIN"), own, SAVE); g_before = Sum(&g_files); free(own); }
        OwnTitle("");
    }
    // online, a broken guard: never asked for. Not found on this version: the run is played, the title is the way out
    for (int k = 0; k < 3; ++k) {
        if (k == 2) { g_ol_ready = 0; g_ol_find = NoCalls; }
        OwnInto(); const int t = g_titles, r = g_realTitles; void* del = Imp(I_DEL);
        if (k == 0) g_net[0x1DC] = 1;
        if (k == 1) *(void**)(B + IAT + 0x800 + I_DEL * 8) = (void*)DeleteFileW;
        if (k == 2) CHECK(T->run_end("Roguelike", "over"));
        Wt(1500); CHECK(g_titles == t + 1 && g_ol_way == OL_OFF && g_rn_hold.on); ((void (*)(void))(B + TITLE))(); CHECK(g_realTitles == r + 1 && !g_covers); g_net[0x1DC] = 0; *(void**)(B + IAT + 0x800 + I_DEL * 8) = del; ToTitle(); Back();
    }
    g_ol_find = Calls; { const uint8_t k = *(uint8_t*)(B + TITLE); OwnInto(); CHECK(g_ol_ready == 1 && *(uint8_t*)(B + TITLE) == k); }  // ours stood there all the time: found again, not hooked twice
    // our mode never gets its turn: he still stands there, so the title is asked for again
    OwnInto(); { const int r = g_realTitles; OwnAsk(); g_nextIs = 0; const int t = g_titles; Wt(11000); CHECK(g_titles == t + 1); ((void (*)(void))(B + TITLE))(); CHECK(g_realTitles == r + 1); OwnTitle(""); }
}
static void Again(int l) {  // his save is loaded once more: no title screen, the loading screen says it
    CHECK(g_ol_way == OL_ASKED && g_rn_st == RN_TITLE && St() == N3RUN_LEAVING && g_rn_hold.on && g_rn_files.on && g_coverOn && strstr(g_el.stage, "once more")); GameSave(0); Untouched();
    const int r = g_realTitles; g_modeAt = 0; ((void (*)(void))(B + TITLE))(); CHECK(Frames(100) == 3 && g_loads == l + 2 && g_realTitles == r && g_coverOn);
}
static void Ended(void) {  // twice not him: he stays where he is, one message, nothing is saved, and no title screen however long he waits
    const int t = g_titles, r = g_realTitles; CHECK(St() == N3RUN_BROKEN && g_rn_hold.on && g_rn_files.on); Wt(500); CHECK(!g_coverOn && strstr(g_rn.tell, "start the game again")); g_rn.tell[0] = 0;
    Wt(200000); CHECK(!g_rn.tell[0]); Wt(200000); CHECK(g_rn.tell[0]); GameSave(0); GameSave(1); Untouched(); CHECK(g_titles == t && g_realTitles == r && St() == N3RUN_BROKEN && !Begin());
}
static void OwnLeaks(void) {  // something of the run survives this load: never saved. The same load once more; and again: the end, but no title
    for (int k = 0; k < BLOCKS; ++k) for (int twice = 0; twice < (k < 2 ? 2 : 1); ++twice) {
        OwnInto(); const int t = g_titles, w = g_written, l = g_loads; g_keep = k; OwnAsk(); CHECK(Frames(100) == 3); if (!twice) g_keep = -1; Stand(1000); for (int i = 0; i < 160 && g_ol_way == OL_USED; ++i) { Wt(250); Untouched(); }
        CHECK(g_titles == t + 2); Again(l); Stand(1100);
        if (!twice) { OwnBack(w); CHECK(g_titles == t + 2); continue; }
        Wt(40000); g_keep = -1; Ended(); CHECK(g_titles == t + 2 && g_loads == l + 2);
    }
    // the same over the title screen: Continue brought somebody else, so his save is loaded once more from there
    { OwnInto(); const int w = g_written, l = g_loads; T->run_end("Roguelike", "over"); Wt(250); g_ol_way = 0; ToTitle(); g_keep = 4; CHECK(LoadHero(0)); g_keep = -1; Stand(1000); for (int i = 0; i < 160 && g_ol_way == OL_OFF; ++i) Wt(250); CHECK(g_ol_way == OL_ASKED && !g_coverOn); Untouched(); g_modeAt = 0; ((void (*)(void))(B + TITLE))(); CHECK(Frames(100) == 3 && g_loads == l + 1 && g_coverOn); Stand(1100); OwnBack(w); }
    // online by then: this load cannot be asked for, so the title once, and after that the end
    { OwnInto(); const int r = g_realTitles; g_keep = 4; OwnAsk(); CHECK(Frames(100) == 3); Stand(1000); g_net[0x1DC] = 1; for (int i = 0; i < 160 && g_ol_way == OL_USED; ++i) Wt(250); CHECK(g_rn_st == RN_TITLE && g_ol_way == OL_OFF); ((void (*)(void))(B + TITLE))(); CHECK(g_realTitles == r + 1); ModeFrame(); Wt(3000); g_net[0x1DC] = 0; CHECK(g_rn_st == RN_LOAD && LoadHero(0)); g_keep = -1; Now(0, 0, 1, HOME); Wt(40000); Ended(); }
    // the game loads another slot: nobody chose it. A save that never comes. A world that never comes
    Fresh(); g_slot = 1; { Hero two = g_other; two.block[1][0] = 99; g_hero = two; GameSave(0); } g_slot = 0;
    { OwnInto(); const int w = g_written, l = g_loads; g_loadSlot = 1; OwnAsk(); CHECK(Frames(100) == 3); Stand(1000); for (int i = 0; i < 160 && g_ol_way == OL_USED; ++i) Wt(250); g_loadSlot = 0; Again(l); Stand(1100); OwnBack(w); }
    { OwnInto(); const int l = g_loads; OwnAsk(); CHECK(Frames(100) == 3); Stand(1000); g_autoMode = 1; for (int i = 0; i < 400 && g_ol_way == OL_USED; ++i) Wt(250); Again(l); Stand(1000); Wt(75000); g_autoMode = 0; Ended(); }
    OwnInto(); OwnAsk(); CHECK(Frames(100) == 3); Wt(OL_WORLD_MS + 1000); CHECK(g_rn_st == RN_TITLE && !g_coverOn); ((void (*)(void))(B + TITLE))(); OwnTitle("");
}
static int WaitDone(void) { for (int i = 0; i < 1500 && St() != N3RUN_NONE; ++i) { Age(20); Tk(); if (g_pw.st) Sleep(5); } return St() == N3RUN_NONE; }
static void OwnEarly(void) {  // the open field: compared before the world starts, so nothing the world does can count against him (12-26)
    wchar_t p[420]; Hero f; g_earlyMode = 0; g_worldMoves = 1;
    for (int k = 0; k < 2; ++k) {
        OwnInto(); const int w = g_written, e = g_early, t = g_titles, r = g_realTitles; OwnAsk(); CHECK(Frames(100) == 3 && g_early == e + 1 && !g_rn_hold.on && !g_rn_files.on && g_written == w + 2 && OwnFile(0, &f) && SameHero(&f, &g_real) && !SameHero(&g_hero, &g_real));
        CHECK(St() == N3RUN_LEAVING && g_coverOn && RnMarkPath(p, 420) && GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES); Stand(k ? 40000.f : 1100.f);
        CHECK(WaitDone() && !g_coverOn && g_ol_way == OL_OFF && g_titles == t + 1 && g_realTitles == r && (g_homePuts > 0) == k && T->can_start(0, 0, 0));
    }
    g_worldMoves = 0;
    { OwnInto(); const int e = g_early, w = g_written; T->run_end("Roguelike", "over"); Wt(250); g_ol_way = 0; ToTitle(); CHECK(LoadHero(0)); ((void (*)(void))(B + INGAME))(); CHECK(g_early == e + 1 && !g_rn_hold.on && g_written == w + 1); Now(0, 0, 1, HOME); CHECK(WaitDone()); }  // over the title, the same
    { OwnInto(); g_keep = 1; const int l = g_loads; OwnAsk(); CHECK(Frames(100) == 3 && g_rn_hold.on && g_loads == l + 1); g_keep = -1; Untouched(); Stand(1000); for (int i = 0; i < 160 && g_ol_way == OL_USED; ++i) Wt(250); Again(l); CHECK(!g_rn_hold.on); Stand(1100); CHECK(WaitDone()); }  // not him
}
static void OwnMission(void) {  // started from inside a mission: its save loads back into it, and "in the game" starts the mission anew. Proven in between
    wchar_t p[420]; Hero f; *Mode() = 2;  // Frames saves the system once more when the world is asked for: free again, so it is written too
    for (int k = 0; k < 4; ++k) {  // 0 the game put him elsewhere in it, 1 where he was, 2 another mission runs then, 3 it saves anew before he stands
        OwnInto(); CHECK(g_ol_proof); const int w = g_written, e = g_early, r = g_realTitles; OwnAsk(); CHECK(Frames(100) == 3 && g_early == e + 1 && g_ol_way == OL_USED && g_realTitles == r);
        CHECK(!g_rn_hold.on && !g_rn_files.on && g_written == w + 2 && OwnFile(0, &f) && SameHero(&f, &g_real) && !SameHero(&g_hero, &g_real) && St() == N3RUN_LEAVING && g_coverOn);
        CHECK(RnMarkPath(p, 420) && GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES && RnLookBack() == -1); Wt(45000); CHECK(St() == N3RUN_LEAVING && g_coverOn && !Begin());  // a long loading screen; killed here = his own save
        if (k == 3) { GameSave(0); CHECK(g_written == w + 3); }
        Stand(k == 1 ? 1100.f : 40000.f); if (k == 2) Now(0, 0, 1, HOME + 1);
        CHECK(WaitDone() && !g_coverOn && !g_olc.on && (g_homePuts > 0) == (k == 0 || k == 3) && g_ol_way == OL_OFF && T->can_start(0, 0, 0) && Trophy(5) == 1); const int w2 = g_written; GameSave(0); CHECK(g_written == w2 + 1);
    }
    // something of the run is left in any block: never saved. His save is loaded once more, still before the world; twice: the world with the hold on, no title
    for (int k = 0; k < BLOCKS; ++k) for (int twice = 0; twice < (k < 2 ? 2 : 1); ++twice) {
        OwnInto(); const int t = g_titles, r = g_realTitles, w = g_written, e = g_early, l = g_loads; g_keep = k; OwnAsk(); g_modeAt = 0;
        for (int i = 0; i < 200 && g_modeAt != 3 && g_modeAt != 2; ++i) { ModeFrame(); Age(50); Tk(); if (!twice && g_loads == l + 2) g_keep = -1; }
        g_keep = -1; CHECK(g_modeAt == 3 && g_loads == l + 2 && g_early == e + 2 && g_realTitles == r); Stand(1100);
        if (twice) { CHECK(g_written == w); Untouched(); Wt(1000); Ended(); CHECK(g_titles == t + 1); continue; }
        CHECK(!g_rn_hold.on && g_written == w + 1 && OwnFile(0, &f) && SameHero(&f, &g_real)); CHECK(WaitDone() && T->can_start(0, 0, 0) && g_titles == t + 1);
    }
    // the early save is not taken / raises / is refused by the disk: the mission has changed him, so the same load once more. Online from the start: over the title
    for (int k = 1; k < 5; ++k) {
        OwnInto(); const int t = g_realTitles, w = g_written, l = g_loads; g_earlyMode = k < 3 ? k : 0; if (k == 3) g_saveErr = 5;
        if (k == 4) g_net[0x1DC] = 1;
        CHECK(T->run_end("Roguelike", "over") == 1); Wt(250); g_modeAt = 0; ((void (*)(void))(B + TITLE))();
        for (int i = 0; i < 200 && g_modeAt != 3 && g_modeAt != 2; ++i) { ModeFrame(); Age(50); Tk(); if (g_loads == l + 2) g_saveErr = 0; }
        g_earlyMode = 0; g_saveErr = 0; g_net[0x1DC] = 0;
        if (k == 4) { CHECK(g_realTitles == t + 1 && g_modeAt == 2); Wt(3000); CHECK(g_rn_st == RN_LOAD && LoadHero(0)); ((void (*)(void))(B + INGAME))(); }
        else CHECK(g_modeAt == 3 && g_realTitles == t);
        if (k < 3) { CHECK(g_rn_hold.on); Untouched(); Stand(1000); for (int i = 0; i < 160 && g_ol_way == OL_USED; ++i) { Wt(250); Untouched(); } Again(l); }
        CHECK(!g_rn_hold.on && g_written >= w + 1 && OwnFile(0, &f) && SameHero(&f, &g_real)); Stand(1100); CHECK(WaitDone() && T->can_start(0, 0, 0));
    }
    // no run: nothing is asked for before the world
    { const int e = g_early; Fresh(); ((void (*)(void))(B + INGAME))(); CHECK(g_early == e); }
    *Mode() = 0; Fresh();
}
static void OwnCut(void) {  // killed at every step: the next start finds the file from before the run, or exactly his character
    g_earlyMode = 2;
    wchar_t p[420];
    for (int k = 0; k < 9; ++k) {
        OwnInto(); Hero f; const int w = g_written; CHECK(T->run_end("Roguelike", "over")); Wt(250);  // 0: the title is asked for
        if (k >= 1) ((void (*)(void))(B + TITLE))();                                               // 1: our mode is asked for
        if (k >= 2) CHECK(Frames(1) == 1);                                                          // 2: the world is gone
        if (k >= 3) { Frames(2); CHECK(g_loadLeft); }                                               // 3: in the middle of the load
        if (k >= 4) CHECK(Frames(100) == 3);                                                        // 4: loaded, the world starts
        if (k >= 5) { Stand(40000); Wt(250); }                                                      // 5: he stands there, nothing compared yet
        if (k <= 5) { Untouched(); CHECK(g_written == w); }
        if (k == 6) { g_rn.stageMs = 60000; for (int i = 0; i < 80 && g_rn_hold.on; ++i) Wt(250); CHECK(!g_rn_hold.on && g_written == w + 1 && RnMarkPath(p, 420) && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES); g_rn.stageMs = 0; }  // written, the marker is still there
        if (k >= 7) { for (int i = 0; i < 80 && !g_ol_home; ++i) Wt(250); CHECK(g_ol_home); if (k == 8) { Wt(250); CHECK(g_ol_home == 2 && g_pw.st); } }  // 7: over, not in his place yet. 8: on the way there
        g_rn.tell[0] = 0; CHECK(RnLookBack() == (k >= 7 ? -1 : RN_M_CLEAN) && !g_rn.tell[0] && OwnFile(0, &f) && SameHero(&f, &g_real));
        CHECK(RnMarkPath(p, 420) && GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES);
    }
    Fresh();
}
static void Captures(void) {
    Fresh(); CHECK(!T->run_capture("x")); Into(); Kit(); CHECK(!T->run_capture("a\\b") && !T->run_capture("") && !T->run_capture(0) && T->run_capture("in-run")); Wt(250); wchar_t p[420]; uint32_t n = 0; RnJoin(p, 420, g_rn.home, L"captures\\in-run.dec"); uint8_t* d = RnReadFile(p, &n); CHECK(d && n == SAVE && N3SvWhole(d, n) && !memcmp(d + N3SV_RECS + 36 + 8, g_hero.block[0], 96)); free(d); Untouched();
    T->run_end("Roguelike", "over"); Wt(250); ToTitle(); Back();
}
static int Cmd(const char* c, char* out) { wchar_t p[420]; uint32_t n = 0; RnJoin(p, 420, g_rn.home, L"test.cmd"); RnWriteFile(p, c, (uint32_t)strlen(c)); Sleep(520); RnTestPoll(); CHECK(GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES); RnJoin(p, 420, g_rn.home, L"test.out"); uint8_t* d = RnReadFile(p, &n); snprintf(out, 320, "%s", d ? (char*)d : ""); free(d); return n > 0; }
static void Commands(void) {  // the test commands: off without the setting
    char o[320]; Fresh(); wchar_t p[420]; RnJoin(p, 420, g_rn.home, L"test.cmd"); RnWriteFile(p, "end", 3); RnTestStart(); Sleep(520); RnTestPoll(); CHECK(!g_rn_test && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES); g_rn_test = 1;
    CHECK(Cmd("nonsense", o) && strstr(o, "=-1 ") && Cmd("begin", o) && strstr(o, "begin=-1") && Cmd("state", o) && strstr(o, "state=1 state=0") && Cmd("arenas", o) && strstr(o, "arenas=0") && Cmd("swap x", o) && strstr(o, "swap=-1") && !g_pw_ask && Cmd("swap x off", o) && strstr(o, "swap=1") && g_pw_ask); PwTick(0); CHECK(!g_pw_ask && !g_pw.st);
    char c[60]; snprintf(c, sizeof c, "begin %X 4\r\n", SCROLL); Taken(); CHECK(Cmd(c, o) && strstr(o, "begin=1 state=1") && Cmd("end", o) && strstr(o, "end=1")); Wt(500); CHECK(St() == N3RUN_NONE); g_rn_test = 0;
}
int main(void) {
    RnRules();
    InitializeCriticalSection(&g_logcs); snprintf(g_dir, sizeof g_dir, "%s", getenv("N3_RUN_TEST_LOG") ? getenv("N3_RUN_TEST_LOG") : "C:\\none");
    { wchar_t t[200]; GetTempPathW(200, t); _snwprintf(g_top, 259, L"%lsn3run_%lu", t, GetCurrentProcessId()); CreateDirectoryW(g_top, 0); SetEnvironmentVariableW(L"LOCALAPPDATA", g_top); wchar_t p[300]; const wchar_t* part[] = {L"KoeiTecmo", L"NIOH3", L"Savedata"}; wcscpy(p, g_top); for (int i = 0; i < 3; ++i) { wcscat(p, L"\\"); wcscat(p, part[i]); CreateDirectoryW(p, 0); } wcscpy(g_root, p);
      wcscat(p, L"_backup"); CreateDirectoryW(p, 0); wcscat(p, L"\\old.bin"); RnWriteFile(p, "old", 3); _snwprintf(p, 299, L"%ls\\%ls", g_root, kAcc); CreateDirectoryW(p, 0); for (int i = -1; i < 8; ++i) if (i < 2) { wchar_t* s = Slot(i, L""); s[wcslen(s) - 1] = 0; CreateDirectoryW(s, 0); } }
    B = (uintptr_t)VirtualAlloc(0, 0x4800000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE); CHECK(B != 0); if (!B) return 1;
    FakeScripts(); MakeGame(); g_gd_table = 0; Imports(); MoreGame(); TitleCode(); Jump(B + 0x356018, (void*)FakeYaw); BmHooks(); GdInstall(0); CHECK(g_gd_isRes != 0);
    static Nioh3CoreApi core; memset(&core, 0, sizeof core); core.version = 4; core.size = sizeof core; core.ctx_get = CtxGet; g_core = &core;
    g_sg_thread = 1; g_sg_seedFor = -1; g_nrows = 0; g_tp_table_once = 1; static uint8_t stage[0x2000]; *(uint64_t*)(B + 0x45B9E58) = (uint64_t)(uintptr_t)stage; stage[0x500] = 0xB1; stage[0x889] = 5; as_kg_known = 1;
    for (int i = 0; i < BLOCKS; ++i) for (int j = 0; j < 96; ++j) g_other.block[i][j] = (uint8_t)(i * 31 + j); g_other.time = 250; g_other.clock = 1000; g_other.uses = 4;
#define PART(f) do { const uint32_t t_ = GetTickCount(); const int b_ = g_f; Log("TEST: " #f); f(); printf("  %-10s %5lu ms, %d failed\n", #f, GetTickCount() - t_, g_f - b_); fflush(stdout); } while (0)
    PART(Before); PART(Whole); PART(OwnGear); PART(SystemSave); PART(Exits); PART(OtherMap); PART(Leaks); PART(Slots); PART(NotStarted); PART(BadStash); PART(FirstSave); PART(Guarded); PART(Cut); PART(Captures); PART(Commands); PART(Own); PART(OwnFails); PART(OwnLeaks); PART(OwnEarly); PART(OwnMission); PART(OwnCut);
    RnWalk(g_root, L"", RnDrop, g_root, 0); RnWalk(g_top, L"", RnDrop, g_top, 0); RemoveDirectoryW(g_top); CHECK(GetFileAttributesW(g_top) == INVALID_FILE_ATTRIBUTES);
    printf("%s trips_run_test: %d checks, %d failed\n", g_f ? "FAIL" : "PASS", g_n, g_f);
    fflush(stdout); TerminateProcess(GetCurrentProcess(), g_f != 0); return 0;
}
