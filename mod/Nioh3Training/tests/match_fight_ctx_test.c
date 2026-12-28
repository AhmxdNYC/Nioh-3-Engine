// match_fight_ctx_test.c - offline: Training's fight recorder takes Boss Rematch's ctx fight events (training/match_fight_ctx_game.h,
// G-br d98feb37f, audit #12). Builds the REAL MfApply / MfCtxTick and the REAL common/fightlog.h; the Nioh3Training_FightMark* /
// _FightToken / _FightConfirmWin stand-ins below follow training_session.h's export bodies (start -> FlStart + FlIdentify, end phase 4 ->
// loss when the player is dead, else quit; confirm -> FlConfirmWin), without the native-phase / roster branches.
// Covers what Boss Rematch's test_fight_result / test_roster_ownership checked before the move: a loss stays a loss (a late clear never
// turns it into a win), a stale token (a newer row) is never changed, and a row Training already owns (Practice / Training Boss Match)
// is neither duplicated nor ended by the events. Also: a late clear after a quit, an unrelated mission, the ctx ring catch-up.
//   py -m ziglang cc -target x86_64-windows-gnu -O0 -UNDEBUG tests/match_fight_ctx_test.c -o build/match_fight_ctx_test.exe
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../../common/fightlog.h"
#include "../../shared/abi/bosses_abi.h"

// ---- fake Bosses v8 fight-event ring (matches tools/bosses/bosses.c) ----
static N3BossFightEv g_ring[N3_BOSSES_FIGHT_RING];
static int64_t g_seq;
static int64_t FakePush(const N3BossFightEv* ev) {
    ++g_seq;
    g_ring[g_seq % N3_BOSSES_FIGHT_RING] = *ev;
    return g_seq;
}
static int32_t FakeRead(int64_t* seen_seq, N3BossFightEv* out, int32_t max) {
    int32_t n = 0;
    if (*seen_seq < 0) { *seen_seq = g_seq; return 0; }
    if (g_seq <= *seen_seq || !out || max <= 0) return 0;
    int64_t q = g_seq - *seen_seq > N3_BOSSES_FIGHT_RING ? g_seq - N3_BOSSES_FIGHT_RING + 1 : *seen_seq + 1;
    for (; q <= g_seq && n < max; ++q, ++n) out[n] = g_ring[q % N3_BOSSES_FIGHT_RING];
    *seen_seq = q - 1;
    return n;
}
static N3BossesApi g_bossesApi = {.hdr = {sizeof(N3BossesApi), N3_BOSSES_VERSION}, .fight_ev_push = FakePush, .fight_ev_read = FakeRead};
#define MF_BOSSES_GET() (&g_bossesApi)

// ---- the catalogue rows MfName reads ----
typedef struct { char id[8]; char name[48]; uint32_t placement, mission; } Row;
static Row g_rows[] = {{"R1CBC", "Yoritomo", 0x111, 77}, {"R0034", "Twin Bosses", 0x222, 88}};
static int g_nrows = 2;

// ---- the recorder exports (training_session.h bodies, minus the native-phase / roster branches) ----
static FlLog g_fl;
static int g_session, g_dead;
static uint32_t g_now = 1000;
static int Nioh3Training_SessionActive(void) { return g_session; }
static void Nioh3Training_FightMark(int mode, int phase, const char* name) {
    if (phase == 1) { FlStart(&g_fl, mode, name && name[0] ? name : "boss", g_now, 0); return; }
    if (phase == 4 && g_dead) phase = 3;
    if (phase == 2) FlEnd(&g_fl, FL_WIN, g_now, 0);
    else if (phase == 3) FlEnd(&g_fl, FL_LOSS, g_now, 0);
    else if (phase == 4) FlEnd(&g_fl, FL_QUIT, g_now, 0);
}
static void Nioh3Training_FightMarkEx(int mode, int phase, const char* name, const char* id) {
    if (phase == 1) { FlStart(&g_fl, mode, name && name[0] ? name : "boss", g_now, 0); FlIdentify(&g_fl, id, 0); }
    else Nioh3Training_FightMark(mode, phase, name);
}
static uint64_t Nioh3Training_FightToken(void) { return g_fl.open >= 0 ? g_fl.rec[g_fl.open].token : 0; }
static void Nioh3Training_FightConfirmWin(uint64_t token) { FlConfirmWin(&g_fl, token, g_now, 0); }

#include "../../training/match_fight_ctx_game.h"

// ---- helpers ----
static const FlRec* Last(void) { return &g_fl.rec[(g_fl.next + FL_CAP - 1) % FL_CAP]; }
static void Reset(void) { FlInit(&g_fl); memset(&g_mf, 0, sizeof g_mf); g_mf.seen = -1; g_session = g_dead = 0; g_now = 1000; g_seq = 0; }
static void Ev(int phase, int mode, uint32_t row, uint32_t mission) {  // apply one event directly (MfApply)
    N3MfEvent e; memset(&e, 0, sizeof e);
    e.phase = phase; e.mode = mode; e.row = row; e.mission = mission;
    MfApply(&e);
}
static void Publish(int phase, int mode, uint32_t row, uint32_t mission, uint32_t placement) {  // the writer's side (Boss Rematch)
    N3BossFightEv e; memset(&e, 0, sizeof e);
    e.phase = phase; e.mode = mode; e.row = row; e.mission = mission; e.placement = placement;
    g_bossesApi.fight_ev_push(&e);
}

static int checks;
#define CHECK(c) do { ++checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(void) {
    // 1. normal: start opens a Boss Match row with the catalogue name / id; the confirmed clear makes it a win; the end event after it changes nothing
    Reset();
    Ev(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77);
    CHECK(g_fl.count == 1 && g_fl.open >= 0 && !strcmp(Last()->name, "Yoritomo") && !strcmp(Last()->boss_id, "R1CBC") && g_mf.own && g_mf.tok);
    g_now = 5000; Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_WIN && Last()->t1 == 5000 && !g_mf.tok);
    Ev(N3MF_WIN, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_WIN && g_fl.count == 1 && !g_mf.own);

    // 2. LOSS: the fight ends with the player dead -> loss; a late confirmed clear never turns a loss into a win
    Reset();
    Ev(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77);
    g_dead = 1; g_now = 3000; Ev(N3MF_QUIT, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_LOSS && Last()->t1 == 3000);
    g_now = 9000; Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_LOSS && Last()->t1 == 3000);

    // 3. late clear after a quit (player alive): the quit is corrected to a win and keeps its end time
    Reset();
    Ev(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77);
    g_now = 3000; Ev(N3MF_QUIT, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_QUIT);
    g_now = 9000; Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_WIN && Last()->t1 == 3000);

    // 4. STALE TOKEN: a newer row (Training starts a Practice round) after the match's start; the match's late clear never changes it
    Reset();
    Ev(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77);
    const uint64_t matchTok = g_mf.tok;
    FlStart(&g_fl, FL_PRACTICE, "new round", 2000, 0);  // Training's own row (closes the match row as quit)
    CHECK(g_fl.count == 2 && Last()->result == FL_OPEN && Last()->token != matchTok);
    Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_OPEN && g_fl.rec[0].result == FL_QUIT && !g_mf.tok);  // newest row untouched, the old one not rewritten
    // the same with no newer row but the token already spent: a second confirm is a no-op
    Reset();
    Ev(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77);
    Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 77); Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_WIN && g_fl.count == 1);

    // 5. a confirm for another mission is ignored (the token stays for the right one)
    Reset();
    Ev(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77);
    Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 88);
    CHECK(Last()->result == FL_OPEN && g_mf.tok);

    // 6. TRAINING OWNS THE ROW: a Practice / Training Boss Match session already opened its row -> the events neither add a row nor end it
    Reset();
    FlStart(&g_fl, FL_PRACTICE, "Practice row", 1000, 0);
    g_session = 1;
    Ev(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77);
    CHECK(g_fl.count == 1 && !g_mf.own && !strcmp(Last()->name, "Practice row"));
    Ev(N3MF_WIN, FL_BOSSMATCH, 0, 77); Ev(N3MF_QUIT, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_OPEN);  // Training's own row is ended by Training, never by the events
    Ev(N3MF_CONFIRM, FL_BOSSMATCH, 0, 77);
    CHECK(Last()->result == FL_OPEN);  // no token was taken for a row this source did not open
    // bit 2 only (a spawned boss alive, no session): the event source opens its own row
    Reset(); g_session = 2;
    Ev(N3MF_START, FL_NORMAL, 0, 0);
    CHECK(g_fl.count == 1 && g_mf.own && !strcmp(Last()->name, "boss"));

    // 7. names: no row id -> the placement's row, then the mission's row, else "boss"
    Reset();
    { N3MfEvent e; memset(&e, 0, sizeof e); e.phase = N3MF_START; e.mode = FL_NORMAL; e.placement = 0x222; MfApply(&e); }
    CHECK(!strcmp(Last()->name, "Twin Bosses"));
    Reset(); Ev(N3MF_START, FL_NORMAL, 0, 88);
    CHECK(!strcmp(Last()->name, "Twin Bosses"));

    // 8. the ctx ring through MfCtxTick: the first look replays nothing; newer events are applied in order; a lap starts at the oldest kept
    Reset(); g_seq = 0;
    Publish(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77, 0x111);
    MfCtxTick();
    CHECK(g_fl.count == 0 && g_mf.seen == 1);  // from before Training looked: not replayed
    Publish(N3MF_START, FL_BOSSMATCH, 0x1CBC, 77, 0x111);
    g_dead = 1; Publish(N3MF_QUIT, FL_BOSSMATCH, 0, 77, 0);
    MfCtxTick();
    CHECK(g_fl.count == 1 && Last()->result == FL_LOSS && g_mf.seen == 3);
    MfCtxTick();
    CHECK(g_fl.count == 1);  // nothing new
    g_dead = 0;
    for (int i = 0; i < N3MF_RING + 3; ++i) Publish(i % 2 ? N3MF_QUIT : N3MF_START, FL_BOSSMATCH, 0x1CBC, 77, 0);
    MfCtxTick();
    CHECK(g_mf.seen == g_seq && g_fl.count >= 1 + N3MF_RING / 2);

    printf("match_fight_ctx_test: %d checks, 0 failed (loss, stale token, Training owns the row, late clear, mission, ring)\n", checks);
    return 0;
}
