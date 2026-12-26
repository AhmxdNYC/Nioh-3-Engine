// trips_again_calc.h - Fight again, step by step (trips_abi.h fight_again). Pure: tests/trips_calc_test.c, tests/trips_again_test.c. The game part: trips_again.h.
//   asked -> (the load is over) -> Training's session: closed, filled up and started at once
//                               -> any other owner: told by again_take(), starts his own fight, says so with refill() / trip_began() / a scroll request
#pragma once
#include <stdint.h>
#include <string.h>
enum { TF_NONE = 0, TF_ASKED = 1, TF_START = 2, TF_RUNS = 3 };           // RUNS: the owner took it, his new fight has not begun yet
enum { TF_NOTHING = 0, TF_HOST = 1, TF_TELL = 2, TF_LATE = 3 };          // TfStep: what to do now
#define TF_LOAD_MS 60000u    // a press while loading waits this long
#define TF_TAKE_MS 10000u    // the owner has this long to take it
#define TF_RUNS_MS 600000u   // the way through the shrine is two loads
#define TF_TWICE_MS 1000u    // the same press again
typedef struct { char owner[25], why[48]; int st; uint32_t t, tDone; char last[25]; } TfAgain;
static inline int TfMine(const char* a, const char* owner) { return owner && *owner && !strncmp(a, owner, 24); }
// 1 = taken, 2 = it was coming already, 0 = no owner, or another mod's fight is starting
static inline int TfAsk(TfAgain* a, const char* owner, const char* why, uint32_t now) {
    if (!owner || !*owner) return 0;
    const int open = a->st == TF_ASKED || a->st == TF_START || (a->st == TF_RUNS && now - a->t < TF_TWICE_MS);
    if (open) return TfMine(a->owner, owner) ? 2 : 0;
    if (a->st == TF_NONE && TfMine(a->last, owner) && now - a->tDone < TF_TWICE_MS) return 2;
    memset(a->owner, 0, sizeof a->owner); strncpy(a->owner, owner, 24);
    memset(a->why, 0, sizeof a->why); strncpy(a->why, why ? why : "", sizeof a->why - 1);
    a->st = TF_ASKED; a->t = now;
    return 1;
}
static inline void TfDone(TfAgain* a, uint32_t now) { memcpy(a->last, a->owner, sizeof a->last); a->tDone = now; a->st = TF_NONE; }
static inline int TfStep(TfAgain* a, int loading, int host, uint32_t now) {  // host: the owner is the session the tool can start itself
    if (a->st == TF_ASKED) {
        if (loading) { if (now - a->t < TF_LOAD_MS) return TF_NOTHING; a->st = TF_NONE; return TF_LATE; }
        if (host) { TfDone(a, now); return TF_HOST; }
        a->st = TF_START; a->t = now;
        return TF_TELL;
    }
    if (a->st == TF_START && now - a->t >= TF_TAKE_MS) { a->st = TF_NONE; return TF_LATE; }
    if (a->st == TF_RUNS && now - a->t >= TF_RUNS_MS) a->st = TF_NONE;
    return TF_NOTHING;
}
static inline int TfTake(TfAgain* a, const char* owner, uint32_t now) {
    if (a->st != TF_START || !TfMine(a->owner, owner)) return 0;
    a->st = TF_RUNS; a->t = now;
    return 1;
}
// The owner's fight begins: 1 = it is the one that was asked for again, 0 = a new one
static inline int TfBegan(TfAgain* a, const char* owner, uint32_t now) {
    if (a->st != TF_RUNS || !TfMine(a->owner, owner)) return 0;
    TfDone(a, now);
    return 1;
}
