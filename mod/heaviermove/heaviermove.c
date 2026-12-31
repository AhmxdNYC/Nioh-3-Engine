// Nioh3HeavierMovement.dll - Heavier Movement: the player's jumps and falls are less floaty. Jump height, enemies and dodges are the game's own.
//
// Animation speed is one more factor on the player's play speed, for everything he does (attacks, dodges, running), at the same place as the
// jump sliders, so the two multiply. The clock of an action and its movement go with it: the same distance in less or more time. It also
// counts while transformed and in leaps: by the code the time step of a leap's arc follows the play speed, so it should land where it did (U9).
//
// Turn speed is how fast he turns toward the stick (or the enemy he is locked on to) while he runs and walks, at the game's own turn step (U10); Turn speed in attacks is the same for attacks (U11).
//
// Hit stop scales how long the fighters stand still on a hit. Plain hits have none in this game; a few moves do, such as Deflect (U12). The
// hook is on the game's function that sets it once per hit for both sides, so both get the same scale. Only hits by or on the player. Does not
// need the other places, and they not it.
//
// The game has two ways through the air, and each has its own two sliders:
//   jumps (standing, running, double) are pure animation: no gravity, the height is in the picture. The mod raises their play speed, one
//     value on the way up and one on the way down. The hook is on one factor of the game's play speed ("rate"), so the action's clock, the
//     movement and the picture stay together, and other mods that change the play speed still count. The takeoff and landing moves keep theirs.
//   falls and air attacks run on the game's gravity step ("gravity"), once or twice per game step, with the time step already scaled by the
//     game's own state factors. While falling, the step gets longer (Fall weight); when the game then holds the speed at its limit, the limit
//     is moved down (Top fall speed). This hook also notes air moves without gravity that are not on the jump
//     list, so it is in for the jump sliders too.
// Left alone: enemies and other players, online / co-op, a transformed player, leaps at a target (their arc is computed from the game's
// gravity, they would land short with more gravity or a faster jump alone). With all sliders at normal nothing is hooked; a hook that is in passes everything through.
//
// What only a log of a real session can prove is in hm_unproven.h and nowhere else.
//
// Threads: a worker finds the places once the game's code is unpacked and ends. The Core tick (game thread, every frame) reads the ini and
// decides who the player is and if the mod may act. The hooks only read that decision.
// No other mod is needed. Settings: its own Nioh3HeavierMovement.ini next to the DLL.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "../common/gamerva.h"
#include "../common/code_wait.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3HeavierMovement"
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/scene_read.h"
#include "../common/own_ini.h"
#include "../common/mod_tick.h"
#include "../shared/pattern_skip.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "hm_calc.h"
#include "hm_sites.h"

#define HM_MOD "HeavierMovement"
typedef void (*HmGravityFn)(uint64_t body, float step, uint8_t dbl);
typedef float (*HmLookupFn)(uint64_t table, uint32_t id);
typedef float (*HmRateFn)(uint64_t ctrl);
typedef uint64_t (*HmHitFn)(uint64_t hit);
typedef void (*HmPlayFn)(uint64_t anim, float speed, uint8_t layer);
typedef void (*HmTurnFn)(uint64_t ctrl, uint64_t body);

// found by the worker, written before g_hm_places
static uint8_t* g_hm_site;               // the gravity step
static const uint64_t* g_hm_table;       // the game's pointer to the object with the parameter table (+230)
static HmLookupFn g_hm_lookup;
static uint8_t* g_hm_rateSite;           // a factor of the play speed
static HmPlayFn g_hm_play;               // hands a play speed to the animation
static uint8_t* g_hm_hitSite;            // sets the hit stop of both sides; 0 = not found: only that slider is off
static uint8_t (*g_hm_hitCounts)(uint64_t hit);
static HmHitFn g_hm_hitA, g_hm_hitB;     // the controllers of the attacker and of the one who is hit
static uint32_t g_hm_hitOwn;             // where the hit has its own "who", the time is 4 further
static uint8_t* g_hm_turnSite;           // the turn step; 0 = not on this game version, only Turn speed is off
static volatile LONG g_hm_places;        // 0 searching, 1 found, -1 not found

static HmGravityFn g_hm_orig;            // the game's gravity step (or the hook of another mod that was there first)
static int g_hm_hooked, g_hm_refused;    // tick only
static HmRateFn g_hm_rateOrig;
static int g_hm_rateHooked, g_hm_rateRefused;  // tick only
static HmTurnFn g_hm_turnOrig;
static int g_hm_attackOk;                 // the part for attacks was found in it; 0 = only Turn speed in attacks is off
static int g_hm_turnHooked, g_hm_turnRefused;  // tick only
static HmHitFn g_hm_hitOrig;
static int g_hm_hitHooked, g_hm_hitRefused;    // tick only
static char g_hm_ini[MAX_PATH];

// what the hook goes by; written by the tick only
static volatile LONG g_hm_fall, g_hm_top, g_hm_rise, g_hm_drop, g_hm_anim = 100, g_hm_turn, g_hm_attack, g_hm_stop = 100;  // the sliders
static volatile LONG g_hm_act;                            // 1 = act on g_hm_player
static volatile uint64_t g_hm_player;
static volatile LONG g_hm_fallOk;                         // 1 = these two are usable; only the fall sliders need them
static volatile float g_hm_g, g_hm_cap;                   // the game's gravity and fall limit

// this fall, for the log: the hook counts, the tick says it once the fall is over
static volatile LONG g_hm_n, g_hm_nTop, g_hm_nLeap, g_hm_nForm, g_hm_last;
static volatile float g_hm_low;

// the jump going on; only the two hooks use it, and the game steps one character on one thread at a time
static HmJump g_hm_j;
static float g_hm_factor = 1.f;                           // what the animation g_hm_janim has in it right now
static uint64_t g_hm_jctrl, g_hm_jchr, g_hm_janim;       // whose jump and factor these are
static LONGLONG g_hm_t0, g_hm_tTop;
// the last finished jump, for the log: the hook fills it while 0 and sets 1, the tick says it and sets 0
static struct { HmJump j; float msUp, msDown; } g_hm_done;
static volatile LONG g_hm_doneFull;
// the turn going on (only the turn hook uses it) and the last finished one, handed over like the jump
static HmTurn g_hm_t, g_hm_tDone;
static LONGLONG g_hm_tLast;
static volatile LONG g_hm_tFull;
static volatile LONG g_hm_other[32], g_hm_otherN;         // numbers of air actions without gravity that are not on the list (U7)

static struct { float a, b; int pct, mine; unsigned id; } g_hm_hitSaid;  // the last scaled hit, for the log: as g_hm_done
static volatile LONG g_hm_hitFull, g_hm_hitNone;           // hitNone: his hits that came through here and have no freeze

static LONGLONG HmNow(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static float HmMs(LONGLONG d) { static LARGE_INTEGER f; if (!f.QuadPart) QueryPerformanceFrequency(&f); return (float)((double)d * 1000.0 / (double)f.QuadPart); }
// The action of this controller, 0 = none. nograv = it moves without the game's gravity.
static uint64_t HmAction(uint64_t ctrl, unsigned* id, int* nograv) {
    const uint64_t a = *(volatile uint64_t*)(ctrl + 0xE8), row = a ? *(volatile uint64_t*)(a + 0x20) : 0;
    if (!row) { *id = 0; *nograv = 0; return 0; }
    *id = *(volatile uint16_t*)(row + 0xC);
    *nograv = (int)(*(volatile uint64_t*)row >> 32 & 1);
    return row;
}
static int HmLeftAlone(uint64_t ctrl, uint64_t chr) {
    const uint64_t st = *(volatile uint64_t*)(chr + 0x3A0);
    return !st || *(volatile uint8_t*)(st + 0x188) & 2 || HmLeap(*(volatile uint64_t*)(ctrl + 0x1060));
}
static void HmJumpDone(void) {
    if (!g_hm_j.row || g_hm_doneFull) return;
    const LONGLONG t = HmNow();
    g_hm_done.j = g_hm_j;
    g_hm_done.msUp = HmMs((g_hm_j.down ? g_hm_tTop : t) - g_hm_t0); g_hm_done.msDown = g_hm_j.down ? HmMs(t - g_hm_tTop) : 0.f;
    InterlockedExchange(&g_hm_doneFull, 1);
}
// Which factor this controller's play speed gets now. A change is handed to the animation at once: the game itself does that only when it
// notices a new value at the end of its step, and at the start of a step it takes the value without telling the animation.
static __attribute__((noinline)) float HmJumpNow(uint64_t ctrl) {
    __try {
        const uint64_t me = g_hm_player;
        if (!me || *(volatile uint64_t*)(ctrl + 0xE0) != me) return 1.f;
        const uint64_t anim = *(volatile uint64_t*)(me + 0x40);
        // A new character or a new animation has nothing of ours in it. After a respawn one of the three can be new at an address the others keep.
        if (ctrl != g_hm_jctrl || me != g_hm_jchr) { g_hm_jctrl = ctrl; g_hm_jchr = me; g_hm_janim = anim; g_hm_factor = 1.f; g_hm_j.row = 0; }
        if (anim && anim != g_hm_janim) { g_hm_janim = anim; g_hm_factor = 1.f; }
        unsigned id; int nograv;
        const uint64_t row = HmAction(ctrl, &id, &nograv);
        const int on = g_hm_act && MtModOn(), may = row && on && nograv && HmJumpAction(id) && !HmLeftAlone(ctrl, me);
        if (g_hm_j.row && (!may || row != g_hm_j.row)) { HmJumpDone(); g_hm_j.row = 0; }
        const uint64_t other = *(volatile uint64_t*)(ctrl + 0xA0), body = other ? other : *(volatile uint64_t*)(ctrl + 0x20);
        // The height is read here and not in the gravity step: against a wall or a ceiling the game leaves the gravity step out.
        const float h = body ? *(volatile float*)(body + 0x18C) : 0.f;
        if (may && !g_hm_j.row && (g_hm_rise || g_hm_drop)) { HmJumpStart(&g_hm_j, row, id, (int)g_hm_rise, (int)g_hm_drop, h); g_hm_t0 = HmNow(); }
        else if (g_hm_j.row && HmJumpHeight(&g_hm_j, h)) g_hm_tTop = HmNow();
        const float f = HmJumpFactor(&g_hm_j) * (on ? (float)g_hm_anim / 100.f : 1.f);
        if (f != g_hm_factor && anim) {  // no animation right now: nobody was told, so it stays to be done
            const float by = f / g_hm_factor;
            g_hm_factor = f;
            for (int i = 0; i < 6; ++i) g_hm_play(anim, by * *(volatile float*)(anim + (i ? 0xDE8 + (uint64_t)(i - 1) * 0x90 : 0x324)), (uint8_t)i);
        }
        return f;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 1.f; }
}
// Whose step is it? The game asks for this factor with the controller of the character's owner when the character's own data row says so
// (HM_OWNER_CALL in hm_sites.h). So ctrl alone would give the player's speed to a companion of his. The game's only call keeps the real
// controller in rbx, and the jump in front of the hook hands it over as self. It counts only when it proves itself: a controller whose
// character points back at it. Otherwise (another mod's hook in between) ctrl decides, as before.
static __attribute__((noinline)) uint64_t HmWhose(uint64_t ctrl, uint64_t self) {
    if (self == ctrl || self < 65536 || self & 7) return ctrl;
    __try {
        const uint64_t c = *(volatile uint64_t*)(self + 0xE0), h = c > 65536 && !(c & 7) ? *(volatile uint64_t*)(c + 0x3B0) : 0;
        return h > 65536 && !(h & 7) && *(volatile uint64_t*)(h + 8) == self ? self : ctrl;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return ctrl; }
}
static float HmRateHook(uint64_t ctrl, uint64_t self) {
    const float r = g_hm_rateOrig(ctrl), f = HmJumpNow(HmWhose(ctrl, self));
    return f == 1.f ? r : r * f;
}
// Every step in the air, with or without gravity: a move without gravity that is not on the jump list is written down.
static __attribute__((noinline)) void HmWatch(uint64_t body) {
    __try {
        const uint64_t me = g_hm_player, h = me && *(volatile uint64_t*)(body + 0x180) == me ? *(volatile uint64_t*)(me + 0x3B0) : 0;
        const uint64_t ctrl = h ? *(volatile uint64_t*)(h + 8) : 0;
        if (!ctrl) return;
        unsigned id; int nograv;
        const uint64_t row = HmAction(ctrl, &id, &nograv);
        if (!row || !nograv || HmJumpAction(id)) return;
        const LONG n = g_hm_otherN;
        for (LONG i = 0; i < n; ++i) if (g_hm_other[i] == (LONG)id) return;
        if (n < 32) { g_hm_other[n] = (LONG)id; InterlockedExchange(&g_hm_otherN, n + 1); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// Turn speed. The game turns a character once per step, by no more than body+138 (radians per 1/60 s) times his own time step, which has the
// play speed in it: so Animation speed turns him faster or slower too, and the two multiply. For the length of the game's own turn step the
// player's number is higher, then it is what it was: the game sets it anew only when an action begins or one of its events says so. Moves
// steered with the stick and attacks have their own slider each. When the game's number is 0 (an attack past its turn) it stays 0. Toward a
// target the game's step ends at the target, so a higher number only gets him there sooner. Not while transformed, not in leaps.
typedef struct { volatile float* speed; float was, mine, yaw; unsigned id; int pct, attack; } HmTurning;
static __attribute__((noinline)) int HmTurnBegin(uint64_t ctrl, uint64_t body, HmTurning* t) {
    __try {
        const uint64_t me = g_hm_player;
        if (!me || !body || *(volatile uint64_t*)(ctrl + 0xE0) != me) return 0;
        t->speed = 0; t->was = 0.f; t->pct = t->attack = 0; t->yaw = *(volatile float*)(body + 0xA4);
        int nograv; const uint64_t row = HmAction(ctrl, &t->id, &nograv);
        if (!row) return 1;
        const uint64_t flags = *(volatile uint64_t*)row;
        t->pct = HmTurnPct(flags, (int)g_hm_turn, g_hm_attackOk ? (int)g_hm_attack : 0); t->attack = !HmTurnMove(flags);
        if (!t->pct || HmLeftAlone(ctrl, me)) return 1;
        volatile float* const p = (volatile float*)(body + 0x138);
        t->was = *p;
        if (!HmTurnOk(t->was)) return 1;
        t->mine = HmTurnSpeed(t->was, t->pct);
        *p = t->mine; t->speed = p;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) void HmTurnEnd(uint64_t ctrl, uint64_t body, const HmTurning* t) {
    __try {
        if (t->speed && *t->speed == t->mine) *t->speed = t->was;  // unless the game has just set another one
        const LONGLONG now = HmNow();
        const float ms = HmMs(now - g_hm_tLast), by = t->speed ? HmTurnBy(t->yaw, *(volatile float*)(body + 0xA4)) : 0.f;
        g_hm_tLast = now;
        if (!HmTurnStep(&g_hm_t, t->id, t->pct, by, ms, *(volatile float*)(ctrl + 0x40), t->was)) { g_hm_t.attack = t->attack; return; }
        if (!g_hm_tFull) { g_hm_tDone = g_hm_t; InterlockedExchange(&g_hm_tFull, 1); }
        g_hm_t.steps = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void HmTurnHook(uint64_t ctrl, uint64_t body) {
    HmTurning t;
    const int mine = (g_hm_turn || g_hm_attack) && g_hm_act && MtModOn() && HmTurnBegin(ctrl, body, &t);
    g_hm_turnOrig(ctrl, body);
    if (mine) HmTurnEnd(ctrl, body, &t);
}

// Is this the local player's own fall, in a state the mod may change? 1 = yes, 0 = no.
static __attribute__((noinline)) int HmMine(uint64_t body) {
    __try {
        const uint64_t me = g_hm_player;
        if (!me || *(volatile uint64_t*)(body + 0x180) != me || !HmFalling(*(volatile float*)(body + 0x14))) return 0;
        const uint64_t h = *(volatile uint64_t*)(me + 0x3B0), ctrl = h ? *(volatile uint64_t*)(h + 8) : 0;
        if (!ctrl || *(volatile uint64_t*)(ctrl + 0xE0) != me) return 0;
        const uint64_t other = *(volatile uint64_t*)(ctrl + 0xA0);  // the game's own rule: this one, else the one at +20
        if ((other ? other : *(volatile uint64_t*)(ctrl + 0x20)) != body) return 0;
        const uint64_t st = *(volatile uint64_t*)(me + 0x3A0);
        if (!st) return 0;
        if (*(volatile uint8_t*)(st + 0x188) & 2) { InterlockedIncrement(&g_hm_nForm); return 0; }
        if (HmLeap(*(volatile uint64_t*)(ctrl + 0x1060))) { InterlockedIncrement(&g_hm_nLeap); return 0; }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void HmGravityHook(uint64_t body, float step, uint8_t dbl) {
    const HmGravityFn orig = g_hm_orig;
    if (g_hm_act && MtModOn()) HmWatch(body);  // the tick stops with the mod, so g_hm_act alone stays what it was
    if (!g_hm_act || !g_hm_fallOk || !MtModOn() || !(step > 0.f) || !HmMine(body)) { orig(body, step, dbl); return; }
    volatile float* v = (volatile float*)(body + 0x14);  // readable: HmMine has just read it
    const float v0 = *v, mine = HmStep(step, v0, (int)g_hm_fall);
    orig(body, mine, dbl);
    const float v1 = *v, now = HmSpeed(v0, v1, mine, g_hm_g, g_hm_cap, dbl != 0, (int)g_hm_top);
    if (now != v1) { *v = now; InterlockedIncrement(&g_hm_nTop); }
    if (!g_hm_n || now < g_hm_low) g_hm_low = now;
    g_hm_last = (LONG)GetTickCount();
    InterlockedIncrement(&g_hm_n);
}

// The controllers of a hit the player is part of, and what the game is about to set. 0 = not his. A time of 0 or less: this hit has
// no freeze, as most have.
static __attribute__((noinline)) int HmHitOf(uint64_t hit, uint64_t* a, uint64_t* b, HmFreeze* f, int* mine) {
    __try {
        const uint64_t me = g_hm_player;
        if (!me || !g_hm_hitCounts(hit)) return 0;
        *a = g_hm_hitA(hit); *b = g_hm_hitB(hit);
        const int byMe = *a && *(volatile uint64_t*)(*a + 0xE0) == me, onMe = *b && *(volatile uint64_t*)(*b + 0xE0) == me;
        if (!byMe && !onMe) return 0;
        const uint64_t row = *(volatile uint64_t*)(hit + 0x190);
        *f = HmFreezeOf(*(volatile uint8_t*)(row + 0x22), *(volatile uint16_t*)(row + 0x24), *(volatile uint32_t*)(hit + g_hm_hitOwn), *(volatile float*)(hit + g_hm_hitOwn + 4));
        *mine = byMe;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) void HmHitScale(uint64_t a, uint64_t b, HmFreeze f, int pct, int mine) {
    __try {
        if (!(f.a > 0.f || f.b > 0.f)) { InterlockedIncrement(&g_hm_hitNone); return; }
        if (a && f.a > 0.f) *(volatile float*)(a + 0x490) = HmFreezeTime(*(volatile float*)(a + 0x490), f.a, pct);
        if (b && f.b > 0.f) *(volatile float*)(b + 0x488) = HmFreezeTime(*(volatile float*)(b + 0x488), f.b, pct);
        if (!g_hm_hitFull) { g_hm_hitSaid.a = f.a; g_hm_hitSaid.b = f.b; g_hm_hitSaid.pct = pct; g_hm_hitSaid.mine = mine; int nograv; g_hm_hitSaid.id = 0; if (a) HmAction(a, &g_hm_hitSaid.id, &nograv); InterlockedExchange(&g_hm_hitFull, 1); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static uint64_t HmHitHook(uint64_t hit) {
    uint64_t a = 0, b = 0; HmFreeze f = {-1.f, -1.f}; int mine = 0;
    const int pct = (int)g_hm_stop, go = pct != 100 && g_hm_act && MtModOn() && HmHitOf(hit, &a, &b, &f, &mine);
    const uint64_t r = g_hm_hitOrig(hit);
    if (go) HmHitScale(a, b, f, pct, mine);
    return r;
}

static uint8_t* HmCallee(const uint8_t* at) {
    if (*at != 0xE8) return 0;
    return (uint8_t*)HcRel32Dest(at, at);
}
// Every place found once, and the three parts of the gravity code belong together. bad = which one is not there.
static int HmFind(const char** bad) {
    const uint8_t* at[HMS_N] = {0};
    for (int i = 0; i < HMS_MUST; ++i) {
        GrPat p;
        if (!GrParse(kHmSites[i].pat, &p) || GrScan(&p, &at[i]) != 1) { *bad = kHmSites[i].name; return 0; }
    }
    uint8_t* const head = (uint8_t*)at[HMS_GRAVITY] - HM_HEAD;
    const uint8_t* const add = at[HMS_ADD];
    const uint8_t* const limiter = HmCallee(add + HM_ADD_LIMITER);
    int32_t d;
    if (add != head + HM_ADD_AT || !limiter || at[HMS_LIMIT] != limiter + HM_LIMIT_AT) { *bad = "gravity code order"; return 0; }
    memcpy(&d, add + HM_ADD_TABLE, 4);
    g_hm_table = (const uint64_t*)(add + HM_ADD_TABLE + 4 + d);
    g_hm_lookup = (HmLookupFn)(void*)HmCallee(add + HM_ADD_LOOKUP);
    g_hm_site = head;
    if (HmCallee(at[HMS_PUSH] + HM_PUSH_CALL) != at[HMS_PLAY]) { *bad = "play speed code order"; return 0; }
    g_hm_play = (HmPlayFn)(void*)at[HMS_PLAY];
    g_hm_rateSite = (uint8_t*)at[HMS_RATE] - HM_HEAD;
    return 1;
}
// The turn step: found by five patterns that belong together, or only the two turn sliders are off. The part for attacks by one more.
static int HmFindTurn(const char** bad) {
    static const int off[HMT_N] = {HM_HEAD, HM_TURN_YAW, HM_TURN_MOVE, HM_TURN_SPEED, HM_TURN_STICK, HM_TURN_ATTACK};
    const uint8_t* head = 0;
    for (int i = 0; i < HMT_ATTACK; ++i) {
        GrPat p; const uint8_t* at = 0;
        if (!GrParse(kHmTurn[i].pat, &p) || GrScan(&p, &at) != 1) { *bad = kHmTurn[i].name; return 0; }
        if (!i) head = at - off[0];
        else if (at != head + off[i]) { *bad = "turn code order"; return 0; }
    }
    g_hm_turnSite = (uint8_t*)head;
    GrPat p; const uint8_t* at = 0;
    g_hm_attackOk = GrParse(kHmTurn[HMT_ATTACK].pat, &p) && GrScan(&p, &at) == 1 && at == head + off[HMT_ATTACK];
    if (!g_hm_attackOk) Log("not found on this game version: %s. Turn speed in attacks does nothing, the other sliders work", kHmTurn[HMT_ATTACK].name);
    return 1;
}
// The hit function, the two it calls to set the freeze, and where the hit has its own time. Its own search: a game version without it loses
// only this slider.
static int HmFindHit(void) {
    const uint8_t* at[HMS_N] = {0};
    for (int i = HMS_MUST; i < HMS_N; ++i) { GrPat p; if (!GrParse(kHmSites[i].pat, &p) || GrScan(&p, &at[i]) != 1) return 0; }
    uint8_t* const f = (uint8_t*)at[HMS_HIT] - HM_HIT_HEAD; const uint8_t* const own = f + HM_HIT_OWN;
    static const uint8_t who[] = {0x44, 0x8B, 0x93}, cmp[] = {0x41, 0x83, 0xFA, 0x02, 0x77}, time[] = {0xF3, 0x0F, 0x10, 0x93};
    uint32_t w, t; memcpy(&w, own + 3, 4); memcpy(&t, own + 17, 4);
    if (memcmp(own, who, 3) || memcmp(own + 7, cmp, 5) || memcmp(own + 13, time, 4) || t != w + 4 || w > 0x1000) return 0;
    if (HmCallee(f + HM_HIT_FREEZE_A) != at[HMS_FREEZE_A] || HmCallee(f + HM_HIT_FREEZE_B) != at[HMS_FREEZE_B]) return 0;
    g_hm_hitCounts = (uint8_t (*)(uint64_t))(void*)HmCallee(f + HM_HIT_COUNTS);
    g_hm_hitA = (HmHitFn)(void*)HmCallee(f + HM_HIT_A); g_hm_hitB = (HmHitFn)(void*)HmCallee(f + HM_HIT_B);
    if (!g_hm_hitCounts || !g_hm_hitA || !g_hm_hitB) return 0;
    g_hm_hitOwn = w; g_hm_hitSite = f;
    return 1;
}
static DWORD WINAPI HmWorker(LPVOID p) {
    (void)p;
    GrWaitCode(HM_MOD);  // an address looked up while the game's code is still packed stays lost
    GrVerify();
    const char* bad = "";
    const int ok = HmFind(&bad);
    if (ok) Log("found: gravity step, parameter table, leap and transformation marks, play speed");
    else { Log("not found on this game version: %s. The mod does nothing", bad); PSkip_Off(HM_MOD, bad, HM_MOD); }
    if (ok && !HmFindTurn(&bad)) Log("not found on this game version: %s. Turn speed and Turn speed in attacks do nothing, the other sliders work", bad);
    if (ok && !HmFindHit()) Log("not found on this game version: hit stop. Hit stop does nothing, the other sliders work");
    InterlockedExchange(&g_hm_places, ok ? 1 : -1);
    return 0;
}

// The first instructions of each place (they use no address, so they run anywhere) make room for the jump. The turn step keeps rbx elsewhere.
static int HmHookAt(uint8_t* site, void* hook, void** orig, const char* what, const char* sliders) {
    const uint8_t head[HM_HEAD] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, site == g_hm_turnSite ? 0x18 : 0x08};
    static const uint8_t hitHead[HM_HIT_HEAD] = {0x48, 0x89, 0x5C, 0x24, 0x08};
    const int hit = site == g_hm_hitSite; const uint8_t* const stock = hit ? hitHead : head; const unsigned n = hit ? HM_HIT_HEAD : HM_HEAD;
    if (g_mt_core->hook_claim && !g_mt_core->hook_claim((uintptr_t)site, n, HM_MOD)) { Log("another mod owns the %s: not changed. %s: no effect, the other sliders work", what, sliders); return 0; }
    uint8_t* const stub = HcNearPage(site, 0x1000);
    if (!stub) { Log("no memory near the game's code: %s not changed. %s: no effect, the other sliders work", what, sliders); return 0; }
    const uint64_t to = (uint64_t)(uintptr_t)hook;
    static const uint8_t self[3] = {0x48, 0x89, 0xDA};  // mov rdx, rbx: HmWhose. The game's function takes one argument, rdx is free
    uint8_t* s = stub;
    if (site == g_hm_rateSite) { memcpy(s, self, sizeof self); s += sizeof self; }
    s[0] = 0xFF; s[1] = 0x25; memset(s + 2, 0, 4); memcpy(s + 6, &to, 8);  // jmp [rip+0]
    HookChainCtx ctx = {site, stub + 32, n, orig};
    int chained = 0; uintptr_t prev = 0;
    const int rc = HcChainHead(site, stock, n, (uintptr_t)stub, HookChainBack, &ctx, &chained, &prev);
    if (rc != HC_OK) {
        Log("the %s could not be hooked (%d): not changed. %s: no effect, the other sliders work", what, rc, sliders);
        PSkip_Off(HM_MOD, what, HM_MOD);
        return 0;  // the page stays: nobody runs it, and another thread may just have looked at it
    }
    Log("%s hooked%s", what, chained ? " (behind another mod's hook)" : "");
    return 1;
}

static int HmHook(void) { return HmHookAt(g_hm_site, (void*)HmGravityHook, (void**)&g_hm_orig, "gravity step", "Fall weight, Top fall speed"); }
static int HmHookRate(void) { return HmHookAt(g_hm_rateSite, (void*)HmRateHook, (void**)&g_hm_rateOrig, "play speed", "Jump rise speed, Jump fall speed, Animation speed"); }
static int HmHookTurn(void) { return HmHookAt(g_hm_turnSite, (void*)HmTurnHook, (void**)&g_hm_turnOrig, "turn step", "Turn speed, Turn speed in attacks"); }
static int HmHookHit(void) { return HmHookAt(g_hm_hitSite, (void*)HmHitHook, (void**)&g_hm_hitOrig, "hit stop", "Hit stop"); }

static void HmLoadIni(void) {
    const int f = HmClamp((int)GetPrivateProfileIntA(HM_MOD, "FallWeight", 0, g_hm_ini), HM_FALL_MAX);
    const int t = HmClamp((int)GetPrivateProfileIntA(HM_MOD, "TopFallSpeed", 0, g_hm_ini), HM_TOP_MAX);
    const int r = HmClamp((int)GetPrivateProfileIntA(HM_MOD, "JumpRise", 0, g_hm_ini), HM_JUMP_MAX);
    const int d = HmClamp((int)GetPrivateProfileIntA(HM_MOD, "JumpFall", 0, g_hm_ini), HM_JUMP_MAX);
    const int a = HmAnimClamp((int)GetPrivateProfileIntA(HM_MOD, "AnimationSpeed", 100, g_hm_ini));
    const int u = HmClamp((int)GetPrivateProfileIntA(HM_MOD, "TurnSpeed", 0, g_hm_ini), HM_TURN_MAX);
    const int k = HmClamp((int)GetPrivateProfileIntA(HM_MOD, "AttackTurnSpeed", 0, g_hm_ini), HM_ATTACK_TURN_MAX);
    const int h = HmClamp((int)GetPrivateProfileIntA(HM_MOD, "HitStop", 100, g_hm_ini), HM_STOP_MAX);
    static int said;
    if (said && a == g_hm_anim && u == g_hm_turn && k == g_hm_attack && h == g_hm_stop && f == g_hm_fall && t == g_hm_top && r == g_hm_rise && d == g_hm_drop) return;
    said = 1;
    InterlockedExchange(&g_hm_fall, f); InterlockedExchange(&g_hm_top, t); InterlockedExchange(&g_hm_rise, r); InterlockedExchange(&g_hm_drop, d); InterlockedExchange(&g_hm_anim, a); InterlockedExchange(&g_hm_turn, u); InterlockedExchange(&g_hm_attack, k); InterlockedExchange(&g_hm_stop, h);
    Log("settings: Jump rise speed +%d %%, Jump fall speed +%d %%, Fall weight +%d %%, Top fall speed +%d %%, Animation speed %d %%, Turn speed +%d %%, Turn speed in attacks +%d %%, Hit stop %d %%", r, d, f, t, a, u, k, h);
}
// The menu and Mod Forge write the ini: it is read when its time changed. The time is taken first, so a write in between is seen next time.
static void HmIniTick(void) {
    static int read; static FILETIME seen;
    WIN32_FILE_ATTRIBUTE_DATA a; FILETIME w = {0, 0};
    if (GetFileAttributesExA(g_hm_ini, GetFileExInfoStandard, &a)) w = a.ftLastWriteTime;
    if (read && !memcmp(&w, &seen, sizeof w)) return;
    read = 1; seen = w; HmLoadIni();
}
// The game's own gravity and fall limit, read for each character that is loaded. Game thread. 1 = usable (hm_unproven.h U3).
static __attribute__((noinline)) int HmReadValues(void) {
    float g = 0.f, cap = 0.f;
    __try {
        const uint64_t o = *(volatile const uint64_t*)g_hm_table, t = o ? *(volatile uint64_t*)(o + 0x230) : 0;
        if (t) { g = g_hm_lookup(t, HM_P_GRAVITY); cap = g_hm_lookup(t, HM_P_LIMIT); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g = cap = 0.f; }
    const int ok = HmValuesOk(g, cap);
    Log("the game's gravity %.5f, fall limit %.5f per step%s", g, cap, ok ? "" : ": not as expected, not used");
    g_hm_g = g; g_hm_cap = cap;
    return ok;
}
static void HmSayFall(void) {
    static int lines;
    const LONG n = g_hm_n, leap = g_hm_nLeap, form = g_hm_nForm;
    static LONG seen; static DWORD quiet;
    const LONG all = n + leap + form;
    if (!all) return;
    if (all != seen) { seen = all; quiet = GetTickCount(); return; }
    if (GetTickCount() - quiet < 300) return;  // two steps of one fall are never that far apart
    if (lines < 200) {
        ++lines;
        if (n) Log("fall: %ld steps changed, fastest %.3f, %ld of them past the game's limit %.3f", n, (double)g_hm_low, g_hm_nTop, (double)g_hm_cap);
        else Log("fall left alone: %s", leap ? "a leap at a target" : "transformed");
    }
    seen = 0;
    InterlockedExchange(&g_hm_n, 0); InterlockedExchange(&g_hm_nTop, 0); InterlockedExchange(&g_hm_nLeap, 0); InterlockedExchange(&g_hm_nForm, 0);
}
static void HmSayJump(void) {
    static int lines; static LONG others;
    for (; others < g_hm_otherN; ++others) Log("air action %ld without gravity is not on the jump list: left alone", g_hm_other[others]);
    if (!g_hm_doneFull) return;
    const HmJump* j = &g_hm_done.j;
    if (lines++ < 300) {
        if (j->down) Log("jump %u: up %.1f cm in %.0f ms at +%d %%, down %.1f cm in %.0f ms at +%d %%", j->id, (double)(j->top - j->low), (double)g_hm_done.msUp, j->rise, (double)(j->top - j->bone), (double)g_hm_done.msDown, j->fall);
        else Log("jump %u: up %.1f cm in %.0f ms at +%d %%, the way down was never seen (%d steps)", j->id, (double)(j->top - j->low), (double)g_hm_done.msUp, j->rise, j->steps);
        char early[96] = ""; int at = 0;
        for (int i = 0; i < HM_EARLY && i < j->steps && at < 80; ++i) at += snprintf(early + at, sizeof early - (size_t)at, " %+.1f", (double)(j->early[i] - j->first));
        Log("jump %u: its first heights in cm, from the first one:%.90s", j->id, early);
    }
    InterlockedExchange(&g_hm_doneFull, 0);
}
static void HmSayTurn(void) {
    static int lines[2];  // runs and attacks, so that one cannot use up the other's
    if (!g_hm_tFull) return;
    const HmTurn* t = &g_hm_tDone;
    const float own = HmTurnLimit(t);
    if (lines[t->attack != 0]++ < 60) Log("turn in %s %u: %.0f degrees in %.0f ms, at the fastest %.0f degrees per second (%.0f on average, with the slow end). The game's limit here is %.0f, with the slider at +%d %% %.0f", t->attack ? "attack" : "action", t->id,
        (double)(t->turned * 57.29578f), (double)t->ms, (double)HmTurnPeak(t), (double)HmTurnRate(t), (double)own, t->pct, (double)HmTurnSpeed(own, t->pct));
    InterlockedExchange(&g_hm_tFull, 0);
}
static void HmSayHit(void) {
    static int lines, none;
    if (!none && g_hm_hitNone) { none = 1; Log("a hit by or on the player came through and has no hit stop of its own (length 0), like most hits: nothing to scale"); }
    if (!g_hm_hitFull) return;
    if (lines++ < 200) Log("hit %s the player (attack %u): hit stop at %d %%, attacker %.1f, the one who is hit %.1f of 1/60 s (the game's own; -1 = none). Hits without one so far: %ld", g_hm_hitSaid.mine ? "by" : "on",
        g_hm_hitSaid.id, g_hm_hitSaid.pct, (double)g_hm_hitSaid.a, (double)g_hm_hitSaid.b, g_hm_hitNone);
    InterlockedExchange(&g_hm_hitFull, 0);
}
static void HmTick(void* ctx) {
    (void)ctx;
    static DWORD tIni; static int state = -1, values, online = -1, tries; static uint64_t valuesFor; static DWORD tOnline, tValues;
    const DWORD now = GetTickCount();
    if (now - tIni >= 1000) { tIni = now; HmIniTick(); }
    HmIn in = {(int)g_hm_fall, (int)g_hm_top, (int)g_hm_rise, (int)g_hm_drop, (int)g_hm_anim, g_hm_turn || g_hm_attack, (int)g_hm_stop, (int)g_hm_places, 0, 0, 0, 0, 0, 0, 0};
    const int air = in.fall || in.top || in.rise || in.drop, speed = in.anim != 100, stop = in.stop != 100;  // the jump sliders need the gravity step only for the log
    const int turns = g_hm_turn || (g_hm_attack && g_hm_attackOk);
    if ((air || speed || in.turn || stop) && in.places == 1) {
        if (air && !g_hm_hooked && !g_hm_refused) { g_hm_hooked = HmHook(); g_hm_refused = !g_hm_hooked; }
        if ((in.rise || in.drop || speed) && !g_hm_rateHooked && !g_hm_rateRefused) { g_hm_rateHooked = HmHookRate(); g_hm_rateRefused = !g_hm_rateHooked; }
        if (turns && g_hm_turnSite && !g_hm_turnHooked && !g_hm_turnRefused) { g_hm_turnHooked = HmHookTurn(); g_hm_turnRefused = !g_hm_turnHooked; }
        if (stop && g_hm_hitSite && !g_hm_hitHooked && !g_hm_hitRefused) { g_hm_hitHooked = HmHookHit(); g_hm_hitRefused = !g_hm_hitHooked; }
        in.hits = g_hm_hitHooked ? 1 : -g_hm_hitRefused;
        in.gravity = g_hm_hooked ? 1 : -g_hm_refused; in.rate = g_hm_rateHooked ? 1 : -g_hm_rateRefused;
        in.turns = !turns ? 0 : g_hm_turnHooked ? 1 : -g_hm_turnRefused;
        const uint64_t me = PlayerChar();
        in.player = me != 0;
        if (me != g_hm_player) { InterlockedExchange(&g_hm_act, 0); g_hm_player = me; online = -1; tOnline = 0; tries = 0; }
        if (me && (!tOnline || now - tOnline >= 250)) { tOnline = now | 1; online = N3OnlineRead(); }
        in.online = online;
        if (me && air && g_hm_hooked && (valuesFor != me || (!values && tries < 5 && now - tValues >= 2000))) { valuesFor = me; tValues = now; ++tries; values = HmReadValues(); }
        in.values = values;
        InterlockedExchange(&g_hm_fallOk, values);
    }
    const int s = HmState(&in);
    InterlockedExchange(&g_hm_act, s == HM_ON);
    if (s != state) { static int lines; state = s; if (lines++ < 200) Log("%s", HmStateText(s)); }
    HmSayFall();
    HmSayJump();
    HmSayTurn();
    HmSayHit();
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, HM_MOD, Log);
    OwnIniPath((const void*)&HmTick, "Nioh3HeavierMovement.ini", g_hm_ini);
#if HM_UNPROVEN
    Log("test version: not every slider has been measured in the game yet (hm_unproven.h)");
#endif
    if (!MtStart(api, HM_MOD, 420, HmTick, 1)) return 7;
    HANDLE t = CreateThread(0, 0, HmWorker, 0, 0, 0);
    if (t) CloseHandle(t); else { Log("could not start (thread, error %lu): the mod does nothing", GetLastError()); InterlockedExchange(&g_hm_places, -1); }
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        g_gr_mod = HM_MOD;
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
