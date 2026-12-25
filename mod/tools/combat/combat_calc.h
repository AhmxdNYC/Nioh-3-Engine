// combat_calc.h - the Combat tool's pure rules (no game access; tests/combat_calc_test.c). Game glue: combat.c and its headers.
//   - the user table: callbacks per hook and stage, run in order (lower first; ties: the order they were added), a gate per user;
//   - the hit scale (moved from practice/practice_stats.h PstScaleDmg / PstSpeedScale, unchanged);
//   - the Boss Rush rules on a hit and on a speed (no stacking with the users' %: a rush hit / a rush boss takes the rush % alone);
//   - the Boss Rush lease and owner.
#ifndef N3_COMBAT_CALC_H
#define N3_COMBAT_CALC_H
#include <stdint.h>
#include <string.h>
#include "../../shared/abi/combat_abi.h"
#include "rush_speed.h"  // N3RushHitPct (the no-stacking rule), the event timer

// ---- user table ----
#define N3CB_KIND_HP 1
#define N3CB_KIND_KI 2
#define N3CB_KIND_SPEED 3
#define N3CB_KIND_TARGETS 4
#define N3CB_KIND_KIBAR 5
#define N3CB_MAX 48
typedef struct N3CbUser {
    int kind, stage, order, seq, handle;  // handle 0 = free slot
    void* fn;                             // the callback (its type follows kind)
    void* fn2;                            // KIBAR: the quad painter (fn = want)
    void* ctx;
    volatile long* gate;
    char owner[24];
} N3CbUser;
typedef struct N3CbTable {
    N3CbUser u[N3CB_MAX];
    int seq, nextHandle;
} N3CbTable;
// stage limits per kind (HP and Ki: N3CB_PRE .. N3CB_OBSERVE, HP also N3CB_JUDGE; the others have one stage, 0)
static inline int N3CbStageOk(int kind, int stage) {
    if (kind == N3CB_KIND_HP && stage == N3CB_JUDGE) return 1;
    if (kind == N3CB_KIND_HP || kind == N3CB_KIND_KI) return stage >= N3CB_PRE && stage <= N3CB_OBSERVE;
    return kind >= N3CB_KIND_SPEED && kind <= N3CB_KIND_KIBAR && stage == 0;
}
// handle > 0, 0 = refused (bad kind / stage, no callback, table full). KIBAR: the callback is the painter (fn2); its want (fn) may be 0 = every walk.
static inline int N3CbAdd(N3CbTable* t, int kind, int stage, int order, void* fn, void* fn2, void* ctx, volatile long* gate, const char* owner) {
    if (!t || !(kind == N3CB_KIND_KIBAR ? fn2 : fn) || !N3CbStageOk(kind, stage)) return 0;
    for (int i = 0; i < N3CB_MAX; ++i) {
        N3CbUser* u = &t->u[i];
        if (u->handle) continue;
        memset(u, 0, sizeof *u);
        u->kind = kind; u->stage = stage; u->order = order; u->seq = ++t->seq; u->fn = fn; u->fn2 = fn2; u->ctx = ctx; u->gate = gate;
        if (owner) { size_t n = strlen(owner); if (n >= sizeof u->owner) n = sizeof u->owner - 1; memcpy(u->owner, owner, n); u->owner[n] = 0; }
        u->handle = ++t->nextHandle;  // last: a reader on another thread sees a whole entry or none
        return u->handle;
    }
    return 0;
}
static inline int N3CbRemove(N3CbTable* t, int handle) {
    if (!t || handle <= 0) return 0;
    for (int i = 0; i < N3CB_MAX; ++i) if (t->u[i].handle == handle) { t->u[i].handle = 0; return 1; }
    return 0;
}
static inline int N3CbLive(const N3CbUser* u) { return u->handle && (!u->gate || *u->gate); }
// the run order of (kind, stage): indexes into t->u, lower order first, ties by add order; gated-off users left out. Returns the count.
static inline int N3CbOrder(const N3CbTable* t, int kind, int stage, int* out, int max) {
    int n = 0;
    for (int i = 0; i < N3CB_MAX && n < max; ++i) {
        const N3CbUser* u = &t->u[i];
        if (u->kind != kind || u->stage != stage || !N3CbLive(u)) continue;
        int k = n++;
        while (k > 0) {
            const N3CbUser* p = &t->u[out[k - 1]];
            if (p->order < u->order || (p->order == u->order && p->seq < u->seq)) break;
            out[k] = out[k - 1]; --k;
        }
        out[k] = i;
    }
    return n;
}
static inline int N3CbCount(const N3CbTable* t, int kind) {
    int n = 0;
    for (int i = 0; i < N3CB_MAX; ++i) if (t->u[i].kind == kind && t->u[i].handle) ++n;
    return n;
}

// ---- scale (moved from practice/practice_stats.h) ----
// Scaled HP damage of one hit. Only positive damage is scaled (0 / negative = heal or no-op, untouched); 100 % = unchanged; rounds to nearest;
// a positive hit at a non-zero % never rounds down to 0; never overflows int.
static inline int N3CbScaleDmg(int dmg, int pct) {
    if (dmg <= 0 || pct == 100) return dmg;
    if (pct <= 0) return 0;
    const int64_t r = ((int64_t)dmg * pct + 50) / 100;
    return r < 1 ? 1 : r > 0x7FFFFFFF ? 0x7FFFFFFF : (int)r;
}
// Motion play rate x pct / 100 (pct 100 = unchanged; the users clamp their own %). Garbage native rates (NaN / negative / huge) pass
// through untouched, and a hit-stop 0 stays 0.
static inline float N3CbSpeedScale(int pct, float native) {
    if (pct == 100 || pct <= 0 || !(native > 0.0f) || native > 100.0f) return native;
    return native * (float)pct / 100.0f;
}

// ---- Boss Rush on a hit (2.0.16-test8 no stacking: the rush's % alone on the hits it covers; soul-core hits untouched) ----
// Returns the hit's %; *flag = N3CB_HIT_RUSH_TO_BOSS / _BY_BOSS when the rush took it, else 0.
static inline int N3CbRushHit(int live, int pct, uint32_t flags, int vicIsRushBoss, int atkIsRushBoss, int toBoss, int byBoss, uint32_t* flag) {
    *flag = 0;
    if (!live || (flags & (N3CB_HIT_SOUL_SUMMON | N3CB_HIT_SOUL_FORM))) return pct;
    const int atkP = (flags & N3CB_HIT_ATK_PLAYER) != 0, vicP = (flags & N3CB_HIT_VIC_PLAYER) != 0;
    if (atkP && !vicP && vicIsRushBoss) { *flag = N3CB_HIT_RUSH_TO_BOSS; return N3RushHitPct(pct, 1, toBoss); }
    if (vicP && !atkP && atkIsRushBoss) { *flag = N3CB_HIT_RUSH_BY_BOSS; return N3RushHitPct(pct, 1, byBoss); }
    return pct;
}
// ---- the speed of one actor: a rush boss while the rush is live takes the rush speed (it replaces the Practice / Boss Match boss
// speed, as before); else the first user answer that is not 100 (users in order) ----
static inline int N3CbSpeedPick(int rushPct, int isRushBoss, const int* users, int n) {
    if (rushPct > 0 && isRushBoss) return rushPct;
    for (int i = 0; i < n; ++i) if (users[i] > 0 && users[i] != 100) return users[i];
    return 100;
}

// ---- Boss Rush lease: the config holds N3RUSH_LEASE_MS after its last refresh ----
static inline int N3CbLeaseLive(uint64_t lease, int on, uint64_t now) { return lease && on && now >= lease && now - lease < N3RUSH_LEASE_MS; }
// one run at a time: a config from another owner takes over only once the current owner's lease ran out (or the same owner refreshes)
static inline int N3CbOwnerMay(const char* cur, uint64_t lease, uint64_t now, const char* want) {
    if (!cur || !cur[0] || !lease || now < lease || now - lease >= N3RUSH_LEASE_MS) return 1;
    return want && !strcmp(cur, want);
}
// was the boss list asked for within the last ms? at = GetTickCount() | 1, 0 = never. Two frames can share one (even) tick, then at is 1 ms ahead of now:
// the difference is signed, or the list would be emptied while somebody uses it
static inline int N3CbAskedLately(uint32_t now, uint32_t at, uint32_t ms) { return at && (int32_t)(now - at) < (int32_t)ms; }
// boss list merge (combat_bosses.h): add one boss unless its actor is already in, 0, or the list is full; returns the new count
static inline int N3CbBlAdd(N3CbBoss* l, int n, int max, uint64_t actor, uint32_t chr) {
    if (!actor || n >= max) return n;
    for (int i = 0; i < n; ++i) if (l[i].actor == actor) return n;
    memset(&l[n], 0, sizeof l[n]); l[n].actor = actor; l[n].chr = chr;
    return n + 1;
}
#endif
