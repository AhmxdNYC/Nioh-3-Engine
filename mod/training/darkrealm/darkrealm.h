// darkrealm.h - pure decision logic for the Dark Realm toggle (darkrealm_game.h has the game side; tests/darkrealm_test.c).
#pragma once
#include <stdint.h>
enum { DR_MAX = 8, DR_RETRY_MS = 3000 };
enum { DR_OP_ENTER = 1, DR_OP_RECENTER = 2, DR_OP_RELEASE = 3 };
typedef struct { uint64_t actor; int alive, sphere; } DrBoss;                  // one live boss this tick
typedef struct { uint64_t actor; int op; } DrAction;
typedef struct { uint64_t mine[DR_MAX]; uint32_t tLast[DR_MAX]; int n; int wasOn; } DrState;  // spheres this mod added
static int DrMineIdx(const DrState* s, uint64_t a) { for (int i = 0; i < s->n; ++i) if (s->mine[i] == a) return i; return -1; }
// regression #158152/#158275 NIT: OFF with nothing of ours left (and nothing to release) = no work at all, so DrTick returns before AcdCollect.
static int DrIdle(const DrState* s, int on) { return !on && !s->wasOn && s->n == 0; }
// One 'has a Dark Realm' log line per boss actor: a ring of seen actors (the old fixed list stopped recording after 32 and then logged every tick).
// Returns 1 when the actor is new (caller logs), 0 when already seen.
static int DrSeenAdd(uint64_t* ring, int cap, int* next, uint64_t a) {
    for (int i = 0; i < cap; ++i) if (ring[i] == a) return 0;
    ring[*next] = a; *next = (*next + 1) % cap; return 1;
}
// on = toggle, inRealm = native realm flag (player inside some sphere). Returns the actions to run now, in order.
static int DrPlan(DrState* s, int on, int inRealm, const DrBoss* b, int nb, uint32_t now, DrAction* out) {
    int na = 0;
    // forget bosses that are gone or dead (the game removes a dead boss's sphere itself: [chr+0x8D4]==3)
    for (int i = 0; i < s->n; ) {
        int keep = 0; for (int j = 0; j < nb; ++j) if (b[j].actor == s->mine[i] && b[j].alive) keep = 1;
        if (keep) { ++i; continue; }
        s->mine[i] = s->mine[s->n - 1]; s->tLast[i] = s->tLast[s->n - 1]; --s->n;
    }
    if (!on) {
        if (s->wasOn) for (int i = 0; i < s->n; ++i) for (int j = 0; j < nb; ++j) if (b[j].actor == s->mine[i] && b[j].sphere) out[na++] = (DrAction){s->mine[i], DR_OP_RELEASE};
        s->n = 0; s->wasOn = 0; return na;
    }
    s->wasOn = 1;
    for (int j = 0; j < nb && na < DR_MAX; ++j) {
        if (!b[j].alive) continue;
        int i = DrMineIdx(s, b[j].actor);
        if (i >= 0 && now - s->tLast[i] < DR_RETRY_MS) continue;
        int op = 0;
        if (!b[j].sphere) op = DR_OP_ENTER;                       // never had one, or the boss's leave event / the native timer removed it
        else if (!inRealm && i >= 0) op = DR_OP_RECENTER;          // ours, but the player is outside it (centre stays where the boss stood)
        if (!op) continue;
        if (i < 0) { if (s->n >= DR_MAX) continue; i = s->n++; s->mine[i] = b[j].actor; }
        s->tLast[i] = now; out[na++] = (DrAction){b[j].actor, op};
    }
    return na;
}
