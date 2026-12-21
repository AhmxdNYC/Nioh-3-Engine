// human 2026-12-15: Beyond Infinity timing trainer (fists martial art, skill word 0xC1A3). Pure logic, no game reads; the game glue and the
// panel are in beyond_inf_game.h, the offline test in tests/beyond_inf_test.c.
// From the user's log (2026-12-15): the move starts with act 25411 and each of 4 timed presses moves it to the next section:
//   25411 -> 25419 -> 25420 -> 25421 -> 25422 (perfect finisher). A badly timed press goes to a bad section instead (25413 after press 1,
//   25415 after press 3, 25416 = the bad finisher after press 4; 25412..25418 are taken as the bad range) and the chain is no longer perfect.
//   On perfect chains the sections last 1417 / 1017 / 917 / 1000 ms; a late 4th press made 25421 last 1117 ms and gave 25416.
// Fed once per probe tick with the game clock (ms), the player's action id, its run key (a new run of the same id is a new section) and the
// number of new button / key presses this tick (any button: no layout assumed; -1 = input not readable). Read only: nothing is sent to
// the game. The first press of a section (not the tick the section started on: that is the press that got you here) is the timed one.
// Learned per press: the range of press times that gave a good section (lo..hi) and the nearest bad ones outside it, so the panel can draw
// the window the player has found so far.
#ifndef BEYOND_INF_H
#define BEYOND_INF_H
#include <stdint.h>
#include <stdio.h>
#define BIF_PRESSES 4
#define BIF_START_ID 25411u
#define BIF_BAD_LO 25412u
#define BIF_BAD_HI 25418u
#define BIF_HIST 5
enum { BIF_R_NONE = 0, BIF_R_GOOD, BIF_R_BAD, BIF_R_DROP };                                  // per press result
enum { BIF_EV_NONE = 0, BIF_EV_START, BIF_EV_GOOD, BIF_EV_BAD, BIF_EV_PERFECT, BIF_EV_DROP };  // BifStep return
// One layout per weapon (user 2026-12-15: Talon has the same move and the same timing, ids 126 lower): start S, bad parts S+1..S+7,
// good parts after press 1..4 = S+8..S+11 (S+11 = the perfect finisher). Fists 25411 (log 12:49), Talon 25285 (log 19:34, perfect
// 25285 -> 25293 -> 25294 -> 25295 -> 25296, sections 1417 / 1018 / 917 / 1001 ms; that one is "Beyond Infinity fire", skill 0x8BE).
// Talon regular Beyond Infinity (log 19:36, skill 0xC1A3 like fists): 25247 -> 25255 -> 25256 -> 25257 -> 25258, 1417 / 1017 / 917 / 1001.
#define BIF_MAX_STARTS 8
#define BIF_TALON_FIRE_START 25285u
#define BIF_TALON_START 25247u
typedef struct { uint32_t start[BIF_MAX_STARTS]; int nStart; } BifCfg;
static inline void BifCfgDefaults(BifCfg* c) { c->start[0] = BIF_START_ID; c->start[1] = BIF_TALON_START; c->start[2] = BIF_TALON_FIRE_START; c->nStart = 3; }
static inline int BifIsStart(const BifCfg* c, uint32_t act) { for (int i = 0; i < c->nStart; ++i) if (act == c->start[i]) return 1; return 0; }
typedef struct {
    double press[BIF_PRESSES], dur[BIF_PRESSES];  // ms from the section start to its first press (-1 none) / section length (-1 still running)
    double lastPress[BIF_PRESSES];                // its latest press (the one the game took on a good result; user 2026-12-15 19:58)
    int res[BIF_PRESSES], extra[BIF_PRESSES];     // BIF_R_* / presses after the first one in that section
    int reached;                                // sections entered (1..4), 5 = finisher
    int perfect, done;                          // the chain ended (perfect / bad / dropped)
} BifChain;
typedef struct {
    int sec;              // -1 idle, 0..3 = in the section timed by press sec+1, 4 = in the finisher
    double t0;            // game ms the current section started
    uint64_t run;         // its run key
    uint32_t base;        // the start id of the running chain (which weapon)
    BifChain cur, last;    // the chain on screen (cur while running, last after it ended) - the panel shows cur if cur.reached
    int tries, perfects, streak, bestStreak;
    double goodLo[BIF_PRESSES], goodHi[BIF_PRESSES]; int goodN[BIF_PRESSES];  // learned good press times (ms from the section start)
    double badEarly[BIF_PRESSES], badLate[BIF_PRESSES]; int badN[BIF_PRESSES]; // latest bad press below lo / earliest above hi (-1 none)
    double goodDur[BIF_PRESSES];  // section length on the last good transition (where the next section starts when the press is good)
    int learnedVer;       // bumps when the learned window changes (the glue saves it)
    char hist[BIF_HIST];   // last results, newest first: 'P' perfect, 'B' bad, 'D' dropped
} BifTrain;
static inline void BifChainReset(BifChain* c) {
    for (int i = 0; i < BIF_PRESSES; ++i) { c->press[i] = c->dur[i] = c->lastPress[i] = -1.0; c->res[i] = BIF_R_NONE; c->extra[i] = 0; }
    c->reached = 0; c->perfect = c->done = 0;
}
static inline void BifReset(BifTrain* b) {
    b->sec = -1; b->t0 = 0; b->run = 0; b->base = 0; BifChainReset(&b->cur); BifChainReset(&b->last);
    b->tries = b->perfects = b->streak = b->bestStreak = 0; b->learnedVer = 0;
    for (int i = 0; i < BIF_PRESSES; ++i) { b->goodLo[i] = b->goodHi[i] = b->badEarly[i] = b->badLate[i] = b->goodDur[i] = -1.0; b->goodN[i] = b->badN[i] = 0; }
    for (int i = 0; i < BIF_HIST; ++i) b->hist[i] = 0;
}
static inline int BifIsBad(uint32_t s, uint32_t act) { return s && act >= s + 1 && act <= s + 7; }
// which good section an id is: 0 = the start, 1..3 = after press 1..3, 4 = the perfect finisher; -1 none
static inline int BifGoodIdx(const BifCfg* c, uint32_t s, uint32_t act) {
    if (BifIsStart(c, act)) return 0;
    if (s && act >= s + 8 && act <= s + 8 + BIF_PRESSES - 1) return (int)(act - s - 8) + 1;
    return -1;
}
// Counts only (the windows are fixed: kBifWinLo / kBifWinHi). learnedVer is kept so old callers still see a change.
static inline void BifLearn(BifTrain* b, int k, double p, int good) {
    if (p < 0 || k < 0 || k >= BIF_PRESSES) return;
    if (good) b->goodN[k]++; else b->badN[k]++;
    b->learnedVer++;
}
static inline void BifHist(BifTrain* b, char r) { for (int i = BIF_HIST - 1; i > 0; --i) b->hist[i] = b->hist[i - 1]; b->hist[0] = r; }
static inline int BifEnd(BifTrain* b, int perfect, char r) {
    b->cur.done = 1; b->cur.perfect = perfect; b->last = b->cur; BifChainReset(&b->cur); b->sec = -1;
    if (perfect) { b->perfects++; b->streak++; if (b->streak > b->bestStreak) b->bestStreak = b->streak; } else b->streak = 0;
    BifHist(b, r);
    return perfect ? BIF_EV_PERFECT : r == 'B' ? BIF_EV_BAD : BIF_EV_DROP;
}
// One tick. Returns BIF_EV_*; *k = the press it is about (0-based) for GOOD / BAD / DROP.
static inline int BifStep(BifTrain* b, const BifCfg* c, double t, uint32_t act, uint64_t run, int presses, int* k) {
    *k = -1;
    const int newRun = run != b->run;
    b->run = run;
    if (b->sec >= 0 && b->sec < BIF_PRESSES && !newRun && presses > 0) {  // a press inside a timed section
        BifChain* ch = &b->cur; const int s = b->sec;
        if (t > b->t0) { if (ch->press[s] < 0) { ch->press[s] = t - b->t0; presses--; } ch->extra[s] += presses; ch->lastPress[s] = t - b->t0; }
    }
    if (!newRun) return BIF_EV_NONE;
    const int gi = BifGoodIdx(c, b->base, act);
    if (gi == 0) {  // a (new) start: an unfinished chain before it was dropped
        int ev = BIF_EV_START;
        if (b->sec >= 0 && b->sec < BIF_PRESSES) { *k = b->sec; b->cur.res[b->sec] = BIF_R_DROP; b->cur.dur[b->sec] = t - b->t0; BifEnd(b, 0, 'D'); }
        else if (b->sec == BIF_PRESSES) { b->sec = -1; }
        BifChainReset(&b->cur); b->cur.reached = 1; b->sec = 0; b->t0 = t; b->tries++; b->base = act;
        return ev;
    }
    if (b->sec < 0) return BIF_EV_NONE;
    if (b->sec == BIF_PRESSES) { b->sec = -1; return BIF_EV_NONE; }  // the finisher ended
    const int s = b->sec; BifChain* ch = &b->cur;
    ch->dur[s] = t - b->t0; *k = s;
    if (gi == s + 1) {  // the next good section
        // a good result: the press that counted is the latest one (19:58: "press 1 at 217 ms (+2 more) -> good" stretched the window to
        // 217..1418 because the first, ignored press was taken). Shown and learned from the latest press.
        if (ch->lastPress[s] >= 0) ch->press[s] = ch->lastPress[s];
        ch->res[s] = BIF_R_GOOD; BifLearn(b, s, ch->press[s], 1); b->goodDur[s] = ch->dur[s];
        if (gi == BIF_PRESSES) { ch->reached = BIF_PRESSES + 1; BifEnd(b, 1, 'P'); b->sec = BIF_PRESSES; b->t0 = t; return BIF_EV_PERFECT; }
        ch->reached = gi + 1; b->sec = gi; b->t0 = t;
        return BIF_EV_GOOD;
    }
    if (BifIsBad(b->base, act)) { ch->res[s] = BIF_R_BAD; BifLearn(b, s, ch->press[s], 0); BifEnd(b, 0, 'B'); return BIF_EV_BAD; }
    ch->res[s] = BIF_R_DROP; BifEnd(b, 0, 'D');
    return BIF_EV_DROP;
}
// the chain to show: the running one, else the last finished one
static inline const BifChain* BifShown(const BifTrain* b) { return b->cur.reached ? &b->cur : &b->last; }
// The perfect windows, hard-coded (user 2026-12-15: "why learn it when we know it"). From the user's own log 18:33-19:58, presses
// read from the game's input object: 57-90 good presses per part, every good press inside these, the nearest bad ones just outside:
//   part 1 1284..1418 ms (bad early 1267, late 1434), part 2 878..1009 (865 / 1025), part 3 786..906 (776 / 938),
//   part 4 871..983 (862 / 1004). The same in fists, Talon and Talon fire (identical section lengths). Each window ends where the next
// part starts. ms from the start of the part (its first tick).
static const double kBifWinLo[BIF_PRESSES] = {1284.0, 878.0, 786.0, 871.0};
static const double kBifWinHi[BIF_PRESSES] = {1418.0, 1009.0, 906.0, 983.0};
static inline int BifTarget(const BifTrain* b, int k, double win, double* lo, double* hi) {
    (void)b; (void)win; *lo = kBifWinLo[k]; *hi = kBifWinHi[k]; return 1;
}
// "early" / "late" against the fixed window, "" when inside or unknown
static inline const char* BifSide(const BifTrain* b, int k, double p) {
    (void)b; if (p < 0 || k < 0 || k >= BIF_PRESSES) return "";
    return p < kBifWinLo[k] ? "early" : p > kBifWinHi[k] ? "late" : "";
}
// New presses in the game's own frames-held counters (the player's input object +0xA4, one dword per button id 0..0x3F: see
// beyond_inf_game.h). A press starts the count from 0, or restarts it below its last value (on key-up the count freezes, so a new
// press shows as a drop). Returns the number of buttons pressed since the last call; *firstId = the lowest such id (-1 none).
#define BIF_GAME_BTNS 0x40
static inline int BifGamePresses(const uint32_t* c, uint32_t* last, int* firstId) {
    int n = 0; *firstId = -1;
    for (int b = 0; b < BIF_GAME_BTNS; ++b) {
        if (c[b] && (!last[b] || c[b] < last[b])) { if (*firstId < 0) *firstId = b; ++n; }
        last[b] = c[b];
    }
    return n;
}
#define BIF_LINES 7
// Text lines of the panel (the bars are drawn by the glue next to lines 1..4).
static inline void BifLines(const BifTrain* b, int input, char l[BIF_LINES][64]) {
    const BifChain* ch = BifShown(b);
    snprintf(l[0], 64, "Beyond Infinity   perfect %d/%d   streak %d (best %d)", b->perfects, b->tries, b->streak, b->bestStreak);
    for (int k = 0; k < BIF_PRESSES; ++k) {
        const int r = ch->res[k]; const double p = ch->press[k];
        char ps[24]; if (p >= 0) snprintf(ps, sizeof ps, "%4.0f ms", p); else snprintf(ps, sizeof ps, input ? "no press" : "  --");
        const char* side = r == BIF_R_BAD || r == BIF_R_DROP ? BifSide(b, k, p) : "";
        if (r == BIF_R_BAD && !side[0] && p < 0) side = "early";  // press time unknown: the game's bad branch is usually early
        // user 2026-12-15 19:48: a press far too early (300-600 ms into part 1) ENDS the move (act 3), it is not late: the side comes
        // from the press time, "missed" only when there was no press
        char ex[16]; if (ch->extra[k] > 0) snprintf(ex, sizeof ex, " +%d", ch->extra[k]); else ex[0] = 0;
        snprintf(l[1 + k], 64, "%d %s %s%s%s", k + 1, ps,
                 r == BIF_R_GOOD ? "GOOD" : r == BIF_R_BAD ? "BAD" : r == BIF_R_DROP ? (p >= 0 ? "ENDED" : "missed") : ch->reached > k && !ch->done ? "..." : "",
                 side[0] ? (side[0] == 'e' ? " (early)" : " (late)") : "", ex);
    }
    if (!ch->reached) snprintf(l[5], 64, "Press as the line hits the green");
    else if (!ch->done) snprintf(l[5], 64, "press %d ...", ch->reached);
    else if (ch->perfect) snprintf(l[5], 64, "PERFECT!");
    else { int k = 0; while (k < BIF_PRESSES - 1 && ch->res[k] == BIF_R_GOOD) ++k; const char* sd = BifSide(b, k, ch->press[k]);
           if (ch->res[k] == BIF_R_BAD) snprintf(l[5], 64, "press %d was %s", k + 1, sd[0] ? sd : ch->press[k] < 0 ? "early" : "off");
           else if (ch->press[k] < 0) snprintf(l[5], 64, "press %d missed", k + 1);
           else snprintf(l[5], 64, sd[0] == 'e' ? "press %d far too early: the move ended" : sd[0] == 'l' ? "press %d too late: the move ended" : "press %d: the move ended", k + 1); }
    { int n = 0; n += snprintf(l[6] + n, 64 - n, "last:"); for (int i = 0; i < BIF_HIST && b->hist[i]; ++i) n += snprintf(l[6] + n, 64 - n, " %c", b->hist[i]);
      if (!input) snprintf(l[6] + n, 64 - n, "   (no button presses read yet)"); }
}
#endif
