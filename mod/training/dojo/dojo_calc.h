// dojo_calc.h - 'Dojo practice' ([Dojo] in Nioh3Training.ini): the pure rules, no game access (tests/dojo_calc_test.c).
// Game glue: dojo_game.h. Menu page: ../menu/dojo_page_menu.h. Uses BvTimer / BvRefillDue / BvHpTarget / BvHpFloorDmg (boss_vitals.h).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../../boss_vitals/boss_vitals.h"

// ---- settings ----
enum { DJ_ON = 0, DJ_HP = 1, DJ_START = 2, DJ_NODIE = 3, DJ_N = 4 };
static const char* const kDjKey[DJ_N] = {"Enabled", "EnemyHealthPct", "StartHealthPct", "EnemiesDontDie"};
static inline int DjDefault(int what) { return what == DJ_HP || what == DJ_START ? 100 : 0; }
static inline int DjClamp(int what, int v) {
    if (what == DJ_HP) return v < 10 ? 10 : v > 1000 ? 1000 : v;
    if (what == DJ_START) return v < 1 ? 1 : v > 100 ? 100 : v;
    return v != 0;
}
// Left (-1) / Right (+1); A (0) flips a switch and steps a number up, back to the lowest after the highest.
static inline int DjStep(int what, int v, int dir) {
    static const int hp[] = {10, 25, 50, 75, 100, 125, 150, 200, 300, 400, 500, 750, 1000};
    static const int start[] = {1, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    if (what != DJ_HP && what != DJ_START) return dir ? dir > 0 : !v;
    const int* st = what == DJ_HP ? hp : start;
    const int n = what == DJ_HP ? (int)(sizeof hp / sizeof hp[0]) : (int)(sizeof start / sizeof start[0]);
    v = DjClamp(what, v);
    if (dir < 0) { for (int i = n - 1; i >= 0; --i) if (st[i] < v) return st[i]; return st[0]; }
    for (int i = 0; i < n; ++i) if (st[i] > v) return st[i];
    return dir ? st[n - 1] : st[0];
}

// ---- where: the boss catalogue's own rows (Bosses tool, catalogue()), so no mission list here ----
typedef struct { uint32_t mission; int world, dojo, lesson; } DjMission;
static inline int DjField(const char* line, const char* end, int col, char* out, int cap) {
    const char* p = line;
    for (int c = 0; c < col; ++c) { while (p < end && *p != '\t') ++p; if (p >= end) { out[0] = 0; return 0; } ++p; }
    int n = 0;
    while (p < end && *p != '\t' && *p != '\r') { if (n < cap - 1) out[n++] = *p; ++p; }
    out[n] = 0;
    return n;
}
// The rows of the game's own Dojo missions (mission_class dojo-way) and every lesson row. Returns how many, -1 = not that table.
static inline int DjParse(const char* text, DjMission* out, int cap) {
    static const char* const want[4] = {"replay_mission_id", "region_byte", "mission_class", "lesson"};
    int col[4] = {-1, -1, -1, -1}, n = 0, head = 0;
    for (const char* p = text; p && *p; ) {
        const char* e = strchr(p, '\n'); if (!e) e = p + strlen(p);
        char f[4][32];
        if (*p != '#' && !head) {
            head = 1;
            int cols = 1; for (const char* q = p; q < e; ++q) cols += *q == '\t';
            for (int c = 0; c < cols; ++c) { DjField(p, e, c, f[0], sizeof f[0]); for (int k = 0; k < 4; ++k) if (!strcmp(f[0], want[k])) col[k] = c; }
            for (int k = 0; k < 4; ++k) if (col[k] < 0) return -1;
        } else if (*p != '#' && n < cap) {
            for (int k = 0; k < 4; ++k) DjField(p, e, col[k], f[k], sizeof f[k]);
            const DjMission m = {(uint32_t)strtoul(f[0], 0, 0), (int)strtol(f[1], 0, 0), !strcmp(f[2], "dojo-way"), !strcmp(f[3], "1")};
            if (m.mission && (m.dojo || m.lesson)) out[n++] = m;
        }
        p = *e ? e + 1 : e;
    }
    return head ? n : -1;
}
enum { DJ_NOWHERE = 0, DJ_DOJO = 1, DJ_PRACTICE = 2, DJ_LESSON = 4, DJ_ONLINE = 8, DJ_UNSURE = 16 };  // the last two: only for the menu, DjHeld
// online: 1 online or co-op, 0 offline, -1 the game does not say (then it stays off as well)
static inline int DjHeld(int online) { return !online ? 0 : online > 0 ? DJ_ONLINE : DJ_UNSURE; }
// A Dojo mission counts only in its own world; other missions in that world do not. A Practice session counts anywhere.
static inline int DjPlace(const DjMission* t, int n, uint32_t mission, int world, int practice, int lessonCtx) {
    int r = practice ? DJ_PRACTICE : DJ_NOWHERE, lesson = lessonCtx != 0;
    for (int i = 0; mission && i < n; ++i) if (t[i].mission == mission) {
        if (t[i].dojo && t[i].world == world) r |= DJ_DOJO;
        lesson |= t[i].lesson;
    }
    return r ? r | (lesson ? DJ_LESSON : 0) : DJ_NOWHERE;
}

// ---- who: the game's own test for a target is 'another team'. team -999 = unreadable; soul = a soul core yokai / form ----
static inline int DjHostile(int isPlayer, int soul, int team, int playerTeam) { return !isPlayer && !soul && team >= 0 && playerTeam >= 0 && team != playerTeam; }

// ---- damage: health 200 % = half damage. A real hit never becomes 0; heals (<= 0) stay ----
static inline int DjScale(int dmg, int hpPct) {
    if (dmg <= 0 || hpPct == 100) return dmg;
    const int64_t p = DjClamp(DJ_HP, hpPct), r = ((int64_t)dmg * 100 + p / 2) / p;
    return r < 1 ? 1 : r > 0x7FFFFFFF ? 0x7FFFFFFF : (int)r;
}

// ---- one enemy ----
typedef struct { volatile uint64_t st; uint64_t a, max; uint32_t handle; int mark, settle, started; BvTimer t; } DjEnt;
#define DJ_ENTS 256
#define DJ_SETTLE 4  // scans (50 ms each) with the same max HP before the start health is written: the game fills a new enemy's HP first
// The entry of this actor, or a new one. Another handle or status block at the same address is another enemy. 0 = table full.
static inline DjEnt* DjSee(DjEnt* t, uint64_t a, uint32_t handle, uint64_t st) {
    DjEnt* free_ = 0;
    for (int i = 0; i < DJ_ENTS; ++i) {
        if (t[i].st && t[i].a == a) {
            if (t[i].handle == handle && t[i].st == st) { t[i].mark = 1; return &t[i]; }
            t[i].st = 0;
        }
        if (!t[i].st && !free_) free_ = &t[i];
    }
    if (!free_) return 0;
    memset(free_, 0, sizeof *free_);
    free_->a = a; free_->handle = handle; free_->mark = 1; free_->st = st;
    return free_;
}
// End of a scan: enemies not seen in it are gone (left, died, changed side).
static inline void DjSweep(DjEnt* t) { for (int i = 0; i < DJ_ENTS; ++i) { if (!t[i].mark) t[i].st = 0; t[i].mark = 0; } }
static inline DjEnt* DjByHp(DjEnt* t, uint64_t hp) {  // hp = status + 0x38 (the hit's victim)
    for (int i = 0; hp && i < DJ_ENTS; ++i) if (t[i].st && t[i].st + 0x38 == hp) return &t[i];
    return 0;
}
// A boss's own Health and Ki page wins: infinite health = it owns the HP; its own HP level replaces the start health.
typedef struct { int slot, infHp, hpPct; } DjOwn;  // slot 0 = no Training letter
static inline int DjOwnLevel(const DjOwn* o) { return o->slot && (o->infHp || o->hpPct != 100); }
static inline int DjLevel(const DjOwn* o, int startPct) { return o->slot && o->hpPct != 100 ? o->hpPct : startPct; }
// Start health: 1 = write *out. Once per enemy, only down, never in the HP-0 window.
static inline int DjStart(DjEnt* e, const DjOwn* o, int startPct, int window, uint64_t cur, uint64_t max, uint64_t* out) {
    if (e->started || window || !cur || !max) return 0;
    if (max != e->max) { e->max = max; e->settle = 0; return 0; }
    if (++e->settle < DJ_SETTLE) return 0;
    e->started = 1;
    *out = BvHpTarget(max, startPct);
    return !DjOwnLevel(o) && cur > *out;
}
static inline int DjNoDie(int noDie, int place, const DjOwn* o, int window) { return noDie && place && !(place & DJ_LESSON) && !window && !(o->slot && o->infHp); }
// Refill after the hits stopped: 1 = write *out.
static inline int DjRefill(DjEnt* e, int on, const DjOwn* o, int startPct, int delayMs, uint32_t now, uint64_t cur, uint64_t max, uint64_t* out) {
    const int due = BvRefillDue(&e->t, (double)cur, now, delayMs, 0.5);
    *out = BvHpTarget(max, DjLevel(o, startPct));
    return on && due && cur && cur < *out;
}
// Lowest real HP a hit may leave: above the KiBreakNoFinisher reserve when that watches the enemy (its own floor without one: 2).
static inline uint64_t DjFloor(int watched, int64_t reserve) { return !watched ? 1 : reserve > 0 ? (uint64_t)reserve + 1 : 2; }
