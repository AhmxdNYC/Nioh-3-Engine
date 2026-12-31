// enemies_waves_calc.h - a Picture Scroll's waves again, and the words of the test commands. Pure logic (no game access). Game side:
// enemies_waves.h, enemies_cmd.h. Tests: tests/enemies_calc_test.c.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../shared/abi/summon_abi.h"

// ---- the rounds. The scroll's script asks "are the waves won?" again and again (Emaki::IsClearWaveBattle); every answer goes through here.
#define WV_GAP_MS 5000u     // the last bodies go first
#define WV_TRY_MS 500u      // not started: asked again this much later ..
#define WV_TRIES 6          // .. this often, then the win is the script's
#define WV_BODY_MS 15000u   // the gap may grow by this much while a body of the last round still lies at its placement
typedef struct { int state, left, rounds, tries; uint32_t gap; uint64_t t; } WvState;  // t = the win, or the last try
static inline void WvArm(WvState* w, int times, uint32_t gap) {
    memset(w, 0, sizeof *w);
    w->left = times > 0 ? times : 0; w->gap = gap ? gap : WV_GAP_MS; w->state = times > 0 ? N3_WV_READY : N3_WV_OFF;
}
static inline int WvOn(const WvState* w) { return w->state >= N3_WV_READY && w->state <= N3_WV_LAST; }
// Before the game's own answer: 1 = have the game start the waves now.
static inline int WvAsk(WvState* w, uint64_t now) {
    if (w->state != N3_WV_GAP || now - w->t < (w->tries ? WV_TRY_MS : w->gap)) return 0;
    w->state = N3_WV_ASKED; w->t = now; ++w->tries;
    return 1;
}
// The gap is over and the first request is due: 1 = the bodies are worth a look, with one left the request waits.
static inline int WvLook(const WvState* w, uint64_t now) { return w->state == N3_WV_GAP && !w->tries && now - w->t >= w->gap && now - w->t < (uint64_t)w->gap + WV_BODY_MS; }
// won = the game's answer; returns the script's.
static inline int WvAnswer(WvState* w, int won, uint64_t now) {
    switch (w->state) {
    case N3_WV_READY:
        if (!won) return 0;
        ++w->rounds; w->state = N3_WV_GAP; w->t = now; w->tries = 0;
        return 0;
    case N3_WV_GAP: return 0;
    case N3_WV_ASKED:
        if (!won) { --w->left; w->tries = 0; w->state = w->left > 0 ? N3_WV_READY : N3_WV_LAST; return 0; }
        if (w->tries < WV_TRIES) { w->state = N3_WV_GAP; return 0; }
        w->state = N3_WV_REFUSED;
        return 1;
    case N3_WV_LAST:
        if (won) { ++w->rounds; w->state = N3_WV_OFF; }
        return won;
    default: return won;
    }
}
// A load: a scroll that was not won yet keeps the order (it is given before the scroll starts), after a win it is over.
static inline int WvLoad(WvState* w) { if (!WvOn(w) || !w->rounds) return 0; w->state = N3_WV_OFF; return 1; }

// ---- the test commands, one per line:
//   owners                                       the placements of this area, and whether an enemy can come without one
//   enemy <chr>xN [<chr>xN ...] [dist=600] [way=auto|owner|player|free] [rooms=1] [left=0]     one group; rooms = so many groups one after the
//                                                other, the next when only `left` enemies of the one before still live (0 = it is cleared)
//   status | stop (every enemy/boss away) | kill (every enemy/boss dies) | hp <1..1000> (their HP, per mille) | heal (refill player HP)
//   sethp <pct> (active test bosses/enemies HP %, clamped 1..100) | setki <pct> (0..100) | setmaxki <pct> (1..100, Yokai Red Max-Ki) | invuln <0|1>
//   boss <chr> [dist=600]                         summon one boss via BsAlloc with N3_SP_BAR (real Boss HP bar)
//   wave <n> [gap ms] | wave off
enum { EC_NONE, EC_BAD, EC_OWNERS, EC_ENEMY, EC_STATUS, EC_STOP, EC_KILL, EC_HP, EC_WAVE, EC_BOSS, EC_HEAL, EC_SETHP, EC_SETKI, EC_SETMAXKI, EC_INVULN };
#define EC_KINDS 4
typedef struct { int op, kinds, total, way, rooms, left, n; uint32_t chr[EC_KINDS]; int count[EC_KINDS]; float dist; uint32_t gap; } EcCmd;
static inline int EcParse(const char* line, EcCmd* c) {
    char op[12] = "", w[32]; int used = 0;
    memset(c, 0, sizeof *c);
    if (sscanf(line, " %11s%n", op, &used) != 1 || op[0] == '#' || op[0] == ';') return EC_NONE;
    const char* p = line + used;
    c->op = EC_BAD; c->dist = 600.0f; c->rooms = 1;
    if (!strcmp(op, "owners")) return c->op = EC_OWNERS;
    if (!strcmp(op, "status")) return c->op = EC_STATUS;
    if (!strcmp(op, "stop")) return c->op = EC_STOP;
    if (!strcmp(op, "kill")) return c->op = EC_KILL;
    if (!strcmp(op, "heal")) return c->op = EC_HEAL;
    if (!strcmp(op, "hp")) { c->n = atoi(p); return c->op = c->n >= 1 && c->n <= 1000 ? EC_HP : EC_BAD; }
    if (!strcmp(op, "sethp")) { int v = 0; if (sscanf(p, " %d", &v) != 1) return EC_BAD; c->n = v < 1 ? 1 : v > 100 ? 100 : v; return c->op = EC_SETHP; }
    if (!strcmp(op, "setki")) { int v = 0; if (sscanf(p, " %d", &v) != 1) return EC_BAD; c->n = v < 0 ? 0 : v > 100 ? 100 : v; return c->op = EC_SETKI; }
    if (!strcmp(op, "setmaxki")) { int v = 0; if (sscanf(p, " %d", &v) != 1) return EC_BAD; c->n = v < 1 ? 1 : v > 100 ? 100 : v; return c->op = EC_SETMAXKI; }
    if (!strcmp(op, "invuln")) { int v = -1; if (sscanf(p, " %d", &v) != 1 || (v != 0 && v != 1)) return EC_BAD; c->n = v; return c->op = EC_INVULN; }
    if (!strcmp(op, "wave")) {
        int gap = 0, k = sscanf(p, "%31s %d", w, &gap);
        if (k < 1) return EC_BAD;
        c->n = strcmp(w, "off") ? atoi(w) : 0; c->gap = gap > 0 ? (uint32_t)gap : 0;
        return c->op = c->n > 0 || !strcmp(w, "off") ? EC_WAVE : EC_BAD;
    }
    if (!strcmp(op, "boss")) {
        unsigned chr = 0;
        while (sscanf(p, " %31s%n", w, &used) == 1) {
            p += used;
            if (!strncmp(w, "dist=", 5)) { c->dist = (float)atof(w + 5); if (!(c->dist >= 100.0f && c->dist <= 5000.0f)) return EC_BAD; }
            else if (!chr && sscanf(w, "%u", &chr) == 1 && chr) { c->chr[0] = chr; c->count[0] = 1; c->kinds = 1; c->total = 1; }
            else return EC_BAD;
        }
        return c->op = chr ? EC_BOSS : EC_BAD;
    }
    if (strcmp(op, "enemy")) return EC_BAD;
    while (sscanf(p, " %31s%n", w, &used) == 1) {
        unsigned chr = 0; int n = 1;
        p += used;
        if (!strncmp(w, "dist=", 5)) { c->dist = (float)atof(w + 5); if (!(c->dist >= 100.0f && c->dist <= 5000.0f)) return EC_BAD; }
        else if (!strncmp(w, "rooms=", 6)) { c->rooms = atoi(w + 6); if (c->rooms < 1 || c->rooms > 99) return EC_BAD; }
        else if (!strncmp(w, "left=", 5)) { c->left = atoi(w + 5); if (c->left < 0 || c->left >= N3_EN_GROUP_MAX) return EC_BAD; }
        else if (!strncmp(w, "way=", 4)) {
            c->way = !strcmp(w + 4, "auto") ? 0 : !strcmp(w + 4, "owner") ? 1 : !strcmp(w + 4, "player") ? 2 : !strcmp(w + 4, "free") ? 3 : -1;
            if (c->way < 0) return EC_BAD;
        } else {
            if (sscanf(w, "%ux%d", &chr, &n) < 1 || !chr || n < 1 || c->kinds == EC_KINDS || c->total + n > N3_EN_GROUP_MAX) return EC_BAD;
            c->chr[c->kinds] = chr; c->count[c->kinds++] = n; c->total += n;
        }
    }
    return c->op = c->total ? EC_ENEMY : EC_BAD;
}
// The k-th enemy of a group: the kinds take turns, so the two kinds stand mixed.
static inline uint32_t EcKind(const EcCmd* c, int k) {
    for (int round = 0, at = 0; round < N3_EN_GROUP_MAX; ++round) for (int i = 0; i < c->kinds; ++i) if (round < c->count[i] && at++ == k) return c->chr[i];
    return 0;
}
