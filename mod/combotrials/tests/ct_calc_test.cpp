// ct_calc_test.cpp - Combo Trials without a game: presses, the recorder on a real run of moves, the trial file and everything it must refuse, the settings against
// manifest.ini and the shipped ini. Built and run by ../build.bat.
#include <windows.h>
#include <math.h>
#include <initializer_list>
#include <string>
#include "../ct_input_calc.h"
#include "../../common/tests/overlay_rows_check.h"
#include "../ct_trial_calc.h"
#include "../ct_rec_calc.h"
#include "../ct_look_calc.h"
#include "../ct_sites.h"
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
// A made-up game for the tests: which of its inputs a button makes. X also does two things that are no moves (picking up, confirming).
enum { A = 0x1000, Bb = 0x2000, X = 0x4000, Y = 0x8000, LB = 0x100, RB = 0x200, START = 0x10 };
static const struct { int id; uint16_t btn; } k_game[] = {{0, X}, {9, X}, {1, Y}, {4, A}, {0x40, RB}, {6, LB}};
static CtMap TestMap() { CtMap m = {}; for (const auto& g : k_game) for (int i = 0; i < 2; ++i) CtLearn(&m, g.id, (uint16_t)__builtin_ctz(g.btn)); return m; }
static const CtMap g_map = TestMap();
static std::string Text(const CtPress& p) {  // the buttons as the strip would show them
    std::string t; char n[24];
    if (!p.nin) return "none";
    const CtBtn b = CtShow(&g_map, &p);
    if (b.code == CT_NONE) return "?";
    for (int i = 0; i < b.n; ++i) { CtButtonName(b.held[i], n, sizeof n); t += n; t += "+"; }
    CtButtonName(b.code, n, sizeof n);
    return t + n;
}

// ---- presses
struct Hand {
    CtIn in = {}; CtAct act = {}; CtPress p = {}; uint32_t key[8] = {}; double used = -1e9;
    bool Pad(double t, uint16_t b, int lt = 0, int rt = 0) {
        uint16_t code; uint64_t held[4] = {}, none[4] = {};
        const int hand = CtInStep(&in, CtPadMask(b, lt, rt), key, t, &code);
        for (const auto& g : k_game) if (b & g.btn) held[g.id >> 6] |= 1ull << (g.id & 63);
        return CtActStep(&act, held, none, t, used, hand, &g_map, &p) != 0;
    }
};
static uint64_t g_w[4];
static uint64_t* Bits(std::initializer_list<int> v) { memset(g_w, 0, sizeof g_w); for (int i : v) g_w[i >> 6] |= 1ull << (i & 63); return g_w; }
static void Presses() {
    // the hand
    CtIn in = {}; uint32_t key[8] = {}; uint16_t c = 0;
    CHECK(CtInStep(&in, CtPadMask(X, 0, 0), key, 0, &c) == 1 && c == CTB_X && !CtInStep(&in, CtPadMask(X, 0, 0), key, 16, &c));
    CHECK(!CtInStep(&in, CtPadMask(START, 99, 0), key, 20, &c) && CtInStep(&in, CtPadMask(0, 100, 0), key, 30, &c) == 1 && c == CTB_LT);
    key[0] = 2; key[5] = 1; CHECK(CtInStep(&in, 0, key, 40, &c) == 2 && c == (CT_KEY | 0xA0));
    CHECK(!CtKeyUsed('W') && !CtKeyUsed('D') && !CtKeyUsed(0x25) && !CtKeyUsed(0x1B) && !CtKeyUsed(0x70) && !CtKeyUsed(0x10) && CtKeyUsed('Q') && CtKeyUsed('5') && CtKeyUsed(2) && CtKeyUsed(0x65));
    int n = 0;
    for (int vk = 1; vk < 256; ++vk) n += CtKeyUsed(vk);
    CHECK(n > 60 && n < 90);
    CHECK(CtCodeOk(CTB_A) && CtCodeOk(CTB_LT) && !CtCodeOk(4) && !CtCodeOk(5) && !CtCodeOk(-1) && CtCodeOk(CT_KEY | 'R') && !CtCodeOk(CT_KEY | 0x1B) && !CtCodeOk(0x300));
    // what the game got
    Hand h;
    CHECK(h.Pad(0, X) && Text(h.p) == "X" && h.p.t == 0 && h.p.nin == 1);       // the pick-up input is no move
    CHECK(!h.Pad(16, X)); CHECK(!h.Pad(32, 0));
    CHECK(h.Pad(100, LB) && Text(h.p) == "LB");
    CHECK(h.Pad(3000, LB | X) && Text(h.p) == "LB+X");                          // a shoulder button counts however long it is held
    CHECK(h.Pad(3400, LB | X | Y) && Text(h.p) == "LB+Y");                      // X is still down from the last press: not part of this one
    h = Hand(); h.Pad(0, A); CHECK(h.Pad(60, A | Y) && Text(h.p) == "A+Y" && h.p.t == 60);
    h = Hand(); h.Pad(0, A); h.used = 0; CHECK(h.Pad(60, A | Y) && Text(h.p) == "Y");  // A has made its move already
    h = Hand(); CHECK(h.Pad(0, RB) && Text(h.p) == "RB" && h.p.in[0] == 0x40);  // not on the game's list, but a button really went down
    CtAct a = {}; CtPress p; uint64_t none[4] = {};
    CHECK(!CtActStep(&a, Bits({0x40}), none, 0, -1e9, 0, &g_map, &p));          // the same without a button: not a press
    a = CtAct(); CHECK(!CtActStep(&a, Bits({0x20, 0x6A}), none, 0, -1e9, 1, &g_map, &p));  // the stick is no button
    a = CtAct(); CHECK(CtActStep(&a, none, Bits({1}), 5, -1e9, 0, nullptr, &p) && p.in[0] == 1 && !p.nheld);  // down and up between two frames
    // several inputs of one button that are not on the list: all are kept (real: RB makes 3 and 23, Left Shift only 23, and both are the Ki Pulse)
    CtPress rb, shift; a = CtAct(); CHECK(CtActStep(&a, Bits({3, 23}), none, 0, -1e9, 1, nullptr, &rb) && rb.nin == 2); a = CtAct(); CHECK(CtActStep(&a, Bits({23}), none, 0, -1e9, 1, nullptr, &shift) && CtShare(&rb, &shift));
    { CtPress w = {}; w.nin = 2; w.in[0] = 3; w.in[1] = 23; CHECK(CtPressWord(&w) == CTW_PULSE); w.in[1] = 1; CHECK(CtPressWord(&w) == CTW_HEAVY); w.word = CTW_DODGE; CHECK(CtPressWord(&w) == CTW_DODGE); w = CtPress(); CHECK(!CtPressWord(&w)); }
    // learning
    CtMap m = {}; char t[4096];
    CHECK(CtLearn(&m, 1, CTB_X) && !CtLearn(&m, 1, CTB_X) && !CtLearn(&m, 1, CTB_Y) && m.code[1] == CTB_X && CtLearn(&m, 1, CTB_Y) && m.code[1] == CTB_Y);  // changed in the game's settings: follows after two
    CtLearn(&m, 1, CTB_Y); CtLearn(&m, 200, CT_KEY | 2); CtLearn(&m, 200, CT_KEY | 2); CtLearn(&m, 7, CTB_A);
    CHECK(CtMapWrite(&m, t, sizeof t) && !strcmp(t, "1:15 200:258"));           // seen once is not sure
    CtMap r; CtMapRead(&r, t); CHECK(r.votes[1] && r.code[1] == CTB_Y && r.code[200] == (CT_KEY | 2) && !r.votes[7]);
    CtMapRead(&r, "x 5 1:: 300:12 1:4 2:-1 -3:12 9:12 1:99999999999999999999 :: 8:"); int k = 0; for (int i = 0; i < 256; ++i) k += r.votes[i] != 0;
    CHECK(k == 1 && r.code[9] == CTB_A);
    for (int i = 0; i < 256; ++i) { m.code[i] = CT_KEY | 0xDE; m.votes[i] = 5; } CHECK(CtMapWrite(&m, t, sizeof t) > 1900 && CtMapWrite(&m, t, 40) < 40);
    // the stick, seen from the character
    const double q = CT_PI / 2;
    CHECK(CtDirOf(0, 0, 0) == CT_DIR_FWD && CtDirOf(3, 0, 0) == CT_DIR_BACK && CtDirOf(-3, 0, 0) == CT_DIR_BACK && CtDirOf(q, 0, 0) == CT_DIR_NONE && CtDirOf(q, 0, 1) == CT_DIR_RIGHT && CtDirOf(q, 0, -1) == CT_DIR_LEFT && CtDirOf(-q, 0, 1) == CT_DIR_LEFT);
    CHECK(CtDirOf(-3, 3, 0) == CT_DIR_FWD && CtDirOf(6.2831853, 0, 1) == CT_DIR_NONE && CtDirOf(NAN, 0, 1) == CT_DIR_NONE && CtDirOf(0, NAN, 1) == CT_DIR_NONE);
    for (int sign : {1, -1}) { CtTurn u = {}; int w = 0; for (int i = 0; i < 40; ++i) w = CtTurnStep(&u, 1, CtWrap(i * .3), CtWrap(sign * i * .3 + 1)); CHECK(w == sign); }
    { CtTurn u = {}; int w = 0; for (int i = 0; i < 40; ++i) w = CtTurnStep(&u, 1, CtWrap(i * .3), CtWrap(i * i * 1.7)); CHECK(!w); }
}

// ---- the recorder on moves as a real fight logged them (sword; ids, starts and lengths are real, the exact press times are not in that log and made up)
struct Real { double t; uint32_t act, word; };
struct Play {
    int cmd = -1;  // the input the game says it took
    CtRec r; AoCtx c; Hand h; int weapon = 1;
    Play() { CtRecStart(&r, 0); AoCtxReset(&c); }
    void Pad(double t, uint16_t b, int lt = 0, int rt = 0) { h.used = r.lastPress; const bool d = h.Pad(t, b, lt, rt); CtRecHeld(&r, &h.act, t); if (d) CtRecPress(&r, &h.p); }
    int Move(double t, uint32_t act, uint32_t word = 0xFFFFFFFFu, int stance = CT_ST_NONE) {
        char n[AO_NAME];
        AoRunNote(&c, act, t, act, weapon, 1, 0);
        CtMove m = {};
        m.kind = AoNameMoveCtx(&c, act, word, act, weapon, 1, t, n, sizeof n);
        m.act = act; m.skill = AoSkill(word) ? word & 0xFFFF : 0; m.row = AoIdOf(act, act); m.weapon = weapon; m.stance = stance; m.name = n; m.t0 = t;
        if (cmd >= 0) { m.cmd[0] = (uint8_t)cmd; m.ncmd = 1; }
        if (CtRank(&m) >= CT_RANK_BASIC) AoNoteListed(&c, m.kind, act, act, weapon, t, n);
        return CtRecMove(&r, &m);
    }
    const CtStep& S(int i) { return r.t.s[i]; }
    bool Is(int i, const char* press, const char* name) {
        if (i < r.t.n && Text(S(i).press) == press && !strcmp(S(i).name, name)) return true;
        printf("  step %d of %d: %s '%s'\n", i + 1, r.t.n, i < r.t.n ? Text(S(i).press).c_str() : "", i < r.t.n ? S(i).name : "");
        return false;
    }
};
static void Fight(Play& p) {
    CHECK(p.Move(900, 0x6224) == CTR_IGNORED);                 // standing: tells the weapon, is no step
    p.Pad(970, X); CHECK(p.Move(1000, 0x61CC, ~0u, CT_ST_MID) == CTR_STEP);
    p.Pad(1050, 0);
    p.Pad(1300, X); p.Pad(1360, 0); CHECK(p.Move(1381, 0x630E, 0x0EC1) == CTR_STEP);  // pressed early, the game keeps it until the slash is over
    p.Pad(2175, RB); CHECK(p.Move(2184, 0x61A9) == CTR_IGNORED);
    p.Pad(2190, A | RB); CHECK(p.Move(2194, 0x63C6) == CTR_IGNORED); CHECK(p.Move(2211, 0x63C8) == CTR_IGNORED);  // running
    p.Pad(2380, 0);
    p.Pad(2390, Y); CHECK(p.Move(2399, 0x624D) == CTR_STEP);
    CHECK(p.Move(2597, 0x629D, 0xF647) == CTR_MORE); CHECK(p.Move(2606, 0x6310, 0xF647) == CTR_MORE);  // Y held: a strong attack that turns into a skill
    p.Pad(2900, 0);
    CHECK(p.Move(4303, 0x63C6) == CTR_IGNORED);
    p.Pad(4390, Y); CHECK(p.Move(4403, 0x61D0) == CTR_STEP);
    p.Pad(4480, 0); p.Pad(4560, Y); CHECK(p.Move(4593, 0x62BE, 0x60C7) == CTR_STEP);
    p.Pad(4700, 0); p.Pad(5100, X); CHECK(p.Move(5160, 0x632C, 0x454C) == CTR_STEP);
    p.Pad(5300, 0); p.Pad(6570, RB); p.Pad(6575, A | RB); CHECK(p.Move(6580, 0x61B0) == CTR_STEP);
    CHECK(p.Move(6601, 0x62D2, 0xCEC4) == CTR_MORE); CHECK(p.Move(6775, 0x63AC, 0x4A8E) == CTR_MORE);
    p.Pad(6900, 0);
    CHECK(p.Move(7398, 0x63C8) == CTR_IGNORED);
}
static void Recorder() {
    Play p;
    Fight(p);
    CHECK(p.r.t.weapon == 1 && p.r.t.n == 7);
    CHECK(p.Is(0, "X", "Mid Quick 1") && p.S(0).act == 0x61CC && p.S(0).delay == 30 && p.S(0).wait == 0 && p.S(0).hold == 80 && p.S(0).stance == CT_ST_MID && !p.S(0).skill);
    CHECK(p.Is(1, "X", AoSkill(0x0EC1)->name) && p.S(1).wait == 330 && p.S(1).delay == 81 && p.S(1).skill == 0x0EC1);
    CHECK(p.Is(2, "Y", AoSkill(0xF647)->name) && p.S(2).act == 0x629D && p.S(2).nalso == 2 && p.S(2).also[0] == 0x624D && p.S(2).also[1] == 0x6310 && p.S(2).hold == 510);
    CHECK(p.Is(3, "Y", "Mid Strong 1") && p.Is(4, "Y", AoSkill(0x60C7)->name) && p.Is(5, "X", AoSkill(0x454C)->name));
    CHECK(p.Is(6, "RB+A", AoSkill(0x4A8E)->name));
    CHECK(p.r.unused == 1);                                    // the RB + A that only started running
    CHECK(CtRecOver(&p.r, 7000) == CTE_NO && CtRecOver(&p.r, 6775 + 4001) == CTE_DONE);
    { Play q; CHECK(CtRecOver(&q.r, 29000) == CTE_NO && CtRecOver(&q.r, 31000) == CTE_EMPTY); }
    // hammering the button while one skill goes on is one step; doing it again later is two
    { Play q; q.Pad(0, Y); q.Move(10, 0x629D, 0xF647); q.Pad(60, 0); q.Pad(90, Y); CHECK(q.Move(100, 0x6310, 0xF647) == CTR_MORE && q.r.t.n == 1 && !q.r.hasP);
      q.Pad(900, 0); q.Pad(1000, Y); CHECK(q.Move(1010, 0x629D, 0xF647) == CTR_STEP && q.r.t.n == 2); }
    // Shift + K ends it, and Shift is the Ki Pulse on the keyboard (real): that is no step
    { Play q; q.Pad(0, X); q.Move(10, 0x61CC); q.Pad(100, 0); q.Pad(1400, RB); q.Move(1400, 0x61B0); CHECK(q.r.t.n == 2 && !CtRecDropKey(&q.r, 0) && CtRecDropKey(&q.r, 1400) && q.r.t.n == 1 && !CtRecDropKey(&q.r, 1400)); }
    // the same attack twice: two steps
    { Play q; q.Pad(0, X); q.Move(10, 0x61CC); q.Pad(100, 0); q.Pad(200, X); CHECK(q.Move(210, 0x61CC) == CTR_STEP && q.r.t.n == 2 && q.S(1).wait == 200); }
    // a press that is too old is not the button of a later move
    { Play q; q.Pad(0, RB); q.Pad(20, 0); CHECK(q.Move(1500, 0x61CC) == CTR_MISSED && !q.r.t.n && q.r.unused == 1); }
    { Play q; q.Pad(0, X); q.Move(10, 0x61CC); q.Pad(50, 0); q.Move(600, 0x6224); CHECK(q.Move(1500, 0x61CC) == CTR_STEP && q.Is(1, "none", "Mid Quick 1")); }
    // the first button has made its move already: the second one is a press of its own
    { Play q; q.Pad(0, X); q.Move(10, 0x61CC); q.Pad(80, X | RB); CHECK(q.Move(300, 0x61B0) == CTR_STEP && q.Is(1, "RB", "Ki Pulse (Mid)") && q.S(1).wait == 80); }
    // guarding and being hit are no steps, a deflect out of the guard is
    { Play q; q.Pad(0, LB); CHECK(q.Move(5, 0x639E) == CTR_IGNORED && q.Move(90, 0x63A0, 0x67D2) == CTR_STEP && q.Is(0, "LB", AoSkill(0x67D2)->name)); CHECK(q.Move(300, 0x2721) == CTR_IGNORED && q.r.t.n == 1); }
    // another weapon in the middle
    { Play q; q.Pad(0, X); q.Move(10, 0x61CC); q.weapon = 5; q.Pad(500, 0); q.Pad(600, X); q.Move(610, 0x61CC); CHECK(q.r.t.weapon == 1 && q.S(1).weapon == 5); }
    // no room
    { Play q; for (int i = 0; i < CT_STEPS; ++i) { q.Pad(i * 300, X); q.Pad(i * 300 + 50, 0); CHECK(q.Move(i * 300 + 60, 0x61CC) == CTR_STEP); }
      q.Pad(90000, X); CHECK(q.Move(90010, 0x61CC) == CTR_FULL && q.r.t.n == CT_STEPS);
      CtRecEnd(&q.r, "Full"); static char b[CT_FILE_MAX]; static CtTrial t; CtErr e;
      for (CtStep& s : q.r.t.s) { s.nalso = CT_ALSO; for (int i = 0; i < CT_ALSO; ++i) s.also[i] = (uint16_t)(0x7000 + i); s.skill = 1; s.hold = CT_MS_MAX; s.stance = 0; s.weapon = 15; s.press.nin = s.press.nheld = CT_IDS; for (int i = 0; i < CT_IDS; ++i) s.press.in[i] = s.press.held[i] = (uint8_t)(240 + i); s.press.dir = CT_DIR_FWD; s.press.word = CTW_PULSE; memset(s.name, 'W', AO_NAME - 1); }
      const int n = CtWrite(&q.r.t, b, sizeof b); CHECK(n > 0 && CtParse(b, (size_t)n, &t, &e) && t.n == CT_STEPS); }  // the largest trial fits its own limit
    // labels
    auto rank = [](const char* name) { CtMove m = {}; m.kind = AO_L_BASIC; m.row = 0x6300; m.name = name; return CtRank(&m); };
    for (const char* s : {"Running", "Running (Mid)", "Idle (Low)", "Walking (High)", "Guard held (Mid)", "Recovery to idle (Mid)", "Move start (Mid)", "Run stop", "Turn", "Jump landing", "Turn toward move direction (Low)", "180 turn while running (Mid)"}) CHECK(rank(s) == CT_RANK_NONE);
    for (const char* s : {"Dodge", "Ki Pulse (Mid)", "Stance change Mid -> High", "Style shift", "Deflect", "Jump, takeoff 1", "Parry", "Flux Low -> Mid"}) CHECK(rank(s) == CT_RANK_COMMON);
    for (const char* s : {"Mid Quick 1", "Running water left", "Morning Moon", "Dash Strong (Mid)", "Heron Kick"}) CHECK(rank(s) == CT_RANK_BASIC);
}
static CtTrial g_t; static CtErr g_e;
static bool Kept(CtRec* r) { static char b[CT_FILE_MAX]; CtRecEnd(r, "x"); const int n = CtWrite(&r->t, b, sizeof b); return n && CtParse(b, (size_t)n, &g_t, &g_e); }
static void Causes() {  // which press made the move
    // seen in the game: light, light, and heavy pressed before the second light one has begun
    { Play q; q.Pad(0, X); q.Move(17, 0x61CC); q.Pad(80, 0); q.Pad(330, X); q.Pad(390, 0); q.Pad(520, Y); CHECK(q.Move(600, 0x61CD) == CTR_STEP);
      CHECK(q.Is(1, "X", "Mid Quick 2") && q.S(1).wait == 330 && q.S(1).delay == 270 && q.r.hasP && !q.r.unused);
      CHECK(q.Move(650, 0x61CD) == CTR_MORE);                                          // it goes on: heavy waits
      CHECK(q.Move(900, 0x61D0) == CTR_STEP && q.Is(2, "Y", "Mid Strong 1") && q.S(2).wait == 190 && q.S(2).delay == 380 && !q.r.hasP && q.r.t.n == 3 && Kept(&q.r) && !g_t.s[1].press.in[0] && g_t.s[2].press.in[0] == 1); }
    // heavy first, then light; and so close together that light counts as held with heavy
    { Play q; q.Pad(0, Y); q.Pad(40, 0); q.Pad(200, X); CHECK(q.Move(210, 0x61D0) == CTR_STEP && q.Is(0, "Y", "Mid Strong 1")); q.Pad(250, 0); CHECK(q.Move(500, 0x61CC) == CTR_STEP && q.Is(1, "X", "Mid Quick 1") && q.S(1).wait == 200 && Kept(&q.r)); }
    { Play q; q.Pad(0, X); q.Pad(60, X | Y); CHECK(q.Move(70, 0x61CC) == CTR_STEP && q.Is(0, "X", "Mid Quick 1")); q.Pad(120, 0); CHECK(q.Move(500, 0x61D0) == CTR_STEP && q.Is(1, "Y", "Mid Strong 1") && Kept(&q.r)); }
    // a skill's name says nothing about its button: the game does
    { Play q; q.Pad(0, X); q.Pad(60, 0); q.Pad(200, Y); q.cmd = 0; CHECK(q.Move(210, 0x630E, 0x0EC1) == CTR_STEP && q.Is(0, "X", AoSkill(0x0EC1)->name) && q.r.hasP);
      q.cmd = -1; CHECK(q.Move(300, 0x632C, 0x0EC1) == CTR_MORE && q.r.hasP); q.cmd = 1; CHECK(q.Move(600, 0x62BE, 0x60C7) == CTR_STEP && q.Is(1, "Y", AoSkill(0x60C7)->name)); }
    { Play q; q.Pad(0, X); q.Pad(60, 0); q.Pad(200, Y); CHECK(q.Move(210, 0x62BE, 0x60C7) == CTR_STEP && q.Is(0, "Y", AoSkill(0x60C7)->name) && q.r.unused == 1 && !q.r.hasP); }  // not known: the newest, as before
    { Play q; q.Pad(0, Y); q.cmd = 0; CHECK(q.Move(10, 0x62BE, 0x60C7) == CTR_STEP && q.Is(0, "Y", AoSkill(0x60C7)->name)); }    // what the game says fits no press: the press counts
    // what waited too long is no button of a later move
    { Play q; q.Pad(0, X); q.Pad(60, X | Y); q.Move(70, 0x61CC); q.Pad(120, 0); q.Move(600, 0x6224); q.Pad(1400, X); CHECK(q.Move(1410, 0x61CC) == CTR_STEP && q.r.t.n == 2 && q.r.unused == 1 && !q.r.hasP); }
    // many presses, one move
    { Play q; for (int i = 0; i < 9; ++i) { q.Pad(i * 130, i & 1 ? Y : X); q.Pad(i * 130 + 60, 0); } CHECK(q.r.nq == CT_WAITING && q.Move(1100, 0x61CC) == CTR_STEP && !q.r.hasP && q.S(0).delay == 60 && q.r.unused == 8); }
    // a light attack, and only heavy was seen: such a step is not kept
    { Play q; q.Pad(0, Y); q.Move(10, 0x61CC); CHECK(q.r.t.n == 1 && !Kept(&q.r) && !strcmp(g_e.why, "step 1 has the wrong button. Record it again")); }
    // the first press was not seen: nothing counts until he stands again
    { Play q; CHECK(q.Move(10, 0x61CC) == CTR_MISSED && q.r.missed == 1); q.Pad(300, X); q.Pad(350, 0); CHECK(q.Move(400, 0x61CD) == CTR_IGNORED && !q.r.t.n); q.Move(900, 0x6224); q.Pad(2000, X); CHECK(q.Move(2010, 0x61CC) == CTR_STEP && q.Is(0, "X", "Mid Quick 1") && q.r.missed == 1 && Kept(&q.r)); }
}
static void Stances() {
    CtVotes v = {}; int m[3];
    CHECK(CtLabelStance("High Quick 1") == CT_ST_HIGH && CtLabelStance("Idle (Low)") == CT_ST_LOW && CtLabelStance("Stance change Mid -> High") == CT_ST_NONE && CtLabelStance("Dodge") == CT_ST_NONE && CtLabelStance(0) == CT_ST_NONE);
    CHECK(!CtVoted(&v, m));
    for (int i = 0; i < 20; ++i) { CtVote(&v, 0, CT_ST_HIGH); CtVote(&v, 1, CT_ST_MID); CtVote(&v, 2, CT_ST_LOW); CtVote(&v, 3, CT_ST_LOW); CtVote(&v, 1, CT_ST_NONE); }
    CtVote(&v, 1, CT_ST_LOW);
    CHECK(CtVoted(&v, m) && m[0] == CT_ST_HIGH && m[1] == CT_ST_MID && m[2] == CT_ST_LOW);
    for (int i = 0; i < 20; ++i) CtVote(&v, 1, CT_ST_HIGH);
    CHECK(!CtVoted(&v, m));
}

// ---- the file
static bool Reads(const std::string& s) { return CtParse(s.data(), s.size(), &g_t, &g_e) != 0; }
static bool Refused(const std::string& s, int line, const char* why) {
    if (!Reads(s) && g_e.line == line && strstr(g_e.why, why)) return true;
    printf("  line %d: %s\n", g_e.line, g_e.why);
    return false;
}
static std::string Swap(std::string s, const char* a, const std::string& b) { const size_t i = s.find(a); CHECK(i != s.npos); return i == s.npos ? s : s.replace(i, strlen(a), b); }
static const char kGood[] = "format = 1\ntitle = My trial\nweapon = Sword\n\n[step]\nbutton = light\ninput = 0 9\nname = Mid Quick 1\nwait = 0\ndelay = 30\nmove = 0x61CC\n";
static void File() {
    Play p; Fight(p); CtRecEnd(&p.r, "Sword trial 1");
    static char b[CT_FILE_MAX + 1];
    const int n = CtWrite(&p.r.t, b, sizeof b);
    CHECK(n > 0 && n < 2000);
    CHECK(Reads(std::string(b, (size_t)n)));
    CHECK(g_t.n == p.r.t.n && g_t.weapon == 1 && !strcmp(g_t.title, "Sword trial 1"));
    for (int i = 0; i < g_t.n; ++i) {
        const CtStep &x = g_t.s[i], &y = p.r.t.s[i];
        CHECK(Text(x.press) == Text(y.press) && x.press.nin == y.press.nin && x.press.nheld == y.press.nheld && x.press.dir == y.press.dir && x.press.word == y.press.word && x.wait == y.wait && x.delay == y.delay && x.hold == y.hold && x.act == y.act && x.skill == y.skill && x.nalso == y.nalso && !memcmp(x.also, y.also, sizeof x.also) && x.stance == y.stance && x.weapon == y.weapon && !strcmp(x.name, y.name));
    }
    CHECK(!CtWrite(&p.r.t, b, 300));                           // does not fit: said, not cut
    if (getenv("CT_SHOW")) printf("%s\n", std::string(b, 900).c_str());

    const std::string g = kGood;
    CHECK(Reads(g) && g_t.n == 1 && g_t.s[0].weapon == 1 && g_t.s[0].stance == CT_ST_NONE);
    std::string crlf; for (char c : g) { if (c == '\n') crlf += '\r'; crlf += c; }
    CHECK(Reads(crlf) && Reads("\xEF\xBB\xBF" + g) && Reads("; a note\n# too\n\n" + g) && Reads(g.substr(0, g.size() - 1)));
    CHECK(Reads(Swap(g, "format = 1", "format=1")) && Reads(Swap(g, "wait = 0", "\twait\t=\t0  ")));
    CHECK(Refused("", 0, "at the top") && Refused("format = 1\ntitle = a\nweapon = Sword\n", 0, "no step") && Refused(Swap(g, "format = 1\n", ""), 0, "at the top"));
    CHECK(Refused(Swap(g, "format = 1", "format = 2"), 1, "another version") && Refused(Swap(g, "Sword", "Gun"), 3, "no such weapon") && Refused(Swap(g, "light", "punch"), 6, "no such button"));
    CHECK(Refused(Swap(g, "wait = 0", "wait = -1"), 9, "wait") && Refused(Swap(g, "wait = 0", "wait = 60001"), 9, "wait") && Refused(Swap(g, "wait = 0", "wait = 1e3"), 9, "wait") && Refused(Swap(g, "wait = 0", "wait = 99999999999999999999"), 9, "wait"));
    CHECK(Refused(Swap(g, "0x61CC", "25036"), 11, "move") && Refused(Swap(g, "0x61CC", "0xFFFF"), 11, "move") && Refused(Swap(g, "0x61CC", "0x0"), 11, "move") && Refused(Swap(g, "0x61CC", "0x12345"), 11, "move") && Refused(Swap(g, "0x61CC", "0x61CC 1"), 11, "move"));
    CHECK(Refused(Swap(g, "delay = 30\n", ""), 10, "a step needs") && Refused(g + "wait = 5\n", 12, "twice") && Refused(g + "path = C:\\x\n", 12, "not a setting") && Refused(g + "title = x\n", 12, "not a setting") && Refused("button = X\n" + g, 1, "not a setting"));
    CHECK(Refused(g + "hello\n", 12, "not a line") && Refused(g + "[mod]\n", 12, "not a line") && Refused(g + "skill =\n", 12, "nothing after") && Refused(g + "stance = top\n", 12, "stance"));
    CHECK(Reads(g + "also = 0x61CD 0x61CE\n") && g_t.s[0].nalso == 2 && Refused(g + "also = 0x61CD,0x61CE\n", 12, "also") && Refused(g + "also = 0x1 0x2 0x3 0x4 0x5 0x6 0x7 0x8 0x9\n", 12, "too many"));
    CHECK(Refused(Swap(g, "My trial", std::string(48, 'a')), 2, "too long") && Reads(Swap(g, "My trial", std::string(47, 'a'))) && Refused(Swap(g, "Mid Quick 1", std::string(AO_NAME, 'a')), 8, "too long") && Refused(Swap(g, "My trial", std::string(200, 'a')), 2, "line is too long"));
    for (const char* bad : {"256", "1,9", "1 1", "-1", "1 2 3 4 5 6 7 8 9", "x", "1  9", "0001"}) CHECK(Refused(Swap(g, "input = 0 9", std::string("input = ") + bad), 7, "input is no list") && Refused(g + "with = " + bad + "\n", 12, "with is no list"));
    CHECK(Refused(Swap(g, "input = 0 9", "input = none"), 0, "step 1 has no button. Record it again") && Reads(g + Swap(g.substr(g.find("[step]")), "input = 0 9", "input = none")) && g_t.n == 2 && !g_t.s[1].press.nin && Refused(Swap(g, "input = 0 9\n", ""), 10, "a step needs") && Refused(g + "stick = up\n", 12, "stick is") && Reads(g + "stick = back\nwith = 6\n") && g_t.s[0].press.dir == CT_DIR_BACK && g_t.s[0].press.held[0] == 6);
    // recorded by an older version, impossible to pass: said, not played
    { const std::string two = g + Swap(g.substr(g.find("[step]")), "input = 0 9", "input = 1"); CHECK(Refused(two, 0, "step 2 has the wrong button. Record it again")); CHECK(Reads(Swap(two, "input = 1\n", "input = 0 1\n"))); CHECK(Refused(Swap(two, "input = 1\n", "input = 3 23\n"), 0, "step 2 has the wrong button")); }
    CHECK(Refused(Swap(g, "button = light", "button = heavy"), 0, "step 1 has the wrong button") && Reads(Swap(g, "button = light\n", "")) && Reads(Swap(g, "button = light", "button = dodge")) && Reads(Swap(g, "input = 0 9", "input = 250")));
    CHECK(Refused(Swap(g, "My trial", "caf\xC3\xA9"), 2, "plain letters") && Refused(Swap(g, "My trial", std::string("a\0b", 3)), 2, "not a text") && Refused(Swap(g, "My trial", "a\x1B[2J"), 2, "plain letters"));
    CHECK(Refused(std::string(CT_FILE_MAX + 1, '\n'), 0, "too big") && Refused(std::string("MZ\x90\0\3", 5), 1, "not a text"));
    std::string many = g.substr(0, g.find("[step]"));
    for (int i = 0; i <= CT_STEPS; ++i) many += g.substr(g.find("[step]"));
    CHECK(Refused(many, 5 + 7 * CT_STEPS, "too many steps"));
    // damaged files: never a crash, never a value out of range
    unsigned r = 12345; int good = 0;
    std::string full(b, 0); { char* w = b; const int k = CtWrite(&p.r.t, w, sizeof b); full.assign(b, (size_t)k); }
    for (int i = 0; i < 60000; ++i) {
        std::string s = full;
        const int hits = 1 + (int)((r = r * 1103515245u + 12345u) >> 16) % 4;
        for (int k = 0; k < hits; ++k) {
            r = r * 1103515245u + 12345u; const size_t at = (r >> 8) % s.size();
            r = r * 1103515245u + 12345u;
            if (r >> 30 == 0) s.erase(at, (r >> 16) % 40); else if (r >> 30 == 1) s.insert(at, s.substr((r >> 10) % s.size(), 30)); else s[at] = (char)(r >> 16);
            if (s.empty()) s = "x";
        }
        if (!Reads(s)) { CHECK(g_e.why[0]); continue; }
        ++good;
        bool in = g_t.n >= 1 && g_t.n <= CT_STEPS && g_t.weapon >= 0 && g_t.weapon < AO_WEAPONS_N && strlen(g_t.title) < CT_TITLE;
        for (int k = 0; k < g_t.n; ++k) {
            const CtStep& c = g_t.s[k];
            in &= c.wait >= 0 && c.wait <= CT_MS_MAX && c.delay >= 0 && c.delay <= CT_MS_MAX && c.hold >= 0 && c.hold <= CT_MS_MAX && c.act && c.act < 0xFFFF && c.nalso >= 0 && c.nalso <= CT_ALSO && c.press.nin >= 0 && c.press.nin <= CT_IDS && c.press.nheld >= 0 && c.press.nheld <= CT_IDS && c.press.dir >= 0 && c.press.dir < CT_DIR_N && c.press.word >= 0 && c.press.word < CTW_N && c.weapon >= 0 && c.weapon < AO_WEAPONS_N && c.stance >= -1 && c.stance < CT_ST_N && strlen(c.name) < AO_NAME;
        }
        CHECK(in);
    }
    CHECK(good > 0);
}

// ---- settings and layout
static void Settings(const char* dir) {
    char man[MAX_PATH], ini[MAX_PATH], v[32];
    GetFullPathNameA((std::string(dir) + "\\manifest.ini").c_str(), sizeof man, man, nullptr);
    GetFullPathNameA((std::string(dir) + "\\Nioh3ComboTrials.ini").c_str(), sizeof ini, ini, nullptr);
    for (const CtSpec& s : k_ct_spec) CHECK(GetPrivateProfileIntA("ComboTrials", s.key, -99, ini) == (UINT)s.def);
    GetPrivateProfileStringA("ComboTrials", "HotKey", "", v, sizeof v, ini); CHECK(!strcmp(v, "K"));
    FILE* f = fopen(man, "rb"); CHECK(f); if (!f) return;
    static char t[20000]; t[fread(t, 1, sizeof t - 1, f)] = 0; fclose(f);
    std::string m; for (const char* c = t; *c; ++c) if (*c != '\r') m += *c;
    CHECK(!N3OvpRowsIn(&k_ct_place, man, 0));
    for (const N3OvpVal& s : k_ct_place.v) CHECK(GetPrivateProfileIntA("ComboTrials", s.key, -99, ini) == (UINT)s.def);
    int rows = 0;
    for (size_t at = 0; (at = m.find("[Row]\n", at)) != m.npos; ++at) {
        const std::string row = m.substr(at, m.find("\n\n", at) - at) + "\n";
        auto get = [&](const char* k) { const size_t i = row.find(std::string("\n") + k + "="); return i == row.npos ? std::string() : row.substr(i + strlen(k) + 2, row.find('\n', i + 1) - i - strlen(k) - 2); };
        if (get("Type") == "page") continue;  // how its page is called: no setting
        ++rows;
        bool found = false;
        for (const CtSpec& s : k_ct_spec) if (get("Key") == s.key) { found = true; CHECK(atoi(get("Default").c_str()) == s.def); if (get("Type") == "slider") CHECK(atoi(get("Min").c_str()) == s.lo && atoi(get("Max").c_str()) == s.hi); }
        for (const N3OvpVal& s : k_ct_place.v) found |= get("Key") == s.key;
        if (get("Key") == "Author") found = get("Type") == "text" && get("Default").empty();
        CHECK(found && get("Section") == "ComboTrials");
    }
    CHECK(rows == CTS_N - 2 + N3OVP_N + 1 && m.find("Key=Record\n") == m.npos);  // all but HotKeyShift, which belongs to the key, and Record: one row for it, on the page
    CHECK(m.find("Key=Freeze\nDefault=1\nWhen=ComboTrials.Mode\n") != m.npos);
    CHECK(m.find("Key=HotKey\nDefault=K\nShift=ComboTrials.HotKeyShift\n") != m.npos);
    CHECK(N3OvpTake(&k_ct_place.v[N3OVP_SIZE], 99) == 22 && N3OvpTake(&k_ct_place.v[N3OVP_X], 950) == 950 && N3OvpTake(&k_ct_place.v[N3OVP_X], -1) == 20);
    for (int W : {800, 1280, 1920, 2560, 3440, 3840}) for (int size : {16, 22, 36}) for (int at : {0, 500, 950}) {
        const int H = W == 3440 ? 1440 : W * 9 / 16; int x, y;
        const CtLook k = CtLookFor(BnGeom(W, H, 0, 0).fontPx, size, CT_ROWS);
        CtPlace(W, H, at, at, &k, &x, &y);
        CHECK(x >= 0 && y >= 0 && (x + k.w <= W || !x) && (y + k.h <= H || !y) && k.w <= 4096 && k.h <= 4096);
    }
    CtTrial q = {}; q.n = 13; for (int i = 0; i < 13; ++i) snprintf(q.s[i].name, AO_NAME, "%d", i);
    static CtView w; CtViewFrom(&w, &q, &g_map, 13); CHECK(w.n == CT_ROWS && w.first == 5 && !strcmp(w.r[0].name, "5") && !strcmp(w.r[CT_ROWS - 1].name, "12"));
    // where the strip is until the player moves it: left of the middle, clear of the item slots, the stance display and the boss' life bar at the bottom
    for (int W : {1280, 1920, 2560, 3840}) {
        const int H = W * 9 / 16; int x, y;
        const CtLook k = CtLookFor(BnGeom(W, H, 0, 0).fontPx, k_ct_place.v[N3OVP_SIZE].def, CT_ROWS);
        CtPlace(W, H, k_ct_place.v[N3OVP_X].def, k_ct_place.v[N3OVP_Y].def, &k, &x, &y);
        if (W == 1920) printf("the strip at 1080p: %d,%d to %d,%d\n", x, y, x + k.w, y + k.h);
        CHECK(x + k.w < W * 40 / 100 && y > H * 30 / 100 && y + k.h < H * 80 / 100);
    }
}
// ---- a free place for the list beside what is on the picture already
static void Free() {
    const CtRect in = {0, 230, 306, 325}, pad = {0, 20, 240, 200}, name = {900, 700, 300, 40}, s = {38, 356, 660, 340};
    const CtRect r[3] = {in, pad, name};
    CHECK(CtFreeX(s, r, 0, 1920, 22) == 38 && CtFreeX(s, r + 1, 2, 1920, 22) == 38);   // nothing in the way: as usual
    CHECK(CtFreeX(s, r, 3, 1920, 22) == 328);                                            // beside the Input Display
    const CtRect two[2] = {{310, 300, 150, 200}, in}; CHECK(CtFreeX(s, two, 2, 1920, 22) == 482);
    const CtRect all = {0, 0, 1900, 1080}; CHECK(CtFreeX(s, &all, 1, 1920, 22) == 38);   // no room: as usual
    const CtRect low = {0, 696, 300, 100}; CHECK(CtFreeX(s, &low, 1, 1920, 22) == 38);   // it only touches
}
// The menu's help box has room for five lines of about 46 letters, one of them is its own.
static void HelpFits(const char* dir) {
    char p[300], l[2000]; snprintf(p, sizeof p, "%s\\manifest.ini", dir);
    FILE* f = fopen(p, "rb"); CHECK(f != nullptr); if (!f) return;
    while (fgets(l, sizeof l, f)) if (!strncmp(l, "Help=", 5)) CHECK(strcspn(l + 5, "\r\n") <= 190);
    fclose(f);
}
int main(int argc, char** argv) {
    Presses(); Recorder(); Causes(); Stances(); File(); Settings(argc > 1 ? argv[1] : "."); Free(); HelpFits(argc > 1 ? argv[1] : ".");
    uint8_t m[42] = {}; *(uint32_t*)(m + 6) = 0x86C; *(uint32_t*)(m + 38) = 0x85C; CHECK(CtStanceOff(m) == 0x85C); *(uint32_t*)(m + 38) = 0x86C; CHECK(!CtStanceOff(m));
    printf("ct_calc_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
