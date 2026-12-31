// move_states.h - in which state a boss uses a move: normal, in his Dark Realm, or at low health. Pure rules, no game access. C and C++.
// First made by Zack7214 in public v2.0.29 (Pick a move to repeat by boss state), the table with it: he read which moves each boss's AI starts from the
// game's own AI scripts. Game side: move_states_game.h. Menu side: menu/move_states_menu.h. Test: Nioh3Training/tests/move_states_test.c.
//
// A move is counted in the state the boss is in when it starts. Low health is his own phase change when the table knows it (a row with phase 1 or 3), for the
// rest of that life; else health at or below MST_LOW_PCT. Low health wins over the Dark Realm.
// Table (tab separated): chr, action, script, phase, normal, dark_realm, low_health, name. Two files with the same columns: the shipped
// Nioh3Training_boss_moves.tsv (never written) and Nioh3Training_seen_moves.tsv (what this player's bosses did, on top of it).
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MST_NORMAL = 0, MST_DARK = 1, MST_LOW = 2, MST_N = 3, MST_ALL = -1 };
enum { MST_CAP = 4096, MST_NAME = 64, MST_LOW_PCT = 34 };
enum { MST_SCRIPT_NONE = 0, MST_SCRIPT_YES = 1, MST_SCRIPT_LATER = 2, MST_SCRIPT_NEVER = 9 };  // his AI starts it / only after his phase change / never
enum { MST_PHASE_CHANGE = 1, MST_PHASE_LAYER = 2,  // this move is his phase change / the game plays it on top of another one, not a move of his own
       MST_PHASE_FREE = 3,      // his phase change that comes at any health (Rodrigo's fire phase): his health is never set for it. Its name = the state's name
       MST_PHASE_ATTACK = 4 };  // an attack of his that the game files as movement (the hit is an object it spawns)
typedef struct {
    uint32_t chr, id;
    uint32_t shipped[MST_N], seen[MST_N];
    uint8_t script, phase;
    char name[MST_NAME];
} MstRow;
typedef struct { int n; MstRow r[MST_CAP]; } MstTable;

static inline int MstFind(const MstTable* t, uint32_t chr, uint32_t id) {
    for (int i = 0; i < t->n; ++i) if (t->r[i].chr == chr && t->r[i].id == id) return i;
    return -1;
}
static inline MstRow* MstGet(MstTable* t, uint32_t chr, uint32_t id) {
    const int i = MstFind(t, chr, id);
    if (i >= 0) return &t->r[i];
    if (t->n >= MST_CAP || !chr) return 0;
    MstRow* r = &t->r[t->n++];
    memset(r, 0, sizeof *r);
    r->chr = chr; r->id = id;
    return r;
}
static inline uint32_t MstCount(const MstRow* r, int state) { return r->shipped[state] + r->seen[state]; }
static inline uint32_t MstTotal(const MstRow* r) { return MstCount(r, 0) + MstCount(r, 1) + MstCount(r, 2); }
// does he use it in this state: seen there, or his AI script puts it there (a script says nothing about the Dark Realm)
static inline int MstUsedIn(const MstRow* r, int state) {
    if (!r || state < 0 || state >= MST_N) return 0;
    return MstCount(r, state) > 0 || (state == MST_NORMAL && r->script == MST_SCRIPT_YES) || (state == MST_LOW && r->script == MST_SCRIPT_LATER);
}
// not in the picker: a layer the game plays on top, or in his file but never started by his AI (what somebody saw him do beats the script)
static inline int MstHidden(const MstRow* r) { return r && (r->phase == MST_PHASE_LAYER || (r->script == MST_SCRIPT_NEVER && !MstTotal(r))); }
static inline int MstChange(const MstRow* r) { return r && (r->phase == MST_PHASE_CHANGE || r->phase == MST_PHASE_FREE); }
static inline uint32_t MstPhaseAction(const MstTable* t, uint32_t chr) {  // the phase change he uses most, 0 = none known
    const MstRow* best = 0;
    for (int i = 0; i < t->n; ++i) {
        const MstRow* r = &t->r[i];
        if (r->chr == chr && MstChange(r) && (!best || MstTotal(r) > MstTotal(best))) best = r;
    }
    return best ? best->id : 0;
}
static inline int MstStateOf(int dark, int low) { return low ? MST_LOW : dark ? MST_DARK : MST_NORMAL; }

// What has to happen before a move of state 'want' (MST_ALL = no state chosen) repeats, from what he is in now.
enum { MST_NOW_LIVE = 1, MST_NOW_DARK = 2, MST_NOW_LOW = 4, MST_NOW_REALM = 8, MST_NOW_PHASE = 16,  // alive, in his Dark Realm, low health, has a Dark Realm, has a phase change
       MST_NOW_FREE = 32 };  // that change does not depend on his health
enum { MST_DO_HOLD = 1, MST_DO_ENTER = 2, MST_DO_LOW = 4, MST_DO_PHASE = 8, MST_DO_NO_REALM = 16 };
static inline int MstPlan(int now, int want) {
    if (!(now & MST_NOW_LIVE)) return 0;
    int act = now & MST_NOW_DARK ? MST_DO_HOLD : 0;
    if (want == MST_DARK && !(now & MST_NOW_DARK)) act |= now & MST_NOW_REALM ? MST_DO_ENTER | MST_DO_HOLD : MST_DO_NO_REALM;
    if (want == MST_LOW && !(now & MST_NOW_LOW)) act |= now & MST_NOW_FREE ? MST_DO_PHASE : MST_DO_LOW | (now & MST_NOW_PHASE ? MST_DO_PHASE : 0);
    return act;
}

// One line of a table; seen = 1: the counts are the player's own. 0 = a comment, the header or a broken line.
static inline int MstLine(MstTable* t, const char* s, int seen) {
    unsigned long v[7];
    char* e = 0;
    for (int k = 0; k < 7; ++k) {
        if (*s < '0' || *s > '9') return 0;
        v[k] = strtoul(s, &e, 0);
        if (*e != '\t' && !(k == 6 && (!*e || *e == '\r'))) return 0;
        s = *e ? e + 1 : e;
    }
    if (!v[0] || v[1] > 0xFFFF) return 0;
    MstRow* r = MstGet(t, (uint32_t)v[0], (uint32_t)v[1]);
    if (!r) return 0;
    for (int k = 0; k < MST_N; ++k) (seen ? r->seen : r->shipped)[k] = (uint32_t)v[4 + k];
    if (seen) return 1;
    r->script = (uint8_t)(v[2] == MST_SCRIPT_YES || v[2] == MST_SCRIPT_LATER || v[2] == MST_SCRIPT_NEVER ? v[2] : MST_SCRIPT_NONE);
    r->phase = (uint8_t)(v[3] > MST_PHASE_ATTACK ? 0 : v[3]);
    size_t n = 0;
    if (e[0] == '\t') for (; s[n] && s[n] != '\r' && s[n] != '\t' && n + 1 < MST_NAME; ++n) r->name[n] = s[n];
    r->name[n] = 0;
    return 1;
}
static inline int MstLoadText(MstTable* t, char* text, int seen) {  // cuts the text into lines
    int n = 0;
    for (char* p = text; p && *p;) {
        char* e = strchr(p, '\n');
        if (e) *e = 0;
        n += MstLine(t, p, seen);
        p = e ? e + 1 : 0;
    }
    return n;
}
static inline int MstWriteSeen(const MstTable* t, FILE* f) {
    int n = 0;
    fprintf(f, "chr\taction\tscript\tphase\tnormal\tdark_realm\tlow_health\tname\r\n");
    for (int i = 0; i < t->n; ++i) {
        const MstRow* r = &t->r[i];
        if (!(r->seen[0] | r->seen[1] | r->seen[2])) continue;
        fprintf(f, "%u\t0x%X\t0\t0\t%u\t%u\t%u\t\r\n", r->chr, r->id, r->seen[0], r->seen[1], r->seen[2]); ++n;
    }
    return n;
}
