// bosses_calc_test.c - the Bosses tool's pure logic (bosses_calc.h) and the shared bar rules (common/boss_gauge_calc.h).
// Usage: bosses_calc_test.exe [path to Nioh3Training_arenas.tsv] (the catalogue checks run on the real table when given).
#include <stdio.h>
#include <stdlib.h>
#include "../bosses_calc.h"
#include "../../../common/boss_gauge_calc.h"

static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static BsTable T;

static void TestSlots(void) {
    BsInit(&T);
    BsSlot* a = BsAlloc(&T, N3_BK_SPAWNED, "BossRush");
    BsSlot* b = BsAlloc(&T, N3_BK_SPAWNED, "Jumpscare");
    CHECK(a && b && a->id == 1 && b->id == 2 && a->state == N3_BS_LOADING);
    CHECK(!strcmp(a->tag, "BossRush") && BsFind(&T, 2) == b && !BsFind(&T, 0) && !BsFind(&T, 99));
    CHECK(BsSetState(&T, a, N3_BS_ALIVE) == N3_BEV_SPAWNED && T.ev[N3_BEV_SPAWNED] == 1);
    CHECK(BsSetState(&T, a, N3_BS_ALIVE) == 0);  // no change, no event
    CHECK(BsSetState(&T, a, N3_BS_DEAD) == N3_BEV_DIED && T.ev[N3_BEV_DIED] == 1);
    CHECK(BsSetState(&T, a, N3_BS_GONE) == N3_BEV_GONE && !BsLive(a));
    CHECK(BsSetState(&T, b, N3_BS_FAILED) == N3_BEV_FAILED && T.ev[N3_BEV_FAILED] == 1);
    // fill the table; finished slots are reused but ids keep growing
    int last = 0;
    for (int i = 0; i < BS_MAX - 2; ++i) { BsSlot* s = BsAlloc(&T, N3_BK_SPAWNED, "x"); CHECK(s != 0); if (s) last = s->id; }
    CHECK(last == BS_MAX);
    BsSlot* r = BsAlloc(&T, N3_BK_EXTERNAL, "Training");
    CHECK(r && r->id == BS_MAX + 1 && r->kind == N3_BK_EXTERNAL);
    BsSlot* r2 = BsAlloc(&T, N3_BK_SPAWNED, "y");
    CHECK(r2 && r2->id == BS_MAX + 2);
    CHECK(BsAlloc(&T, N3_BK_SPAWNED, "z") == 0);  // full: every slot live
    // a GONE slot that still holds a ref or a pending delete is not reused
    BsSlot* g = BsFind(&T, 3); BsSetState(&T, g, N3_BS_GONE); g->reqd = 1;
    CHECK(BsAlloc(&T, N3_BK_SPAWNED, "z") == 0);
    g->reqd = 0; g->del = 1;
    CHECK(BsAlloc(&T, N3_BK_SPAWNED, "z") == 0);
    g->del = 2;
    CHECK(BsAlloc(&T, N3_BK_SPAWNED, "z") != 0);
}

static void TestRefs(void) {
    BsInit(&T);
    BsSlot* a = BsAlloc(&T, N3_BK_SPAWNED, "a"); a->chr = 100; a->reqd = 1;
    BsSlot* b = BsAlloc(&T, N3_BK_SPAWNED, "b"); b->chr = 100;
    BsSlot* c = BsAlloc(&T, N3_BK_SPAWNED, "c"); c->chr = 200;
    BsSetState(&T, a, N3_BS_GONE); a->goneAt = 1000;
    CHECK(!BsRefDue(a, 1000 + BS_RELEASE_AFTER_MS - 1, 0));
    CHECK(BsRefDue(a, 1000 + BS_RELEASE_AFTER_MS, 0));
    CHECK(!BsRefDue(a, 1000 + BS_RELEASE_AFTER_MS, 1));  // a load is running: wait
    CHECK(BsRefHeir(&T, 0) == 1);                       // b (same character, live) takes the ref
    BsSetState(&T, b, N3_BS_GONE);
    CHECK(BsRefHeir(&T, 0) == -1);                      // nobody else uses chr 100: release it
    b->del = 1;
    CHECK(BsRefHeir(&T, 0) == 1);                       // a pending delete still uses the character
    (void)c;
}

static void TestOwners(void) {
    BsInit(&T);
    BsSlot* a = BsAlloc(&T, N3_BK_SPAWNED, "a"); a->owner = 555;
    BsSlot* b = BsAlloc(&T, N3_BK_SPAWNED, "b"); b->tOwn = 0;
    CHECK(BsOwnerReserved(&T, 555) && !BsOwnerReserved(&T, 556) && !BsOwnerReserved(&T, 0));
    CHECK(BsOwnerDecide(&T, b, 777, 10) == 1);
    CHECK(BsOwnerDecide(&T, b, 1, BS_OWNER_WAIT_MS - 1) == 0);  // only the player is free: wait a bit
    CHECK(BsOwnerDecide(&T, b, 1, BS_OWNER_WAIT_MS) == 1);      // then the player owns it
    a->owner = 1;
    CHECK(BsOwnerDecide(&T, b, 1, BS_OWNER_WAIT_MS) == -1);     // the player owns a live boss already
    BsSetState(&T, a, N3_BS_GONE);
    CHECK(!BsOwnerReserved(&T, 1) && BsOwnerDecide(&T, b, 1, BS_OWNER_WAIT_MS) == 1);
    // the shared owner rule (Training, BossInsert, Jumpscare, the tool)
    CHECK(N3OwnerBusy(5, 0, 1, 1) == 1 && N3OwnerBusy(5, 0, 1, 0) == 0);
    CHECK(N3OwnerBusy(5, 5, 0, 1) == 1 && N3OwnerBusy(5, 6, 0, 1) == 0 && N3OwnerBusy(5, 0, 0, 1) == 0);
    CHECK(N3_DYN_HANDLE(0x1234) == 0x10001234u);
}

// One tick of BsTrack's table check: inTable = the game has the actor for this handle now.
static void Look(BsSlot* s, uint64_t now, uint64_t inTable) {
    if (inTable) s->actor = inTable; else if (BsMissingIsGone(s, now)) BsSetState(&T, s, N3_BS_GONE);
}
// The Frame Meter stayed hidden for a whole fight: the tick fell between slot_add and the actor's arrival and called the boss gone.
static void TestRegister(void) {
    BsInit(&T);
    BsSlot* s = BsAlloc(&T, N3_BK_EXTERNAL, "Training");
    BsRegister(s, 0x303D3DB7u, 42450, 1000);
    CHECK(s->state == N3_BS_ALIVE && s->owner == 0x003D3DB7u && s->chr == 42450);
    Look(s, 1000, 0); CHECK(BsLive(s));                 // the tick right behind the registration
    Look(s, 999, 0); CHECK(BsLive(s));                  // a tick whose clock was read before it
    Look(s, 1015, 0xA0); CHECK(BsLive(s) && s->actor == 0xA0);
    Look(s, 1065, 0); CHECK(s->state == N3_BS_GONE);    // seen once: leaving the table counts at once, as before
    s = BsAlloc(&T, N3_BK_EXTERNAL, "Training");
    BsRegister(s, 0x303D3DB7u, 42450, 2000);
    Look(s, 2000 + BS_APPEAR_MS - 1, 0); CHECK(BsLive(s));
    Look(s, 2000 + BS_APPEAR_MS, 0); CHECK(s->state == N3_BS_GONE);  // it never came: not listed for ever
    // a respawn under the same handle while the old boss is still listed, alive or dead
    s = BsAlloc(&T, N3_BK_EXTERNAL, "Training");
    BsRegister(s, 0x303D3DB7u, 42450, 9000); Look(s, 9050, 0xA0); BsSetState(&T, s, N3_BS_DEAD); s->deadAt = 9500;
    BsRegister(s, 0x303D3DB7u, 42450, 9600); CHECK(s->state == N3_BS_ALIVE && !s->actor && !s->deadAt);
    Look(s, 9601, 0); CHECK(BsLive(s));
    Look(s, 9650, 0xB0); CHECK(s->state == N3_BS_ALIVE && s->actor == 0xB0);
    // a boss of the summon service is only tracked once it was seen: unchanged
    s = BsAlloc(&T, N3_BK_SPAWNED, "BossRush"); BsSetState(&T, s, N3_BS_ALIVE); s->t0 = 9600;
    Look(s, 9650, 0); CHECK(s->state == N3_BS_GONE);
}

static void TestDespawn(void) {
    CHECK(BsDespawnPlan(0, 1, 1, 1) == BS_DP_FORGET);
    CHECK(BsDespawnPlan(1, 0, 0, 1) == BS_DP_DELETE);
    CHECK(BsDespawnPlan(1, 1, 0, 1) == BS_DP_FADE && BsDespawnPlan(1, 0, 1, 0) == BS_DP_FADE);
    BsSlot s; memset(&s, 0, sizeof s);
    s.id = 1; s.flags = N3_SP_AUTOCLEAN; s.state = N3_BS_DEAD; s.deadAt = 5000;
    CHECK(!BsAutoFadeDue(&s, 5000 + BS_FADE_AFTER_MS - 1) && BsAutoFadeDue(&s, 5000 + BS_FADE_AFTER_MS));
    s.del = 1; CHECK(!BsAutoFadeDue(&s, 99999));
    s.del = 0; s.flags = 0; CHECK(!BsAutoFadeDue(&s, 99999));
}

static void TestBar(void) {
    uint64_t tv = 0;
    CHECK(!BsBarDue(100, 0, 0, &tv) && tv == 0);
    CHECK(!BsBarDue(200, 0, 1, &tv) && tv == 200);
    CHECK(!BsBarDue(200 + BS_BAR_VIS_MS - 1, 0, 1, &tv));
    CHECK(!BsBarDue(300, 0, 0, &tv) && tv == 0);  // a load cover resets the wait
    CHECK(!BsBarDue(400, 0, 1, &tv) && BsBarDue(400 + BS_BAR_VIS_MS, 0, 1, &tv));
    tv = 0; CHECK(BsBarDue(BS_BAR_MAX_WAIT_MS, 0, 0, &tv));  // never visible: give up waiting
    uint32_t ids[3];
    N3GaugeIds(1, 11, 1, 22, ids); CHECK(ids[0] == 11 && ids[1] == 22 && ids[2] == 0);
    N3GaugeIds(0, 11, 1, 22, ids); CHECK(ids[0] == 22 && ids[1] == 0);
    N3GaugeIds(0, 11, 0, 22, ids); CHECK(ids[0] == 0);
    CHECK(N3BarHideKind(0, 1) == BH_NONE && N3BarHideKind(1, 1) == BH_REBUILD && N3BarHideKind(1, 0) == BH_FULL);
    CHECK(N3Bar2Id(3) == 0x7FFF2003u && N3ToolBarId(7) == 0x7FFE0007u && N3ToolBarId(0x1001) == 0x7FFE0001u);
    CHECK(N3IsToolBarId(0x7FFE0123u) && !N3IsToolBarId(0x7FFF0001u) && !N3IsToolBarId(0x7FFF2000u));
    CHECK(N3IsTrainingBarId(0x7FFF0001u) && N3IsTrainingBarId(0x7FFF2005u) && !N3IsTrainingBarId(0x7FFE0001u));
}

static void TestModeLife(void) {
    BsMode m; memset(&m, 0, sizeof m);
    CHECK(BsModeStep(&m, 0, 0) == 0);
    CHECK(BsModeStep(&m, 1, 0) == N3_BEV_BOSSMODE_START);
    CHECK(BsModeStep(&m, 2, 1) == 0);                    // a second boss joins, one dead
    CHECK(BsModeStep(&m, 0, 0) == 0 && !m.open);         // closed with a boss alive: death / leave / reload, not a win
    CHECK(BsModeStep(&m, 1, 0) == N3_BEV_BOSSMODE_START);
    CHECK(BsModeStep(&m, 1, 1) == 0);                    // dead, HUD still up
    CHECK(BsModeStep(&m, 0, 0) == N3_BEV_BOSSMODE_END);  // closed with every boss dead: a win
    CHECK(BsModeStep(&m, 0, 0) == 0);                    // once
    CHECK(BsModeStep(&m, 1, 1) == N3_BEV_BOSSMODE_START && BsModeStep(&m, 1, 0) == 0 && BsModeStep(&m, 0, 0) == 0);  // next phase revived
    BsLife l; memset(&l, 0, sizeof l);
    CHECK(BsLifeStep(&l, 1, 1) == 0);  // first sample already dead: not counted (joined mid-death)
    CHECK(BsLifeStep(&l, 1, 0) == 0 && BsLifeStep(&l, 1, 1) == 1 && BsLifeStep(&l, 1, 1) == 0);
    CHECK(BsLifeStep(&l, 0, 0) == 0 && BsLifeStep(&l, 1, 1) == 0);  // reload in between: no double count
    CHECK(BsLifeStep(&l, 1, 0) == 0 && BsLifeStep(&l, 1, 1) == 1);
}

static void TestInfo(void) {
    BsSlot s; memset(&s, 0, sizeof s);
    s.id = 7; s.kind = N3_BK_SPAWNED; s.state = N3_BS_ALIVE; s.chr = 803396; s.handle = 0x10000042; s.actor = 0x1234; s.hp = 50; s.hpMax = 100;
    s.owner = 0x42; s.mission = 0xC1D9; snprintf(s.tag, sizeof s.tag, "BossRush");
    N3BossInfo i; memset(&i, 0xCC, sizeof i); i.size = sizeof i;
    BsInfoFill(&s, &i);
    CHECK(i.size == sizeof i && i.slot == 7 && i.chr == 803396 && i.hp == 50 && i.hp_max == 100 && i.mission == 0xC1D9 && !strcmp(i.owner, "BossRush"));
    // an older, smaller caller struct: only its bytes are written
    unsigned char buf[sizeof(N3BossInfo) + 8]; memset(buf, 0xAB, sizeof buf);
    N3BossInfo* small = (N3BossInfo*)buf; small->size = 16;
    BsInfoFill(&s, small);
    CHECK(small->size == 16 && buf[16] == 0xAB && buf[sizeof buf - 1] == 0xAB);
}

static void TestCatalogue(const char* path) {
    static BsCat c;
    char text[] = "# comment\n"
                  "0xC1D9\t557889\t0xDF\t803396\t555606\t1\t2\t3\t4\t5\t6\t7\tstart\tRC1D9\tTokugawa Kunimatsu\n"
                  "0xC1D9\t0\t0xDF\t803396\t0\t0\t0\t0\t0\t0\t0\t0\tarena\tS803396\tTokugawa Kunimatsu\n"
                  "0x5000\t0\t0x10\t900001\t0\t0\t0\t0\t0\t0\t0\t0\tsummon\tR5000\tSummon Only\n"
                  "0x5001\t0\t0x10\t900001\t0\t0\t0\t0\t0\t0\t0\t0\tarena\tR5001\tSummon Only\n";
    CHECK(BsCatParse(&c, text) == 4);
    CHECK(BsCatChr(&c, 0xC1D9, 0) == 803396);
    CHECK(BsCatChr(&c, 0x5000, 0) == 900001);   // summon-only row
    CHECK(BsCatChr(&c, 0x9999, 0) == 0);        // unknown mission
    CHECK(BsCatChr(&c, 12345, 1) == 12345 && BsCatChr(&c, 0, 1) == 0);
    CHECK(!strcmp(BsCatName(&c, 803396), "Tokugawa Kunimatsu") && !strcmp(BsCatName(&c, 1), ""));
    {   // bosses v2 name(): own name (cut before " (") or the full row name
        static BsCat d; char t2[] = "0xC1DA\t0\t0xDF\t22178\t0\t0\t0\t0\t0\t0\t0\t0\tstart\tRC1DA\tKajiwara Kagetoki (Subterfuge at the Abandoned Shrine)\n";
        char o[96];
        CHECK(BsCatParse(&d, t2) == 1);
        CHECK(BsCatNameCopy(&d, 22178, 0, o, (int)sizeof o) == 1 && !strcmp(o, "Kajiwara Kagetoki"));
        CHECK(BsCatNameCopy(&d, 22178, 1, o, (int)sizeof o) == 1 && !strcmp(o, "Kajiwara Kagetoki (Subterfuge at the Abandoned Shrine)"));
        CHECK(BsCatNameCopy(&d, 1, 0, o, (int)sizeof o) == 0 && o[0] == 0 && BsCatNameCopy(&d, 0, 0, o, (int)sizeof o) == 0);
        CHECK(BsCatNameCopy(&d, 22178, 0, o, 5) == 1 && !strcmp(o, "Kaji"));
    }
    uint32_t m[8];
    CHECK(BsCatChrMissions(&c, 900001, m, 8) == 1 && m[0] == 0x5001);  // the summon row is not a mission of its own
    CHECK(BsCatChrMissions(&c, 803396, m, 8) == 1 && m[0] == 0xC1D9);
    if (!path) { printf("catalogue: no arena table given, real-table checks skipped\n"); return; }
    FILE* f = fopen(path, "rb");
    if (!f) { printf("FAIL cannot open %s\n", path); ++g_fail; return; }
    static char big[1 << 20];
    size_t n = fread(big, 1, sizeof big - 1, f); fclose(f); big[n] = 0;
    const int rows = BsCatParse(&c, big);
    CHECK(rows > 100);
    CHECK(BsCatChr(&c, 0x1CBC, 0) == 307259);   // Yamagata Masakage (arena row R1CBC)
    CHECK(BsCatChr(&c, 0x0034, 0) == 947280);   // Jakotsu-baba
    int summonable = 0;
    for (int i = 0; i < c.n; ++i) if (c.r[i].mission && BsCatChr(&c, c.r[i].mission, 0)) ++summonable;
    CHECK(summonable > 50);
    printf("catalogue: %d rows, %d with a summonable mission\n", rows, summonable);
}

static void TestHpThou(void) {  // v3 hp_set (was Boss Rematch's StagedHpFromThou behind Nioh3Training_SetPlacementHpPct)
    CHECK(BsHpFromThou(0, 500) == 0 && BsHpFromThou(1000, 0) == 0 && BsHpFromThou(1000, -3) == 0);
    CHECK(BsHpFromThou(1000, 500) == 500 && BsHpFromThou(1000, 1000) == 1000 && BsHpFromThou(1000, 5000) == 1000);
    CHECK(BsHpFromThou(3, 1) == 1);  // never 0 for a real write
    CHECK(BsHpFromThou(12345, 333) == 4110);  // 12345 x 0.333 = 4110.885 -> 4110
    CHECK(BsHpFromThou(0xFFFFFFFFFFFFull, 500) == 0x7FFFFFFFFFFFull);  // no overflow on a huge max
}

static void TestTextCopy(const char* self) {  // v4 catalogue()
    char path[600], b[32];
    snprintf(path, sizeof path, "%s.catalogue.tmp", self);
    remove(path);
    memset(b, 'x', sizeof b);
    CHECK(BsTextCopy(path, 0, 0) == 0 && BsTextCopy(path, b, sizeof b) == 0 && b[0] == 0);  // no table
    FILE* f = fopen(path, "wb"); CHECK(f != 0); if (!f) return;
    fclose(f);
    CHECK(BsTextCopy(path, 0, 0) == 0);  // an empty one is no table
    f = fopen(path, "wb"); fwrite("id\tname\r\nR1\tA\n", 1, 14, f); fclose(f);
    CHECK(BsTextCopy(path, 0, 0) == 14 && BsTextCopy(path, b, 0) == 14);  // the length only
    CHECK(BsTextCopy(path, b, sizeof b) == 14 && !memcmp(b, "id\tname\r\nR1\tA\n", 15));  // the bytes as they are, plus the 0
    CHECK(BsTextCopy(path, b, 15) == 14 && b[13] == '\n' && b[14] == 0);
    memset(b, 'x', sizeof b);
    CHECK(BsTextCopy(path, b, 5) == 14 && !strcmp(b, "id\tn") && b[5] == 'x');  // too small: cut, never past cap
    remove(path);
}

static void TestFavs(void) {
    static BsFavs f;
    BsFavParse(&f, "R1CBC\r\n\r\nbad id\nE-12\nR1CBC\nT_a-1");
    CHECK(f.n == 3 && BsFavAt(&f, "R1CBC") == 0 && BsFavAt(&f, "E-12") == 1 && BsFavAt(&f, "T_a-1") == 2 && BsFavAt(&f, "bad id") < 0 && BsFavAt(&f, 0) < 0);
    CHECK(BsFavPut(&f, "R1CBC", 5, 0) && f.n == 2 && BsFavAt(&f, "E-12") == 0 && BsFavAt(&f, "T_a-1") == 1);
    CHECK(BsFavPut(&f, "R1CBC", 5, 0) && f.n == 2 && BsFavPut(&f, "E-12", 4, 1) && f.n == 2);  // as it is already
    CHECK(!BsFavPut(&f, 0, 0, 1) && !BsFavPut(&f, "", 0, 1) && !BsFavPut(&f, "a b", 3, 1) && !BsFavPut(&f, "12345678901234567890123456789012", 32, 1) && f.n == 2);
    CHECK(BsFavPut(&f, "1234567890123456789012345678901", 31, 1) && f.n == 3);
    char k[8];
    for (int i = 0; f.n < BS_FAV_MAX; ++i) { snprintf(k, sizeof k, "x%d", i); CHECK(BsFavPut(&f, k, (int)strlen(k), 1)); }
    CHECK(!BsFavPut(&f, "more", 4, 1) && f.n == BS_FAV_MAX && BsFavPut(&f, "E-12", 4, 1) && BsFavPut(&f, "E-12", 4, 0) && BsFavPut(&f, "more", 4, 1));
}

int main(int argc, char** argv) {
    TestFavs();
    TestTextCopy(argv[0]);
    TestHpThou(); TestSlots(); TestRefs(); TestOwners(); TestRegister(); TestDespawn(); TestBar(); TestModeLife(); TestInfo();
    TestCatalogue(argc > 1 ? argv[1] : 0);
    printf("bosses_calc_test: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
