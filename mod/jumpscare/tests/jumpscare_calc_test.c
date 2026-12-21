// jumpscare_calc_test.c - offline tests for jumpscare_calc.h (settings, roll timer, roll, safe gate, area epoch, ring placement,
// picks, wave state machine) and common/arena_tsv.h (the roster row parser shared with Training). Exit 0 = PASS.
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../jumpscare_calc.h"
#include "../../common/arena_tsv.h"
#include "../jumpscare_roster_gen.h"

static int g_fail, g_n;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static JsGateIn SafeGate(void) {
    JsGateIn g; memset(&g, 0, sizeof g);
    g.gameMain = 1; g.gsOk = 1; g.seq = 0; g.stage = 5; g.player = 1; g.online = 0; g.fadeAlpha = 0;
    return g;
}

static void TestCfg(void) {
    JsCfg c; JsCfgDefaults(&c);
    CHECK(c.enabled == 0);  // OFF by default
    CHECK(c.count == 10 && c.chancePct == 3 && c.minSec == 180 && c.maxSec == 360 && c.despawnSec == 180 && c.debugKey == 0);
    c.minSec = 400; c.maxSec = 100; c.count = 99; c.ringM = 20; c.leaveM = 25; c.chancePct = 300; c.enabled = 7;
    JsCfgSanitize(&c);
    CHECK(c.minSec == 100 && c.maxSec == 400);
    CHECK(c.count == JS_MAX && c.chancePct == 100 && c.enabled == 1);
    CHECK(c.leaveM == 40);  // at least twice the ring
    c.count = 0; c.ringM = 0; c.despawnSec = 1; JsCfgSanitize(&c);
    CHECK(c.count == 1 && c.ringM == 3 && c.despawnSec == 10);
}

static void TestRoll(void) {
    JsCfg c; JsCfgDefaults(&c); JsCfgSanitize(&c);
    uint32_t r = 12345;
    for (int i = 0; i < 2000; ++i) {
        const uint64_t at = JsNextRollAt(1000, &c, &r);
        CHECK(at >= 1000 + 180000 && at <= 1000 + 360000);
        if (at < 1000 + 180000 || at > 1000 + 360000) break;
    }
    { uint32_t a = 7, b = 7; CHECK(JsRand(&a) == JsRand(&b)); uint32_t z = 0; CHECK(JsRand(&z) != 0); }
    int hits0 = 0, hits100 = 0, hits3 = 0;
    for (int i = 0; i < 20000; ++i) { hits0 += JsRollHit(&r, 0); hits100 += JsRollHit(&r, 100); hits3 += JsRollHit(&r, 3); }
    CHECK(hits0 == 0 && hits100 == 20000);
    CHECK(hits3 > 400 && hits3 < 800);  // ~600 expected
    // the gaps are jittered: not all the same
    uint64_t a = JsNextRollAt(0, &c, &r), b = JsNextRollAt(0, &c, &r), d = JsNextRollAt(0, &c, &r);
    CHECK(!(a == b && b == d));
}

static void TestGate(void) {
    JsGateIn g = SafeGate();
    CHECK(JsGate(&g) == JS_G_OK);
    g = SafeGate(); g.gameMain = 0; g.gs2 = 1; g.playerDead = 1; CHECK(JsGate(&g) == JS_G_TITLE);
    g = SafeGate(); g.gsOk = 0; CHECK(JsGate(&g) == JS_G_LOADING);
    g = SafeGate(); g.gs2 = 1; CHECK(JsGate(&g) == JS_G_LOADING);
    g = SafeGate(); g.seq = 1; CHECK(JsGate(&g) == JS_G_LOADING);
    g = SafeGate(); g.seq = 15; CHECK(JsGate(&g) == JS_G_LOADING);
    g = SafeGate(); g.seq = 16; CHECK(JsGate(&g) == JS_G_OK);
    g = SafeGate(); g.seq = 0xFFFFFFFFu; CHECK(JsGate(&g) == JS_G_OK);  // SeqState unreadable reads as -1: the other checks decide
    g = SafeGate(); g.stage = 3; CHECK(JsGate(&g) == JS_G_STAGE);
    g = SafeGate(); g.player = 0; CHECK(JsGate(&g) == JS_G_NOPLAYER);
    g = SafeGate(); g.playerDead = 1; g.gs3 = 1; CHECK(JsGate(&g) == JS_G_DEAD);
    g = SafeGate(); g.gs3 = 1; CHECK(JsGate(&g) == JS_G_PAUSED);
    g = SafeGate(); g.gs4 = 1; CHECK(JsGate(&g) == JS_G_PAUSED);
    g = SafeGate(); g.eventScene = 1; CHECK(JsGate(&g) == JS_G_CUTSCENE);
    g = SafeGate(); g.menu = 1; CHECK(JsGate(&g) == JS_G_MENU);
    g = SafeGate(); g.online = 1; CHECK(JsGate(&g) == JS_G_ONLINE);
    g = SafeGate(); g.online = -1; CHECK(JsGate(&g) == JS_G_ONLINE);  // unknown = fail closed
    g = SafeGate(); g.fadeAlpha = 200; CHECK(JsGate(&g) == JS_G_FADE);
    g = SafeGate(); g.fadeAlpha = -1; CHECK(JsGate(&g) == JS_G_OK);   // overlay not drawing
    for (int i = 0; i < JS_G_N; ++i) CHECK(strcmp(JsGateName(i), "?") != 0);
}

static void TestEpoch(void) {
    JsEpoch e; memset(&e, 0, sizeof e);
    uint32_t ep = JsEpochStep(&e, 1, 0, 0x4B);
    CHECK(JsEpochStep(&e, 1, 0, 0x4B) == ep);
    CHECK(JsEpochStep(&e, 1, 1, -1) == ep + 1);       // load cover rises
    CHECK(JsEpochStep(&e, 1, 1, -1) == ep + 1);       // stays up: no second bump
    CHECK(JsEpochStep(&e, 1, 0, 0x4B) == ep + 1);     // same world after the load
    CHECK(JsEpochStep(&e, 1, 0, 0x96) == ep + 2);     // world change
    CHECK(JsEpochStep(&e, 0, 0, -1) == ep + 3);       // title
    CHECK(JsEpochStep(&e, 0, 0, -1) == ep + 3);
}

static float Dist2(const float* a, const float* b) { const float dx = a[0] - b[0], dz = a[2] - b[2]; return sqrtf(dx * dx + dz * dz); }
static void TestRing(void) {
    const float c[3] = {1000.0f, 50.0f, -2000.0f};
    float p[10][3];
    for (int k = 0; k < 10; ++k) {
        JsRingPoint(c, 30.0f, 10, k, 0, 600.0f, p[k]);
        CHECK(fabsf(Dist2(p[k], c) - 600.0f) < 0.5f);
        CHECK(p[k][1] == c[1]);
    }
    for (int i = 0; i < 10; ++i) for (int j = i + 1; j < 10; ++j) CHECK(Dist2(p[i], p[j]) > 300.0f);  // 10 slots on a 6 m ring: ~3.7 m apart
    float q[3];
    JsRingPoint(c, 30.0f, 10, 0, 1, 600.0f, q); CHECK(fabsf(Dist2(q, c) - 420.0f) < 0.5f);
    JsRingPoint(c, 30.0f, 10, 0, 2, 600.0f, q); CHECK(fabsf(Dist2(q, c) - 810.0f) < 0.5f);
    JsRingPoint(c, 30.0f, 10, 0, 3, 600.0f, q); CHECK(fabsf(Dist2(q, c) - 300.0f) < 0.5f);
    // facing: the game's forward (sin yaw, cos yaw) from the boss points at the player
    for (int k = 0; k < 10; ++k) {
        const float y = JsFaceYaw(p[k], c) * 0.01745329252f;
        const float fx = sinf(y), fz = cosf(y), tx = (c[0] - p[k][0]) / 600.0f, tz = (c[2] - p[k][2]) / 600.0f;
        CHECK(fabsf(fx - tx) < 1e-3f && fabsf(fz - tz) < 1e-3f);
    }
    // Training's SpawnTick formula gives the same facing: atan2(-fx, -fz) + 180 with f = player - boss
    { const float f0 = c[0] - p[3][0], f2 = c[2] - p[3][2]; float t = atan2f(-f0, -f2) * 57.2957795f + 180.0f; float m = JsFaceYaw(p[3], c);
      float d = fmodf(t - m + 720.0f, 360.0f); CHECK(d < 0.01f || d > 359.99f); }
}

static void TestPlace(void) {
    const float c[3] = {0.0f, 100.0f, 0.0f}, cand[3] = {600.0f, 100.0f, 0.0f};
    float out[3]; JsProbe pr;
    pr.wallRay = -1; pr.groundRay = -1; pr.groundY = 0;
    CHECK(JsPlace(c, cand, &pr, out) == JS_P_NORAY && out[1] == 100.0f && out[0] == 600.0f);
    pr.wallRay = 1; pr.groundRay = 1; pr.groundY = 90;
    CHECK(JsPlace(c, cand, &pr, out) == JS_P_WALL);
    pr.wallRay = 0; pr.groundRay = 0;
    CHECK(JsPlace(c, cand, &pr, out) == JS_P_NOGROUND);
    pr.groundRay = 1; pr.groundY = 100.0f + 500.0f;
    CHECK(JsPlace(c, cand, &pr, out) == JS_P_STEP);
    pr.groundY = 100.0f - 400.0f;
    CHECK(JsPlace(c, cand, &pr, out) == JS_P_STEP);
    pr.groundY = 130.0f;
    CHECK(JsPlace(c, cand, &pr, out) == JS_P_OK && out[1] == 130.0f && out[2] == 0.0f);
}

static void TestPick(void) {
    uint32_t ex[8]; const int nex = JsParseIds("5, 0x10 |7 junk 0", ex, 8);
    CHECK(nex == 3 && ex[0] == 5 && ex[1] == 16 && ex[2] == 7);
    uint32_t roster[JS_ROSTER_MAX]; int n = 0;
    for (uint32_t i = 0; i < 40; ++i) JsRosterAdd(roster, &n, JS_ROSTER_MAX, i % 20, ex, nex);  // 0 skipped, repeats skipped, 5 16 7 excluded
    CHECK(n == 16);
    for (int i = 0; i < n; ++i) CHECK(roster[i] && roster[i] != 5 && roster[i] != 16 && roster[i] != 7);
    uint32_t rng = 99, out[JS_MAX];
    for (int round = 0; round < 200; ++round) {
        const int k = JsPick(roster, n, 10, &rng, out);
        CHECK(k == 10);
        for (int i = 0; i < k; ++i) {
            int inRoster = 0; for (int j = 0; j < n; ++j) inRoster |= roster[j] == out[i];
            CHECK(inRoster);
            for (int j = i + 1; j < k; ++j) CHECK(out[i] != out[j]);
        }
    }
    CHECK(JsPick(roster, 3, 10, &rng, out) == 3);
    CHECK(JsPick(roster, 0, 10, &rng, out) == 0);
    // every boss can come up
    int seen[64] = {0};
    for (int round = 0; round < 500; ++round) { const int k = JsPick(roster, n, 2, &rng, out); for (int i = 0; i < k; ++i) seen[out[i] % 64] = 1; }
    int all = 1; for (int i = 0; i < n; ++i) all &= seen[roster[i] % 64]; CHECK(all);
}

// ---- the wave ----
typedef struct { JsWave w; JsCfg c; JsIn in; } Sim;
static void SimInit(Sim* s, int chance) {
    JsCfgDefaults(&s->c); s->c.enabled = 1; s->c.chancePct = chance; JsCfgSanitize(&s->c);
    JsWaveInit(&s->w, 4242);
    memset(&s->in, 0, sizeof s->in); s->in.enabled = 1; s->in.gate = JS_G_OK; s->in.now = 1000;
}
static int Step(Sim* s, uint64_t dt) { s->in.now += dt; return JsWaveStep(&s->w, &s->c, &s->in); }
// run until the wave is ACTIVE (chance 100), returns 1 on success
static int ToActive(Sim* s) {
    s->in.force = 1; if (Step(s, 0) != JS_A_FORCE) return 0; s->in.force = 0;
    if (s->w.state != JS_PENDING) return 0;
    if (Step(s, 100) != JS_A_NONE) return 0;               // settle starts
    if (Step(s, (uint64_t)s->c.settleMs) != JS_A_LOAD) return 0;
    s->in.allReady = 1; s->in.anyReady = 1;
    if (Step(s, 100) != JS_A_STING) return 0;
    if (Step(s, 100) != JS_A_NONE) return 0;               // sting still running
    if (Step(s, (uint64_t)s->c.stingMs) != JS_A_SPAWN) return 0;
    s->in.allReady = s->in.anyReady = 0; s->in.tracked = 10; s->in.alive = 10;
    return s->w.state == JS_ACTIVE;
}

static void TestWave(void) {
    Sim s;
    // disabled: nothing ever happens, not even with the key
    SimInit(&s, 100); s.in.enabled = 0; s.in.force = 1;
    for (int i = 0; i < 100; ++i) CHECK(Step(&s, 60000) == JS_A_NONE);
    CHECK(s.w.state == JS_IDLE && s.w.rolls == 0);
    // rolls only while safe: a due roll waits for gameplay
    SimInit(&s, 0);
    CHECK(Step(&s, 0) == JS_A_NONE);
    const uint64_t due = s.w.nextRoll;
    CHECK(due >= s.in.now + 180000 && due <= s.in.now + 360000);
    s.in.gate = JS_G_CUTSCENE; s.in.now = due + 10;
    CHECK(Step(&s, 0) == JS_A_NONE && s.w.rolls == 0);
    s.in.gate = JS_G_OK;
    CHECK(Step(&s, 0) == JS_A_ROLL_MISS && s.w.rolls == 1 && s.w.state == JS_IDLE);
    CHECK(s.w.nextRoll >= s.in.now + 180000);
    CHECK(Step(&s, 1000) == JS_A_NONE);  // no second roll before the next interval
    // chance 100: a due roll hits
    SimInit(&s, 100); Step(&s, 0); s.in.now = s.w.nextRoll;
    CHECK(Step(&s, 0) == JS_A_ROLL_HIT && s.w.state == JS_PENDING && s.w.hits == 1);
    // pending: settle restarts after any unsafe moment
    CHECK(Step(&s, 100) == JS_A_NONE);
    s.in.gate = JS_G_MENU; CHECK(Step(&s, 2000) == JS_A_NONE);
    s.in.gate = JS_G_OK; CHECK(Step(&s, 100) == JS_A_NONE);
    CHECK(Step(&s, 2000) == JS_A_NONE);                       // 2.0 s of 3.0 s
    CHECK(Step(&s, 1000) == JS_A_LOAD && s.w.state == JS_LOADING);
    // loading holds while unsafe, the sting waits for gameplay
    s.in.allReady = 1; s.in.anyReady = 1; s.in.gate = JS_G_PAUSED;
    CHECK(Step(&s, 100) == JS_A_NONE && s.w.state == JS_LOADING);
    s.in.gate = JS_G_OK; CHECK(Step(&s, 100) == JS_A_STING);
    s.in.gate = JS_G_FADE; CHECK(Step(&s, 100) == JS_A_NONE && s.w.state == JS_LOADING);  // interrupted sting: back to loading
    s.in.gate = JS_G_OK; CHECK(Step(&s, 100) == JS_A_STING);
    CHECK(Step(&s, (uint64_t)s.c.stingMs) == JS_A_SPAWN && s.w.state == JS_ACTIVE);
    // sting off: spawn on the next step
    SimInit(&s, 100); s.c.sting = 0; s.in.force = 1; Step(&s, 0); s.in.force = 0; Step(&s, 1); Step(&s, 5000);
    s.in.allReady = s.in.anyReady = 1; CHECK(Step(&s, 10) == JS_A_STING); CHECK(Step(&s, 1) == JS_A_SPAWN);

    // ACTIVE ends: each reason
    struct { int why; } cases[] = {{JS_WHY_DEAD}, {JS_WHY_AREA}, {JS_WHY_TITLE}, {JS_WHY_LEFT}, {JS_WHY_TIMEOUT}, {JS_WHY_CLEARED}, {JS_WHY_DISABLED}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        SimInit(&s, 100);
        CHECK(ToActive(&s));
        CHECK(Step(&s, 500) == JS_A_NONE);
        switch (cases[i].why) {
        case JS_WHY_DEAD: s.in.playerDead = 1; break;
        case JS_WHY_AREA: s.in.epoch += 1; break;
        case JS_WHY_TITLE: s.in.gate = JS_G_TITLE; break;
        case JS_WHY_LEFT: s.in.farAway = 1; break;
        case JS_WHY_TIMEOUT: s.in.now += (uint64_t)s.c.despawnSec * 1000u; break;
        case JS_WHY_CLEARED: s.in.alive = 0; s.in.now += JS_CLEARED_GRACE_MS; break;
        case JS_WHY_DISABLED: s.in.enabled = 0; break;
        }
        CHECK(Step(&s, 0) == JS_A_CLEANUP && s.w.state == JS_CLEANUP && s.w.why == cases[i].why);
        CHECK(Step(&s, 100) == JS_A_NONE);  // waits for the cleanup
        s.in.cleanDone = 1;
        CHECK(Step(&s, 100) == JS_A_DONE && s.w.state == JS_IDLE);
        if (cases[i].why != JS_WHY_DISABLED) CHECK(s.w.nextRoll >= s.in.now + 180000);
    }
    // a load during the wave ends it as an area change
    SimInit(&s, 100); CHECK(ToActive(&s)); s.in.gate = JS_G_LOADING; CHECK(Step(&s, 10) == JS_A_CLEANUP && s.w.why == JS_WHY_AREA);
    // a fresh wave is not "cleared" before its actors can appear
    SimInit(&s, 100); CHECK(ToActive(&s)); s.in.alive = 0; s.in.tracked = 0;
    CHECK(Step(&s, 100) == JS_A_NONE && s.w.state == JS_ACTIVE);
    CHECK(Step(&s, JS_CLEARED_GRACE_MS) == JS_A_CLEANUP && s.w.why == JS_WHY_CLEARED);
    // nothing loads: give up; something loads: spawn what is there after the timeout
    SimInit(&s, 100); s.in.force = 1; Step(&s, 0); s.in.force = 0; Step(&s, 1); CHECK(Step(&s, 5000) == JS_A_LOAD);
    CHECK(Step(&s, (uint64_t)s.c.loadTimeoutMs) == JS_A_GIVEUP && s.w.state == JS_IDLE);
    SimInit(&s, 100); s.in.force = 1; Step(&s, 0); s.in.force = 0; Step(&s, 1); CHECK(Step(&s, 5000) == JS_A_LOAD);
    s.in.anyReady = 1; CHECK(Step(&s, 1000) == JS_A_NONE);
    CHECK(Step(&s, (uint64_t)s.c.loadTimeoutMs) == JS_A_STING);
    // title / disable before the spawn cancel the wave
    SimInit(&s, 100); s.in.force = 1; Step(&s, 0); s.in.force = 0; s.in.gate = JS_G_TITLE; CHECK(Step(&s, 1) == JS_A_ABORT && s.w.state == JS_IDLE);
    SimInit(&s, 100); s.in.force = 1; Step(&s, 0); s.in.force = 0; Step(&s, 1); Step(&s, 5000); s.in.enabled = 0;
    CHECK(Step(&s, 1) == JS_A_ABORT && s.w.state == JS_IDLE);
    // long run at the default 3 %: rolls about every 3-6 min of gameplay, a few hits
    SimInit(&s, 3);
    int hits = 0, rolls = 0;
    for (uint64_t t = 0; t < 1000ull * 3600 * 200; t += 1000) {  // 200 h of gameplay
        const int a = Step(&s, 1000);
        if (a == JS_A_ROLL_MISS || a == JS_A_ROLL_HIT) ++rolls;
        if (a == JS_A_ROLL_HIT) { ++hits; s.w.state = JS_IDLE; }  // count rolls only
    }
    CHECK(rolls > 200 * 60 / 6 - 50 && rolls < 200 * 60 / 3 + 50);
    CHECK(hits > rolls / 100 && hits < rolls / 20);
    printf("200 h at defaults: %d rolls, %d hits (%.1f per 10 h)\n", rolls, hits, hits / 20.0);
}

static void TestArenaTsv(void) {
    char a[] = "0x1CBC\t67064\t0x4B\t307259\t65092\t334650\t10200\t206713\t89.1\t336153\t10107\t206736\tarena\tR1CBC\tYamagata Masakage\r\n";
    N3ArenaTsvRow r;
    CHECK(N3ArenaTsvParse(a, &r) == 1);
    CHECK(r.mission == 0x1CBC && r.start == 67064 && r.world == 0x4B && r.chr == 307259 && r.placement == 65092);
    CHECK(fabsf(r.p[3] - 89.1f) < 1e-3f && r.b[2] == 206736.0f);
    CHECK(!strcmp(r.kind, "arena") && !strcmp(r.id, "R1CBC") && !strcmp(r.name, "Yamagata Masakage"));
    CHECK(!r.cells && !r.wcells && r.ncol == 15);
    char b[] = "0x1\t2\t0x3\t4\t5\t0\t0\t0\t0\t0\t0\t0\tsummon\tS4\tBoss 4\t11,12\t13\n";
    CHECK(N3ArenaTsvParse(b, &r) == 1 && r.chr == 4 && !strcmp(r.cells, "11,12") && !strcmp(r.wcells, "13") && !strcmp(r.kind, "summon"));
    char c[] = "# comment\tx\n"; CHECK(N3ArenaTsvParse(c, &r) == 0);
    char d[] = "\n"; CHECK(N3ArenaTsvParse(d, &r) == 0);
    char e[] = "1\t2\t3\n"; CHECK(N3ArenaTsvParse(e, &r) == 0);
}

// the shipped table gives a real roster. Optional (rule 12: the build does not read Training's files): after tools/gen_roster.py, run
// build\jumpscare_calc_test.exe ..\Nioh3Training\Nioh3Training_arenas.tsv to check the built-in roster against the table.
// The built-in roster (jumpscare_roster_gen.h) must equal the arena table's boss characters, in the same order: when the table
// changes (tools/auto_arena.py) this fails until tools/gen_roster.py is rerun. Jumpscare itself never reads the table.
static void TestShippedRoster(const char* path) {
    FILE* f = fopen(path, "r");
    CHECK(f != 0);
    if (!f) { printf("arena table %s not found (the built-in roster cannot be checked)\n", path); return; }
    char line[1024]; uint32_t roster[JS_ROSTER_MAX]; int n = 0, rows = 0;
    while (fgets(line, sizeof line, f)) { N3ArenaTsvRow r; if (!N3ArenaTsvParse(line, &r)) continue; ++rows; JsRosterAdd(roster, &n, JS_ROSTER_MAX, r.chr, 0, 0); }
    fclose(f);
    printf("shipped roster: %d boss characters from %d rows; built in: %d\n", n, rows, JS_ROSTER_BUILTIN_N);
    CHECK(rows > 100 && n >= 20);
    CHECK(n == JS_ROSTER_BUILTIN_N);
    int same = n == JS_ROSTER_BUILTIN_N;
    for (int i = 0; same && i < n; ++i) same = roster[i] == kJsRosterChr[i];
    CHECK(same);
    if (!same) printf("built-in roster differs from %s: rerun mod/jumpscare/tools/gen_roster.py\n", path);
    // ExcludeChr still works on the built-in list
    uint32_t ex[2] = {kJsRosterChr[0], kJsRosterChr[1]}, r2[JS_ROSTER_MAX]; int n2 = 0;
    for (int i = 0; i < JS_ROSTER_BUILTIN_N; ++i) JsRosterAdd(r2, &n2, JS_ROSTER_MAX, kJsRosterChr[i], ex, 2);
    CHECK(n2 == JS_ROSTER_BUILTIN_N - 2 && r2[0] == kJsRosterChr[2]);
}

// The Mods page is the only on/off switch (B11): [Mods] Jumpscare decides, absent = on (as the loader reads it), and the old
// [Jumpscare] Enabled moves onto it once, keeping what the player had.
static void TestOnOff(void) {
    CHECK(JsModsOn(-1) == 1 && JsModsOn(1) == 1 && JsModsOn(0) == 0 && JsModsOn(2) == 1);
    CHECK(JsOnOffMoveWritesOff(0, -1) == 1);  // never set = was off (the old default) -> Mods page off
    CHECK(JsOnOffMoveWritesOff(0, 0) == 1);   // explicitly off -> Mods page off
    CHECK(JsOnOffMoveWritesOff(0, 1) == 0);   // was on -> stays on
    CHECK(JsOnOffMoveWritesOff(1, -1) == 0 && JsOnOffMoveWritesOff(1, 0) == 0);  // already moved: never again (the Mods page rules)
    // the effective switch drives the wave exactly as the old key did: off cancels / removes a running wave
    JsCfg c; JsCfgDefaults(&c); c.enabled = JsModsOn(1); JsCfgSanitize(&c);
    JsWave w; JsWaveInit(&w, 1); w.state = JS_ACTIVE;
    JsIn in; memset(&in, 0, sizeof in); in.now = 1000; in.enabled = JsModsOn(0);
    CHECK(JsWaveStep(&w, &c, &in) == JS_A_CLEANUP && w.why == JS_WHY_DISABLED);
}

int main(int argc, char** argv) {
    TestCfg(); TestRoll(); TestGate(); TestEpoch(); TestRing(); TestPlace(); TestPick(); TestWave(); TestArenaTsv(); TestOnOff();
    if (argc > 1) TestShippedRoster(argv[1]); else printf("shipped roster check skipped (pass the arena table to run it)\n");
    printf("%s: %d checks, %d failed\n", g_fail ? "FAIL" : "PASS", g_n, g_fail);
    return g_fail ? 1 : 0;
}
