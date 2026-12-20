// match_fight_ctx_calc.h - boss fight start / end events as Core v4 ctx keys (Fight Context, tools plan S6; audit #12). C and C++.
// Pure: key names, packing and the reader's catch-up rule; no code that touches the game or Core.
// Writer: Boss Rematch (mod/boss_rematch/bosslog.cpp): a story boss / Boss Match / native practice fight started (BossBattleMode),
// ended (BossBattleModeEnd, Leave arena) or its mission clear was confirmed. Reader: whoever keeps a fight recorder (today
// Training's "Fights" report, training/match_fight_ctx_game.h). Neither looks the other up: with the reader off the events are
// simply not recorded; with the writer off there are none (rules 3 / 12 / 13).
// Layout: a ring of N3MF_RING events. The writer fills slot (seq % N3MF_RING) ("match.fight.e<i>" = packed event, "match.fight.p<i>"
// = placement id) and then sets "match.fight.seq" (last). The reader keeps the last seq it handled and replays every newer one.
#ifndef N3_MATCH_FIGHT_CTX_CALC_H
#define N3_MATCH_FIGHT_CTX_CALC_H
#include <stdint.h>
#include <stdio.h>

#define N3MF_SEQ "match.fight.seq"
#define N3MF_RING 8
#define N3MF_EV_FMT "match.fight.e%d"
#define N3MF_PL_FMT "match.fight.p%d"

// phases (the recorder's FightMark phases)
#define N3MF_START 1
#define N3MF_WIN 2  // the fight's end, after a confirmed native clear
#define N3MF_QUIT 4 // the fight's end without a confirmed clear (the recorder makes it a loss when the player is dead)
#define N3MF_CONFIRM 8  // the native mission clear of the open fight was confirmed (before the save-protection veto)
// modes (the recorder's modes): 1 Boss Match, 2 Practice, 3 story / field boss
typedef struct N3MfEvent {
    int phase, mode;
    uint32_t row;      // the catalogue row id's hex part ("R1CBC" -> 0x1CBC); 0 = none (a story boss, a scroll, an "X" row)
    uint32_t mission;  // the running mission (game state +0x28); 0 = none
    uint32_t placement;  // the boss placement that opened the fight (start only); 0 = unknown
} N3MfEvent;

static inline int64_t N3MfPack(const N3MfEvent* e) {
    return (int64_t)((uint64_t)(e->phase & 0xF) | (uint64_t)(e->mode & 0xF) << 4 | (uint64_t)(e->row & 0xFFFFu) << 8 |
                     (uint64_t)e->mission << 32);
}
static inline N3MfEvent N3MfUnpack(int64_t v, int64_t placement) {
    N3MfEvent e;
    const uint64_t u = (uint64_t)v;
    e.phase = (int)(u & 0xF); e.mode = (int)(u >> 4 & 0xF); e.row = (uint32_t)(u >> 8 & 0xFFFFu); e.mission = (uint32_t)(u >> 32);
    e.placement = (uint32_t)placement;
    return e;
}
// "R1CBC" -> 0x1CBC; anything else (no id, an "X..." row, more than 4 hex digits) -> 0
static inline uint32_t N3MfRowHex(const char* id) {
    uint32_t v = 0; int n = 0;
    if (!id || id[0] != 'R' || !id[1]) return 0;
    for (const char* p = id + 1; *p; ++p, ++n) {
        const char c = *p;
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0 || n >= 4) return 0;
        v = v << 4 | (uint32_t)d;
    }
    return v;
}
static inline void N3MfRowId(uint32_t row, char out[8]) { if (row) snprintf(out, 8, "R%04X", row & 0xFFFFu); else out[0] = 0; }
static inline void N3MfKey(char out[32], const char* fmt, int64_t seq) { snprintf(out, 32, fmt, (int)(seq % N3MF_RING)); }
// The reader's next seq to handle after `seen`, given the writer's `now`: seen + 1, or (lapped / first look) the oldest still in the
// ring. Returns 0 when there is nothing new. A first look (seen < 0) starts at `now` + 1: old events from before the reader ran
// are not replayed.
static inline int64_t N3MfNext(int64_t seen, int64_t now) {
    if (seen < 0 || now <= seen) return 0;
    if (now - seen > N3MF_RING) return now - N3MF_RING + 1;
    return seen + 1;
}
#endif
