// Best style scores per boss (style_scores.h) and the D floor of a boss fight (style_meter.h SmKeepD), offline.
//   py -m ziglang cc -target x86_64-windows-gnu -O1 -Wall -Isrc tests/style_scores_test.c -o build/t/style_scores_test.exe
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../style_meter/style_meter.h"
#include "../../style_meter/style_result.h"
#include "../../style_meter/style_scores.h"
static int g_checks;
#define CHECK(x) do { assert(x); ++g_checks; } while (0)
static ScTable T;
static ScRec Rec(float sc, const char* ver) { ScRec r; memset(&r, 0, sizeof r); r.score = sc; r.grade = (int)sc; r.ms = 61000; r.hits = 2; snprintf(r.ver, sizeof r.ver, "%s", ver); snprintf(r.date, sizeof r.date, "2026-11-26 19:40"); return r; }

static void Keys(void) {
    char k[SC_KEY]; uint32_t a[3] = {0x2B, 0, 0x1A}, none[2] = {0, 0}, dup[3] = {7, 7, 7};
    CHECK(ScKeyOf(a, 3, k, sizeof k) && !strcmp(k, "c:1A+2B"));            // sorted, unknown ids skipped
    uint32_t b[2] = {0x1A, 0x2B}; char k2[SC_KEY]; ScKeyOf(b, 2, k2, sizeof k2); CHECK(!strcmp(k, k2));  // the hit order does not matter
    CHECK(!ScKeyOf(none, 2, k, sizeof k) && !k[0]);                        // a HUD-only boss: nothing kept
    CHECK(ScKeyOf(dup, 3, k, sizeof k) && !strcmp(k, "c:7"));              // a second form with the same id
}
static void Top3(void) {
    memset(&T, 0, sizeof T);
    ScRec r = Rec(3.5f, "1.8.48"); CHECK(ScInsert(&T, "c:1", "Demon of Pride", &r) == 1);
    r = Rec(5.0f, "1.8.48"); CHECK(ScInsert(&T, "c:1", "Demon of Pride", &r) == 1);
    r = Rec(4.0f, "1.8.47"); CHECK(ScInsert(&T, "c:1", "Demon of Pride", &r) == 2);
    r = Rec(1.0f, "1.8.48"); CHECK(ScInsert(&T, "c:1", "Demon of Pride", &r) == 0);   // 4th: not kept
    r = Rec(4.0f, "1.8.49"); CHECK(ScInsert(&T, "c:1", "Demon of Pride", &r) == 3);   // tie: older first
    CHECK(T.n == 1 && T.b[0].n == 3 && T.b[0].r[0].score == 5.0f && T.b[0].r[1].score == 4.0f && !strcmp(T.b[0].r[1].ver, "1.8.47") && !strcmp(T.b[0].r[2].ver, "1.8.49"));
    r = Rec(2.0f, "1.8.48"); CHECK(ScInsert(&T, "c:9", "anayama & Baba", &r) == 1);
    r = Rec(2.0f, "1.8.48"); CHECK(ScInsert(&T, "c:5", "Yamagata Masakage", &r) == 1);
    CHECK(T.n == 3 && !strcmp(T.b[0].key, "c:9") && !strcmp(T.b[1].key, "c:1") && !strcmp(T.b[2].key, "c:5"));  // name order, any case
}
static void Delete(void) {
    CHECK(ScDelete(&T, 1, 0) && T.b[1].n == 2 && T.b[1].r[0].score == 4.0f);  // the best one of Demon of Pride
    CHECK(!ScDelete(&T, 1, 2) && !ScDelete(&T, 7, 0));
    CHECK(ScDelete(&T, 0, -1) && T.n == 2 && !strcmp(T.b[0].key, "c:1"));     // all of a boss: it leaves the list
    CHECK(ScDelete(&T, 1, 0) && T.n == 1);                                    // its only score: the boss leaves
}
static void File(void) {
    char buf[4096]; int o = 0;
    for (int i = 0; i < T.n; ++i) for (int j = 0; j < T.b[i].n; ++j) o += ScFmtLine(buf + o, (int)sizeof buf - o, &T.b[i], &T.b[i].r[j]);
    ScTable* u = (ScTable*)calloc(1, sizeof *u);
    CHECK(!ScParseLine(u, "# comment") && !ScParseLine(u, "junk\tline") && !ScParseLine(u, "c:1\tX\t9.5\t3\t1\t0\tv\td"));  // bad score
    for (char* p = buf; *p;) { char* e = strchr(p, '\n'); *e = 0; CHECK(ScParseLine(u, p)); p = e + 1; }
    CHECK(u->n == 1 && u->b[0].n == 2 && u->b[0].r[0].score == 4.0f && u->b[0].r[0].hits == 2 && u->b[0].r[0].ms == 61000 && !strcmp(u->b[0].r[0].ver, "1.8.47")
          && !strcmp(u->b[0].r[0].date, "2026-11-26 19:40") && !strcmp(u->b[0].name, "Demon of Pride"));
    free(u);
    char nm[SC_NAME]; ScCopy(nm, SC_NAME, "a\tb\nc"); CHECK(!strcmp(nm, "a b c"));  // no tab / newline in a name
}
// human 2026-11-26: in a boss fight the meter never goes unranked: drained or hit at an empty D it stays at D (shown). Off: idle as before.
static void DFloor(void) {
    SmCfg c; SmCfgDefaults(&c); SmState s; SmReset(&s);
    CHECK(!s.active && !s.keepD);
    SmKeepD(&s, 1); CHECK(s.active && s.rank == 0 && s.pts == 0.f);              // a fight started: D, empty
    SmAdd(&s, &c, 50.f, SM_PC_HIT); s.lastScore = 0;
    for (double t = 0; t < 30000; t += 16) SmTick(&s, &c, t, 16);                // ran away for 30 s
    CHECK(s.active && s.rank == 0 && s.pts == 0.f);
    SmOnDamaged(&s, &c, 40000); CHECK(s.active && s.rank == 0);                   // hit at an empty D
    SmAdd(&s, &c, c.rankPts[0] + 10.f, SM_PC_HIT); CHECK(s.rank == 1);
    for (double t = 50000; t < 90000; t += 16) SmTick(&s, &c, t, 16);             // C drains down to D, not below
    CHECK(s.active && s.rank == 0);
    SmKeepD(&s, 0);                                                               // fight over: an empty D goes idle with the next decay
    for (double t = 90000; t < 92000; t += 16) SmTick(&s, &c, t, 16);
    CHECK(!s.active);
    // the card: time at an empty D is time at D (it always was)
    SrFight f; SrReset(&f); SmReset(&s); SrBossHit(&f, &s, 0x10); SmKeepD(&s, 1);
    for (int i = 0; i < 100; ++i) SrTick(&f, &s, &c, 10);
    CHECK(f.ms == 1000 && f.atRank[0] == 1000);
    SrBossChr(&f, 0x10, 0x2B); SrBossChr(&f, 0x10, 0x99); SrBossChr(&f, 0x20, 0x5);  // first id wins; unknown boss ignored
    const SrResult r = SrFinish(&f, &s, SR_HOLD_PCT); CHECK(r.nChr == 1 && r.chr[0] == 0x2B);
}
// human 2026-11-26 (1.8.48): rank ups cost 30 % more (SSS bar kept), A and up drain 30 % faster.
static void Tuning48(void) {
    SmCfg c; SmCfgDefaults(&c);
    static const float want[SM_RANKS] = {280.8f, 421.2f, 304.2f, 421.2f, 585.f, 819.f, 900.f};  // x1.3 over 1.8.47 (2026-11-27), x1.2 (2026-11-28), then D..S x1.5, SS and SSS x2 (2026-11-29), SS and SSS x1.5 (2026-11-30)
    for (int r = 0; r < SM_RANKS; ++r) CHECK(c.rankPts[r] == want[r]);
    CHECK(c.decayHighRank == 3 && c.decayHighPct == 182 && c.decayTopPct[0] == 200 && c.decayTopPct[1] == 200 && c.decayTopPct[2] == 200 && c.decayLowPct == 78);  // 2026-11-29: S..SSS x2
    c.decayRankPct = 0; c.decayRampPct = 0; c.decayLowPct = 100; c.decayDelayMs = 0;
    float lost[SM_RANKS];
    for (int r = 2; r < SM_RANKS; ++r) { SmState s; SmReset(&s); s.active = 1; s.rank = r; s.pts = c.rankPts[r]; s.lastScore = 0; SmTick(&s, &c, 1000, 1000); lost[r] = c.rankPts[r] - s.pts; }
    static const float k[SM_RANKS] = {0, 0, 1.f, 1.82f, 3.64f, 3.64f, 3.64f};  // 2026-11-27: B normal, A x1.82; 2026-11-29: S..SSS twice that
    for (int r = 3; r < SM_RANKS; ++r) CHECK(lost[r] > lost[2] * k[r] * 0.999f && lost[r] < lost[2] * k[r] * 1.001f);
}
// 1.8.48: the whole card is kept with the score and comes back from the file (both pages' data); a card of another size is dropped, not the score.
static void Card(void) {
    ScTable* t = (ScTable*)calloc(1, sizeof *t); ScTable* u = (ScTable*)calloc(1, sizeof *u);
    ScRec r = Rec(4.25f, "1.8.48"); r.hasCard = 1; r.card.score = 4.25f; r.card.grade = 4; r.card.n.damaged = 3; r.card.n.earned[2] = 123.5f; r.card.comboBest = 41;
    snprintf(r.card.name, sizeof r.card.name, "Demon of Pride"); r.card.pctAt[4] = 61.f;
    CHECK(ScInsert(t, "c:1", "Demon of Pride", &r) == 1);
    static char line[SC_LINE]; const int k = ScFmtLine(line, sizeof line, &t->b[0], &t->b[0].r[0]);
    CHECK(k > 2 * (int)sizeof(SrResult) && line[k - 1] == '\n');
    CHECK(ScParseLine(u, line) && u->b[0].r[0].hasCard && u->b[0].r[0].card.grade == 4 && u->b[0].r[0].card.n.earned[2] == 123.5f
          && u->b[0].r[0].card.comboBest == 41 && !strcmp(u->b[0].r[0].card.name, "Demon of Pride") && u->b[0].r[0].card.pctAt[4] == 61.f);
    CHECK(u->b[0].r[0].card.sopKind == 0);  // human 2026-12-18: a card with no Stone keeps none
    {   // human 2026-12-18: the Stone of Penance label is saved with the card (same file, same card size)
        ScTable* t2 = (ScTable*)calloc(1, sizeof *t2); ScTable* u2 = (ScTable*)calloc(1, sizeof *u2);
        ScRec r2 = r; r2.card.sopKind = 3; r2.card.sopVal = 7; CHECK(ScInsert(t2, "c:1", "Demon of Pride", &r2) == 1);
        static char l2[SC_LINE]; ScFmtLine(l2, sizeof l2, &t2->b[0], &t2->b[0].r[0]); char lb[40];
        CHECK(ScParseLine(u2, l2) && u2->b[0].r[0].hasCard && SrSopLabel(&u2->b[0].r[0].card, lb, sizeof lb) && !strcmp(lb, "Enlightened +7"));
        free(t2); free(u2);
    }
    char* bad = strstr(line, "\tR"); bad[2] = '9';  // another build's card size
    memset(u, 0, sizeof *u); CHECK(ScParseLine(u, line) && !u->b[0].r[0].hasCard && u->b[0].r[0].score == 4.25f);
    free(t); free(u);
}
// human 2026-11-26 (1.8.48): an SSS grade needs 60 % of the fight at SSS (ResultHoldPctSSS); the other grades stay at 50 %.
static void SssHold(void) {
    SmCfg c; SmCfgDefaults(&c); SmState s; SmReset(&s); SrFight f; SrReset(&f); SrBossHit(&f, &s, 0x10);
    s.active = 1; s.rank = 6; s.pts = 100.f; for (int i = 0; i < 55; ++i) SrTick(&f, &s, &c, 100);   // 55 % SSS
    s.rank = 5; for (int i = 0; i < 45; ++i) SrTick(&f, &s, &c, 100);                                 // 45 % SS
    CHECK(SR_HOLD_SSS_PCT == 50);  // 2026-11-27: default back to 50; 60 below still tests the separate SSS share
    SrResult r = SrFinishTop(&f, &s, SR_HOLD_PCT, 60, 0);
    CHECK( r.grade == 5 && r.holdTop == 60 && r.score > 5.91f && r.score < 5.93f);  // SS + 55/60 of the way to SSS
    CHECK(SrFinishEx(&f, &s, SR_HOLD_PCT, 0).grade == 6);                                              // the old 50 % rule: SSS
    s.rank = 6; for (int i = 0; i < 25; ++i) SrTick(&f, &s, &c, 100);                                 // 80 / 125 = 64 % SSS
    r = SrFinishTop(&f, &s, SR_HOLD_PCT, 60, 0); CHECK(r.grade == 6 && r.score > 6.09f && r.score < 6.11f);  // (64 - 60) / 40
}
// human 2026-11-29: the B, A, S and SS grades need only 30 % of the fight at that rank or higher (ResultHoldPctMid); C and SSS keep 50 %.
static SrResult MidFight(const double* pct, int midPct) {
    SmCfg c; SmCfgDefaults(&c); SmState s; SmReset(&s); SrFight f; SrReset(&f); SrBossHit(&f, &s, 0x10);
    for (int r = 0; r < SM_RANKS; ++r) { s.active = 1; s.rank = r; s.pts = 1.f; for (int i = 0; i < (int)pct[r]; ++i) SrTick(&f, &s, &c, 100); }
    return SrFinishMid(&f, &s, SR_HOLD_PCT, midPct, SR_HOLD_SSS_PCT, 0);
}
static void MidHold(void) {
    CHECK(SR_HOLD_MID_PCT == 30 && SrHoldNeed(1, 50, 30, 50) == 50 && SrHoldNeed(2, 50, 30, 50) == 30 && SrHoldNeed(5, 50, 30, 50) == 30 && SrHoldNeed(6, 50, 30, 60) == 60);
    CHECK(SrHoldNeed(3, 50, 0, 50) == 50);                                                    // 0 = ResultHoldPct (older saved cards)
    double p[SM_RANKS] = {0};
    p[1] = 65; p[3] = 35; SrResult r = MidFight(p, 30);                                       // 35 % A: A (was C with 50 %)
    CHECK(r.grade == 3 && r.holdMid == 30 && r.score > 2.999f && r.score < 3.001f);
    CHECK(MidFight(p, 0).grade == 1);                                                         // the old 50 % rule: C
    memset(p, 0, sizeof p); p[2] = 69; p[5] = 31; r = MidFight(p, 30); CHECK(r.grade == 5);  // 31 % SS: SS
    memset(p, 0, sizeof p); p[2] = 80; p[4] = 15; p[5] = 5; r = MidFight(p, 30);              // 20 % at S or higher: B + 20/30 toward S
    CHECK(r.grade == 2 && r.score > 2.66f && r.score < 2.67f);
    memset(p, 0, sizeof p); p[0] = 60; p[1] = 40; r = MidFight(p, 30);                        // C still needs 50 %: D + 40/50
    CHECK(r.grade == 0 && r.score > 0.79f && r.score < 0.81f);
    memset(p, 0, sizeof p); p[5] = 55; p[6] = 45; r = MidFight(p, 30); CHECK(r.grade == 5);  // SSS still needs 50 %
}
// human 2026-11-28: cards saved by older builds still load, every field in place: 1.8.48 .. 1.8.51 (488 bytes, no Block counters /
// purifies) and 1.8.52 .. 1.8.59 (496 bytes, no purifies)
static void CardOldOne(int size, int nCnt, int skipBc, int skipPur, int skipJump, int skipGap, int hasJug, int hasLs) {  // hasLs: Last-Second Dodges / Perfect Evades (1.8.82+)
    SrResult a; memset(&a, 0, sizeof a);
    a.grade = 5; a.score = 5.58f; a.ms = 62052.0; a.moves = 15; a.n.hits = 187; a.n.flux2 = 4; a.comboBest = 41; a.inputs = 659; a.apm = 252.f;
    if (!skipBc) a.n.blockCounters = 3; if (!skipPur) a.n.purifies = 2;
    for (int i = 0; i < SM_PC_N; ++i) a.n.earned[i] = 10.f + i; if (skipPur) a.n.earned[SM_PC_PURIFY] = 0.f; if (skipBc) a.n.earned[SM_PC_BLOCKCTR] = 0.f; if (skipJump) a.n.earned[SM_PC_JUMP] = 0.f; if (skipGap) a.n.earned[SM_PC_GAP] = 0.f; if (!hasJug) a.n.earned[SM_PC_JUGGLE] = 0.f; else a.n.juggles = 2; if (!hasLs) a.n.earned[SM_PC_LASTSEC] = a.n.earned[SM_PC_EVADE] = 0.f; else { a.n.lastSecDodges = 4; a.n.perfectEvades = 3; } a.n.earned[SM_PC_AP] = 0.f; a.n.lost[2] = 40.f;  /* every old card: no Arts Proficiency (2026-12-07) */  // every old card: no Juggle Combos (2026-12-04)
    snprintf(a.name, sizeof a.name, "Takeda Shingen");
    static uint8_t old[SC_CARD_V8]; const size_t on = offsetof(SrResult, n); const uint8_t* p = (const uint8_t*)&a;  // pack the old layout
    memcpy(old, p, on); memcpy(old + on, p + on, (size_t)nCnt * 4);
    int j = 0; for (int i = 0; i < SM_PC_N; ++i) if (!(skipPur && i == SM_PC_PURIFY) && !(skipBc && i == SM_PC_BLOCKCTR) && !(skipJump && i == SM_PC_JUMP) && !(skipGap && i == SM_PC_GAP) && (hasJug || i != SM_PC_JUGGLE) && (hasLs || (i != SM_PC_LASTSEC && i != SM_PC_EVADE)) && i != SM_PC_AP) { memcpy(old + on + nCnt * 4 + 4 * j, &a.n.earned[i], 4); ++j; }
    memcpy(old + on + nCnt * 4 + j * 4, a.n.lost, SM_PL_N * 4);
    const size_t head = on + nCnt * 4 + j * 4 + SM_PL_N * 4, tail = (size_t)size - head;  // the old card had no end padding
    CHECK(tail <= sizeof a - on - sizeof(SrCount) + 8 && tail + 8 >= sizeof a - on - sizeof(SrCount));  // 1.8.82 .. 1.8.87 cards end in 4 bytes of padding
    memcpy(old + head, p + on + sizeof(SrCount), tail);
    static char line[SC_LINE]; int k = snprintf(line, sizeof line, "c:A5D2\tTakeda Shingen\t5.58\t5\t62052\t0\t1.8.50\t2026-11-27 14:16\tR%d:", size);
    for (int i = 0; i < size; ++i) k += snprintf(line + k, sizeof line - k, "%02x", old[i]);
    static ScTable u; memset(&u, 0, sizeof u);
    CHECK(ScParseLine(&u, line) && u.b[0].r[0].hasCard);
    const SrResult* c = &u.b[0].r[0].card;
    CHECK(c->grade == 5 && c->score == 5.58f && c->ms == 62052.0 && c->moves == 15 && c->n.hits == 187 && c->n.flux2 == 4 && c->n.blockCounters == a.n.blockCounters && c->n.purifies == a.n.purifies && c->n.repeats == 0 && c->n.juggles == a.n.juggles && c->n.lastSecDodges == a.n.lastSecDodges && c->n.perfectEvades == a.n.perfectEvades && c->n.apLongestMs == 0 && c->n.apTotalMs == 0 && (skipGap || c->n.gapClosers == a.n.gapClosers));
    CHECK(c->comboBest == 41 && c->inputs == 659 && c->apm == 252.f && !strcmp(c->name, "Takeda Shingen") && c->n.lost[2] == 40.f);
    for (int i = 0; i < SM_PC_N; ++i) CHECK(c->n.earned[i] == a.n.earned[i]);
    { char lb[40]; CHECK(!SrSopLabel(c, lb, sizeof lb)); }  // human 2026-12-18: older cards show no Stone of Penance
}
static void CardV1(void) { CardOldOne(SC_CARD_V1, 19, 1, 1, 1, 1, 0, 0); CardOldOne(SC_CARD_V2, 20, 0, 1, 1, 1, 0, 0); CardOldOne(SC_CARD_V3, 21, 0, 0, 1, 1, 0, 0); CardOldOne(SC_CARD_V4, 22, 0, 0, 1, 1, 0, 0); CardOldOne(SC_CARD_V5, 22, 0, 0, 0, 1, 0, 0); CardOldOne(SC_CARD_V6, 23, 0, 0, 0, 0, 0, 0); CardOldOne(SC_CARD_V7, 24, 0, 0, 0, 0, 1, 0); CardOldOne(SC_CARD_V8, 26, 0, 0, 0, 0, 1, 1); CHECK(sizeof(SrResult) == SC_CARD_V8 + 8); }
int main(void) { g_sr_s_min_sec = 0;  /* human 2026-12-01 S+ time rule off: these fights are 10 s long (style_result_test covers it) */ CardV1(); SssHold(); MidHold(); Card(); Tuning48(); Keys(); Top3(); Delete(); File(); DFloor(); printf("style scores ok: %d checks\n", g_checks); return 0; }
