// Nioh3SoftLock.dll - Soft Lock: without lock-on, an attack goes to the enemy the stick points at, the way Ninja Gaiden 1 to 3 do it.
//
//   Aim          (the mod itself) every quick and strong attack and martial art turns to its target: the enemy the stick points at, with the stick let go or held as it was the one the
//                string is on, else the closest. Nobody there, or a wall between = the game's own.
//   Forward      "forward + button" is toward that enemy, as it is while locked on.
//   NoHitLock    the game's own option "lock on after a hit" does nothing while the mod acts, else only the first hit of a fight would be aimed here. The lock-on button works.
//   Reach        somebody just out of reach: he is carried up to that many cm toward him while the swing winds up. Walls stop him, and there must be ground.
// Guardian Spirit skills, items, talismans and ninjutsu are aimed but not carried (Reach). Neither is a martial art with a way of its own, nor Severing Spin, which stays on the spot.
// Leaps and dashes of martial arts, and the flight of what he throws and casts, go to the target exactly as with the real lock-on, also from the air down to the ground: the lock is lent for the length of those calls of the game.
// The answer to a parry (Haze II) stays on the enemy until the blow and is brought to him.
// Enemies in the air: a weapon goes to them up to 4.5 m over his head and Reach brings him under them; what he throws or casts goes to them up to 9 m, also to somebody on a ledge.
// Left alone: everything while he is locked on, dodges, guard, bow, rifle and cannon (aimed with the camera), finishing moves and grapples, the
// camera, enemies and other players, online and co-op.
//
// How: the game turns attacks toward the stick by itself. For the length of its own calls the stick's direction is the target's, then it is what it was
// (sl_sites.h). Nothing is written that stays, so off is the game's own at once. All rules: sl_calc.h.
//
// Threads: a worker finds the places once the game's code is unpacked and ends. The Core tick (game thread, every frame) reads the ini, decides if the mod may
// act and lists the enemies near him. The hooks run in the game's character step, one character at a time, and act only for the player.
// No other mod is needed. In the menu it is one switch on the Mods page (user 2026-12-29 22:34: no page of its own, no sliders). The four after Aim are fine tuning in its own Nioh3SoftLock.ini next to the DLL.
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
#define N3_LOG_NAME "Nioh3SoftLock"
#include "../common/mod_base.h"
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../common/scene_read.h"
#include "../common/own_ini.h"
#include "../common/mod_tick.h"
#include "../shared/pattern_skip.h"
#include "../shared/start_line.h"
#include "../shared/n3abort.h"
#include "sl_calc.h"
#include "sl_sites.h"

#define SL_MOD "SoftLock"
typedef void (*SlStepFn)(uint64_t ctrl, uint64_t body);
typedef uint8_t (*SlPressFn)(uint64_t ctrl, uint64_t key);
typedef uint8_t (*SlStateFn)(uint64_t ctrl, uint32_t n);
typedef void (*SlFwdFn)(uint64_t pad);
typedef uint64_t (*SlRayFn)(uint64_t world, const float* a, const float* b, float* hit, float* nrm, uint64_t mask, uint8_t one, uint64_t z);

// found by the worker, written before g_sl_places
static uint64_t* g_sl_table;             // the controller's function table
static uint8_t* g_sl_fwdSite;            // 0 = not found: only Forward is off
static uint8_t (*g_sl_isLocked)(uint64_t lock);  // the game's own: is somebody locked on, and is he still there
static SlRayFn g_sl_ray; static const uint64_t* g_sl_world;
static uint32_t g_sl_noLock;             // character + this = 1: cannot be locked on to. 0 = not known
static int g_sl_once;                    // body+170 is as expected
static volatile LONG g_sl_places;        // 0 searching, 1 found, -1 not found
static SlStepFn g_sl_turnOrig, g_sl_startOrig;
static SlPressFn g_sl_pressOrig;
static SlFwdFn g_sl_fwdOrig;
typedef uint64_t (*SlLentFn)(uint64_t a, uint64_t b, uint64_t c, uint64_t d);
static uint8_t *g_sl_eventSite, *g_sl_aimSite; static SlLentFn g_sl_eventOrig, g_sl_aimOrig;   // 0 = not found: distance moves and throws go as without lock-on
static volatile LONG g_sl_lent;          // how often the game was told for the length of one call that he is locked on
static uint8_t* g_sl_hitSite;            // the call before the game locks on to the one he has just hit. 0 = not found: only NoHitLock is off
static uint8_t (*g_sl_mayOrig)(void);
typedef uint64_t (*SlShotFn)(uint64_t shot, uint32_t kind);
static uint8_t* g_sl_shotSite; static SlShotFn g_sl_shotOrig; static uint64_t (*g_sl_shotOwner)(uint64_t shot); static uint32_t g_sl_shotFlag;   // 0 = not found: what he throws leaves as without lock-on
static volatile LONG g_sl_shots;         // how many were given the target
static int g_sl_hook;                    // tick only: 0 not yet, 1 in, -1 refused
static char g_sl_ini[MAX_PATH];
// what the hooks go by; written by the tick only
static volatile LONG g_sl_forward = 1, g_sl_pull = 140, g_sl_range = 700, g_sl_noHit = 1, g_sl_turn = 2;
static volatile LONG g_sl_act;           // 1 = act on g_sl_player
static volatile uint64_t g_sl_player;
static struct { SlFoe f[SL_FOES]; int n; } g_sl_list[2];
static volatile LONG g_sl_now;           // which of the two is whole

static SlCfg SlCfgNow(void) { const SlCfg c = {(float)g_sl_range, (float)g_sl_pull, (int)g_sl_turn, 0, 0, 0, 0}; return c; }

// ---- the swing going on. Only the hooks use it.
static struct { uint64_t rec, row; unsigned id; int step, own; float t, from; uint64_t c; uint32_t cid; float pulled; int ground, art, ans, turns; } g_sl;   // art: it belongs to a skill; ans: the answer to a parry; turns: he is turned fast
static uint64_t g_sl_skip;               // the action that began while he was locked on or leaping: what is left of it is no new swing
static uint64_t g_sl_mem; static uint32_t g_sl_memId;   // who the string is on. A swing that finds nobody does not forget him (2026-12-28 22:50:42: a mage 1 m away was lost with the stick 54 degrees beside him)
static struct { uint64_t c, hp; uint32_t id; } g_sl_hp[SL_FOES]; static int g_sl_nhp;   // their health when the swing began, for the log: did it hit?
static LONGLONG g_sl_last;               // when the last attack step was: a string is over SL_STRING_MS after it
static float g_sl_ref = 7.f;             // where the stick pointed when he chose the one he is on. 7 = let go
// the last finished swing, for the log: the hook fills it while 0 and sets 1, the tick says it and sets 0
static struct { unsigned id; int own, n, near_; uint32_t cid, from; int why, up; float d0, off0, d1, off1, pulled, stick, own0, t, since, fromD, fromOff; int steps, bits, hit, others; } g_sl_say, g_sl_done;  // from: who the string was on before, if that was somebody else who still lives
static volatile LONG g_sl_doneFull, g_sl_locked, g_sl_nFwd, g_sl_nPress, g_sl_lost, g_sl_auto, g_sl_kept;
static LONGLONG SlNow(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static float SlMs(LONGLONG d) { static LARGE_INTEGER f; if (!f.QuadPart) QueryPerformanceFrequency(&f); return (float)((double)d * 1000.0 / (double)f.QuadPart); }

// ---- small reads; the callers hold the exception guard
#define SL_Q(a) (*(volatile uint64_t*)(uintptr_t)(a))
#define SL_D(a) (*(volatile uint32_t*)(uintptr_t)(a))
#define SL_F(a) (*(volatile float*)(uintptr_t)(a))
static uint64_t SlInput(uint64_t ctrl) { const uint64_t a = SL_Q(ctrl + 0x18); return a ? a : SL_Q(ctrl + 0x10); }
static uint64_t SlBody(uint64_t ctrl) { const uint64_t a = SL_Q(ctrl + 0xA0); return a ? a : SL_Q(ctrl + 0x20); }
static uint64_t SlRow(uint64_t ctrl, uint64_t* rec) { *rec = SL_Q(ctrl + 0xE8); return *rec ? SL_Q(*rec + 0x20) : 0; }
static volatile uint64_t g_sl_lentTo;   // the lock is lent right now: what stands there is ours, he is not locked on
static int SlLocked(uint64_t ctrl) { const uint64_t o = SL_Q(ctrl + 8); return o && !(g_sl_lentTo && SL_Q(o + 0x38) == g_sl_lentTo) && SL_Q(o + 0x38) != 0xF && g_sl_isLocked(o); }  // the handle of a dead one stays there: the game looks it up
static int SlMine(uint64_t ctrl) { const uint64_t me = g_sl_player; return g_sl_act && me && SL_Q(ctrl + 0xE0) == me && MtModOn(); }
static void SlMe(uint64_t ctrl, float me[3]) { const uint64_t c = SL_Q(ctrl + 0xE0); me[0] = SL_F(c + 0x110); me[1] = SL_F(c + 0x114); me[2] = SL_F(c + 0x118); }
static float SlFace(uint64_t ctrl) { return SL_F(SlBody(ctrl) + 0xA4) + SL_F(ctrl + 0x310); }

// Where the target is now, not where it was when the frame began. 0 = he is not on the list of living enemies any more.
static int SlLive(uint64_t c, uint32_t id, SlFoe* o) {
    const LONG w = g_sl_now;
    const int i = SlHas(g_sl_list[w].f, g_sl_list[w].n, c, id);
    if (i < 0 || SL_D(c + 4) != id) return 0;
    o->wall = g_sl_list[w].f[i].wall; o->air = g_sl_list[w].f[i].air; o->c = c; o->id = id; o->x = SL_F(c + 0x110); o->y = SL_F(c + 0x114); o->z = SL_F(c + 0x118);
    return 1;
}
static int SlChoose(uint64_t ctrl, const float me[3], float stick, uint64_t keep, uint32_t keepId, int hold, int still, SlFoe* o) {
    SlCfg cfg = SlCfgNow(); cfg.hold = hold != 0; cfg.blade = hold == 2; cfg.cast = hold == 1; cfg.still = still; const LONG w = g_sl_now;
    const int i = SlPick(g_sl_list[w].f, g_sl_list[w].n, me, SlFace(ctrl), stick, keep, keepId, &cfg);
    return i >= 0 && SlLive(g_sl_list[w].f[i].c, g_sl_list[w].f[i].id, o);
}

// ---- ground under the way he is carried: the game's own line test, straight down in front of him. Not found = he is not carried at all.
static int SlGroundAt(float x, float y, float z) {
    _Alignas(16) float a[4] = {x, y + 80.f, z, 0.f}, b[4] = {x, y - 70.f, z, 0.f}, h[4] = {0}, n[4] = {0};
    const uint64_t w = *g_sl_world;
    return w && g_sl_ray(w, a, b, h, n, 0x4013, 1, 0) && n[1] > .7f && fabsf(h[1] - y) < 45.f;
}
static __attribute__((noinline)) int SlGround(const float me[3], float dir, float way) {
    if (!g_sl_ray) return 0;
    __try {
        for (float s = 40.f; s < way + 60.f; s += 40.f) if (!SlGroundAt(me[0] + sinf(dir) * s, me[1], me[2] + cosf(dir) * s)) return 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_sl_ray = 0; Log("the line test faulted: Reach does nothing and walls are not seen from now on"); return 0; }
}

static __attribute__((noinline)) void SlHpSnap(void) {
    const LONG w = g_sl_now; g_sl_nhp = 0;
    __try { for (int i = 0; i < g_sl_list[w].n && i < SL_FOES; ++i) { const SlFoe* const f = &g_sl_list[w].f[i]; const uint64_t h = SL_Q(f->c + 0x3A0); g_sl_hp[i].c = f->c; g_sl_hp[i].id = f->id; g_sl_hp[i].hp = h ? SL_Q(h + 0x58) : 0; g_sl_nhp = i + 1; } } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static __attribute__((noinline)) void SlHpLook(void) {   // whoever lost health since then
    for (int i = 0; i < g_sl_nhp; ++i) __try {
        const uint64_t c = g_sl_hp[i].c, h = SL_D(c + 4) == g_sl_hp[i].id ? SL_Q(c + 0x3A0) : 0;
        if (h && SL_Q(h + 0x58) < g_sl_hp[i].hp) { if (g_sl_hp[i].id == g_sl_say.cid) g_sl_say.hit = 1; else ++g_sl_say.others; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_sl_nhp = 0;
}
static void SlSwingOver(void) {
    if (!g_sl_say.id || g_sl_doneFull) return;
    SlHpLook();
    g_sl_say.pulled = g_sl.pulled; g_sl_say.steps = g_sl.step; g_sl_say.t = g_sl.t;
    g_sl_done = g_sl_say; g_sl_say.id = 0;
    InterlockedExchange(&g_sl_doneFull, 1);
}
// A new attack begins: whom does it go to?
static void SlSwing(uint64_t ctrl, uint64_t rec, uint64_t row, int button) {
    const LONGLONG t = SlNow();
    const float since = g_sl_last ? SlMs(t - g_sl_last) : 1e9f;
    const int own = SlOwn(button, since) && row != g_sl_skip;
    const uint64_t was = since < SL_STRING_MS ? g_sl_mem : 0; const uint32_t wasId = g_sl_memId;
    float me[3]; SlFoe f; SlMe(ctrl, me);
    const float stick = SL_F(SlInput(ctrl) + 0x18);
    SlSwingOver();
    memset(&g_sl, 0, sizeof g_sl);
    g_sl_last = t; g_sl.rec = rec; g_sl.row = row; g_sl.id = *(volatile uint16_t*)(row + 0xC); g_sl.own = own;
    { const unsigned skill = *(volatile uint16_t*)(row + 0xDC); const uint64_t fl = SL_Q(row); g_sl.art = skill != SL_NOSKILL && g_sl.id >= 0x6000 && g_sl.id < 0x6D00; g_sl.ans = g_sl.art && SlAnswer(skill);
      g_sl.turns = own || (g_sl.art && SlAimed(fl, g_sl.id, *(volatile uint16_t*)(row + 0x20), skill)) || g_sl.ans; }   // the second part of a martial art faces him anew: the first may have carried him past (Heaven Flash), and the game does not turn him in it
    // a part that follows by itself stays on the one the swing went to, whatever the stick does meanwhile
    const int have = !own && was && SlLive(was, wasId, &f) ? 1 : SlChoose(ctrl, me, stick, was, wasId, SlKind(g_sl.id), SlStill(g_sl_ref, stick, since), &f);
    if (have) { g_sl.c = g_sl_mem = f.c; g_sl.cid = g_sl_memId = f.id; if (f.c != was || f.id != wasId) g_sl_ref = stick; }
    memset(&g_sl_say, 0, sizeof g_sl_say); SlHpSnap();
    g_sl_say.id = g_sl.id; g_sl_say.own = own; g_sl_say.cid = g_sl.cid; g_sl_say.stick = stick; g_sl_say.near_ = g_sl_list[g_sl_now].n; g_sl_say.since = since;
    { SlFoe o; if (was && (!have || f.c != was || f.id != wasId) && SlLive(was, wasId, &o)) { g_sl_say.from = wasId; g_sl_say.fromD = SlDist(&o, me); g_sl_say.fromOff = SlOff(SlPushed(stick) ? stick : SlFace(ctrl), SlDir(&o, me)) * SL_DEG; } }  // for the log: why not him
    if (!have) {  // for the log: who was there, and how far beside the stick
        const LONG w = g_sl_now; int at = -1; for (int i = 0; i < g_sl_list[w].n; ++i) if (at < 0 || SlDist(&g_sl_list[w].f[i], me) < SlDist(&g_sl_list[w].f[at], me)) at = i;
        if (at >= 0) { const SlFoe* const o = &g_sl_list[w].f[at]; g_sl_say.d0 = SlDist(o, me); g_sl_say.off0 = SlOff(SlPushed(stick) ? stick : SlFace(ctrl), SlDir(o, me)) * SL_DEG; g_sl_say.up = (int)(o->y - me[1]); { SlCfg lim = SlCfgNow(); lim.cast = SlKind(g_sl.id) == 1; g_sl_say.why = o->wall ? 1 : SlTooHigh(o, me, &lim) ? 2 : 0; } }
    }
    if (have) { g_sl_say.d0 = SlDist(&f, me); g_sl_say.off0 = SlOff(SlFace(ctrl), SlDir(&f, me)) * SL_DEG; }
}

// ---- the lock is lent. Some of the game's own steps go by the enemy he is locked on to and by nothing else: where a leap or a dash of a martial art ends, where a thrown or cast thing flies (up, down), whom a move faces at its start.
// For the length of such a call the lock-on object names the soft lock's target, so they do exactly what they do with the real lock-on (user 2027-01-01: "Tracking to ground from air does work with ranged jutsu in hardlock so fix this").
// Camera, marks and the next input never see it: it is put back right after. The place holds the first 8 bytes of a character (what he is, his handle) and his number at +18: read in the function that looks him up.
typedef struct { volatile uint64_t* at; volatile uint32_t* no; uint64_t was, mine, outer; uint32_t nWas; } SlLent;
static __attribute__((noinline)) void SlLend(uint64_t ctrl, int fresh, SlLent* l) {   // fresh: the swing is beginning right now
    memset(l, 0, sizeof *l);
    __try {
        if (!SlMine(ctrl) || !g_sl.c || SlLocked(ctrl) || (!fresh && SlMs(SlNow() - g_sl_last) > SL_SHOT_MS)) return;
        uint64_t rec; const uint64_t row = SlRow(ctrl, &rec); const unsigned act = row ? *(volatile uint16_t*)(row + 0xC) : 0; SlFoe f; float me[3];
        if (!row || SlGun(act) || (act >= 0x1600 && act < 0x1A00) || !SlLive(g_sl.c, g_sl.cid, &f) || f.wall) return;
        SlMe(ctrl, me); if (SlDist(&f, me) > (float)g_sl_range * 1.35f) return;
        const uint64_t o = SL_Q(ctrl + 8), key = SL_Q(f.c); if (!o || (key & 0xF) || (uint32_t)(key >> 32) != f.id) return;
        l->no = (volatile uint32_t*)(uintptr_t)(o + 0x40); l->nWas = *l->no; volatile uint64_t* const at = (volatile uint64_t*)(uintptr_t)(o + 0x38); l->was = *at; l->mine = key;
        const uint32_t no = SL_D(f.c + 0x18); l->at = at; *l->no = no; *at = key;
        if (!g_sl_isLocked(o)) { *at = l->was; *l->no = l->nWas; l->at = 0; return; }   // the game does not know him by that: nothing changed
        l->outer = g_sl_lentTo; g_sl_lentTo = key; InterlockedIncrement(&g_sl_lent);
    } __except (EXCEPTION_EXECUTE_HANDLER) { __try { if (l->at && *l->at == l->mine) { *l->at = l->was; *l->no = l->nWas; } } __except (EXCEPTION_EXECUTE_HANDLER) {} l->at = 0; }
}
static __attribute__((noinline)) void SlTakeBack(const SlLent* l) { __try { if (!l->at) return; g_sl_lentTo = l->outer; if (*l->at == l->mine) { *l->no = l->nWas; *l->at = l->was; } } __except (EXCEPTION_EXECUTE_HANDLER) {} }
static uint64_t SlEventHook(uint64_t ctrl, uint64_t ev, uint64_t c, uint64_t d) { SlLent l; SlLend(ctrl, 0, &l); const uint64_t r = g_sl_eventOrig(ctrl, ev, c, d); SlTakeBack(&l); return r; }
static uint64_t SlAimHook(uint64_t ctrl, uint64_t shot, uint64_t c, uint64_t d) { SlLent l; SlLend(ctrl, 0, &l); const uint64_t r = g_sl_aimOrig(ctrl, shot, c, d); SlTakeBack(&l); return r; }

// ---- the start of a move
typedef struct { volatile float* stick; float was, mine; volatile uint64_t* quiet; uint64_t qWas, qMine; } SlHeld;
static __attribute__((noinline)) int SlStartBegin(uint64_t ctrl, SlHeld* h) {
    memset(h, 0, sizeof *h);
    __try {
        if (!SlMine(ctrl)) return 0;
        uint64_t rec; const uint64_t row = SlRow(ctrl, &rec), in = SlInput(ctrl);
        if (!row || !in || !SlBody(ctrl)) return 0;
        const uint64_t flags = SL_Q(row);
        if (!SlAttack(flags, *(volatile uint16_t*)(row + 0xC))) return 0;
        if (SlLocked(ctrl)) { InterlockedIncrement(&g_sl_locked); g_sl.c = 0; g_sl.rec = 0; g_sl_skip = row; return 0; }
        g_sl_skip = 0;
        const uint64_t key = SL_Q(ctrl + 0x260); uint16_t id[3] = {0xFFFF, 0xFFFF, 0xFFFF};
        if (key) for (int i = 0; i < 3; ++i) id[i] = *(volatile uint16_t*)(key + 0x10 + (uint64_t)i * 2);
        SlSwing(ctrl, rec, row, SlByButton(id));
        SlFoe f; float me[3]; SlMe(ctrl, me);
        if (!g_sl.c || !SlLive(g_sl.c, g_sl.cid, &f)) return 0;
        h->stick = (volatile float*)(uintptr_t)(in + 0x18); h->was = *h->stick; h->mine = SlDir(&f, me);
        if (SlPushed(h->was)) *h->stick = h->mine; else h->stick = 0;
        const uint64_t o = SL_Q(ctrl + 8);
        h->quiet = (volatile uint64_t*)(uintptr_t)(o + 0x48); h->qWas = *h->quiet; h->qMine = f.c;
        if (h->qWas) *h->quiet = h->qMine; else h->quiet = 0;  // nobody hit yet: the game keeps a list of who points at whom, so an empty place stays empty
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) void SlPutBack(const SlHeld* h) {
    __try {
        if (h->stick && *h->stick == h->mine) *h->stick = h->was;  // unless the game has just set another one
        if (h->quiet && *h->quiet == h->qMine) *h->quiet = h->qWas;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void SlStartHook(uint64_t ctrl, uint64_t body) {
    SlHeld h;
    const int mine = SlStartBegin(ctrl, &h); SlLent l; memset(&l, 0, sizeof l); if (mine && g_sl.art) SlLend(ctrl, 1, &l);
    g_sl_startOrig(ctrl, body);
    SlTakeBack(&l); if (mine) SlPutBack(&h);
}

// ---- the turn step
typedef struct { SlHeld h; volatile float* speed; volatile uint64_t* mark; float sWas, sMine; int on, air, leap; float dir, me[3], dist, high; } SlTurning;
static __attribute__((noinline)) int SlTurnBegin(uint64_t ctrl, uint64_t body, SlTurning* t) {
    memset(t, 0, sizeof *t);
    __try {
        if (!SlMine(ctrl)) return 0;
        uint64_t rec; const uint64_t row = SlRow(ctrl, &rec), in = SlInput(ctrl);
        const int hits = row && in && body && SlAttack(SL_Q(row), *(volatile uint16_t*)(row + 0xC)), locked = hits && SlLocked(ctrl);
        const int leap = (SL_Q(ctrl + 0x1060) & SL_LEAP_BITS) != 0;
        if (hits && !locked && leap && rec == g_sl.rec && row == g_sl.row) { g_sl_last = SlNow(); g_sl.t += SL_F(ctrl + 0x40); ++g_sl.step; g_sl.own = g_sl.turns = 0; t->leap = 1; return 0; }   // a leap at his target goes its own way, to the lent lock
        if (!hits || locked || leap) {
            if (locked && g_sl.rec == rec && g_sl.row == row) { InterlockedIncrement(&g_sl_auto); g_sl_say.bits |= 4; }  // the game's option "auto lock-on after a hit", nearly always
            if (g_sl.rec) { SlSwingOver(); g_sl.rec = 0; }
            g_sl_skip = hits ? row : 0;
            return 0;
        }
        if (rec != g_sl.rec || row != g_sl.row) SlSwing(ctrl, rec, row, 0);  // begun without the start of a move
        g_sl_last = SlNow();
        const SlCfg cfg = SlCfgNow();
        SlFoe f; SlMe(ctrl, t->me);
        volatile float* const st = (volatile float*)(uintptr_t)(in + 0x18);
        const float stick = *st, dt = SL_F(ctrl + 0x40);
        // a flick that comes a moment after the button still counts
        if (g_sl.own && (g_sl.t < (float)cfg.turn || g_sl.t < SL_FLICK) && SlPushed(stick) && SlChoose(ctrl, t->me, stick, g_sl_mem, g_sl_memId, SlKind(g_sl.id), SlStill(g_sl_ref, stick, 0.f), &f) && f.c != g_sl.c) {
            g_sl_ref = stick; g_sl.c = g_sl_mem = f.c; g_sl.cid = g_sl_memId = f.id; g_sl.from = g_sl.t; g_sl_say.cid = f.id; g_sl_say.bits |= 1;  // the fast turn begins again
        }
        if (!g_sl.c) { ++g_sl.step; g_sl.t += dt; return 0; }
        if (!SlLive(g_sl.c, g_sl.cid, &f)) { g_sl.c = 0; InterlockedIncrement(&g_sl_lost); ++g_sl.step; g_sl.t += dt; return 0; }
        t->dir = SlDir(&f, t->me); t->dist = SlDist(&f, t->me); t->high = f.y - t->me[1]; t->air = f.air; if (f.air) g_sl_say.bits |= 16;
        t->h.stick = st; t->h.was = stick; t->h.mine = t->dir; *st = t->dir;
        volatile float* const sp = (volatile float*)(uintptr_t)(body + 0x138);
        t->sWas = *sp;
        if (!g_sl.step) g_sl_say.own0 = t->sWas;
        const int aimed = g_sl.turns && cfg.turn > 0 && SlAimed(SL_Q(row), g_sl.id, *(volatile uint16_t*)(row + 0x20), *(volatile uint16_t*)(row + 0xDC)), late = g_sl.ans && cfg.turn > 0 && g_sl.t >= (float)cfg.turn, turn = late ? SL_ANSWER_FRAMES : SlFrames(cfg.turn, g_sl.t - g_sl.from);
        if (g_sl.turns && t->sWas >= 0.f && t->sWas < 3.2f) {
            t->sMine = SlTurn(t->sWas, SlOff(SlFace(ctrl), t->dir), late && g_sl.t < (float)turn ? (float)turn - dt : g_sl.t - g_sl.from, turn, dt);   // late: on him in every step until the blow
            if (t->sMine != t->sWas) { *sp = t->sMine; t->speed = sp; }
        }
        if (aimed) g_sl_say.bits |= 8;
        if (SlCast(SL_Q(row), g_sl.id) || (aimed && g_sl.t - g_sl.from < (float)turn)) { InterlockedAnd64((volatile LONG64*)(uintptr_t)row, ~(LONG64)SL_NOTURN_BIT); t->mark = (volatile uint64_t*)(uintptr_t)row; }  // back again right after the call
        t->on = 1;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { t->mark = 0; if (t->speed) *t->speed = t->sWas; if (t->h.stick) SlPutBack(&t->h); return 0; }
}
static __attribute__((noinline)) void SlTurnEnd(uint64_t ctrl, uint64_t body, SlTurning* t) {
    SlPutBack(&t->h);
    __try {
        if (t->mark) InterlockedOr64((volatile LONG64*)t->mark, (LONG64)SL_NOTURN_BIT);
        if (t->speed && *t->speed == t->sMine) *t->speed = t->sWas;
        const float off = SlOff(SlFace(ctrl), t->dir), dt = SL_F(ctrl + 0x40);
        const SlCfg cfg = SlCfgNow();
        const float ran = g_sl.t;
        ++g_sl.step; g_sl.t += dt;
        g_sl_say.d1 = t->dist; g_sl_say.up = (int)t->high; g_sl_say.off1 = off * SL_DEG;
        if (g_sl.turns && g_sl_once && cfg.pull > 0.f && !SlStays(g_sl.id) && (g_sl.ans || (g_sl.own && !SlOwnWay(SL_Q(g_sl.row))))) {
            const float way = g_sl.ans ? SlAnswerWay(t->dist, t->high, off, g_sl.pulled, ran, dt) : SlPull(t->dist, t->high, t->air, off, g_sl.pulled, ran, dt, &cfg);
            if (way > 0.f && !((SlStateFn)(uintptr_t)g_sl_table[SL_SLOT_STATE / 8])(ctrl, 2)) {
                if (!g_sl.ground) g_sl.ground = SlGround(t->me, t->dir, g_sl.ans ? t->dist - SL_REACH + 25.f : cfg.pull) ? 1 : -1;
                if (g_sl.ground > 0) { SL_F(body + 0x170) += sinf(t->dir) * way; SL_F(body + 0x178) += cosf(t->dir) * way; g_sl.pulled += way; }
                else g_sl_say.bits |= 2;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void SlTurnHook(uint64_t ctrl, uint64_t body) {
    SlTurning t;
    const int mine = SlTurnBegin(ctrl, body, &t);
    g_sl_turnOrig(ctrl, body);
    if (mine) SlTurnEnd(ctrl, body, &t);
}

// ---- "is this input there"
static __attribute__((noinline)) volatile float* SlPressBegin(uint64_t ctrl, uint64_t key, float* was, float* mine) {
    __try {
        uint16_t id[3];
        for (int i = 0; i < 3; ++i) id[i] = *(volatile uint16_t*)(key + 0x10 + (uint64_t)i * 2);
        if (!SlAsks(id) || !g_sl_forward || !SlMine(ctrl) || SlLocked(ctrl)) return 0;
        const uint64_t in = SlInput(ctrl), body = SlBody(ctrl); SlFoe f; float me[3];
        if (!in || !body || !SlPushed(SL_F(in + 0x18))) return 0;
        SlMe(ctrl, me);
        if (!SlChoose(ctrl, me, SL_F(in + 0x18), g_sl.c, g_sl.cid, 0, 0, &f)) return 0;
        volatile float* const more = (volatile float*)(uintptr_t)(ctrl + 0x310);
        *was = *more; *mine = SlWrap(SlDir(&f, me) - SL_F(body + 0xA4));
        *more = *mine;
        InterlockedIncrement(&g_sl_nPress);
        return more;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static uint8_t SlPressHook(uint64_t ctrl, uint64_t key) {
    float was = 0.f, mine = 0.f;
    volatile float* const at = SlPressBegin(ctrl, key, &was, &mine);
    const uint8_t r = g_sl_pressOrig(ctrl, key);
    if (at && *at == mine) *at = was;
    return r;
}

// ---- what the input system calls forward, once a frame
static __attribute__((noinline)) void SlFwdAfter(uint64_t pad) {
    __try {
        const uint64_t me = g_sl_player, ai = me ? SL_Q(me + 0x3B0) : 0, ctrl = ai ? SL_Q(ai + 8) : 0;
        if (!g_sl_forward || !ctrl || !SlMine(ctrl) || SlLocked(ctrl) || !*(volatile uint8_t*)(uintptr_t)(pad + 0x61C)) return;
        const uint64_t in = SlInput(ctrl); SlFoe f; float p[3];
        if (!in || !SlBody(ctrl) || !SlPushed(SL_F(in + 0x18))) return;
        SlMe(ctrl, p);
        if (!SlChoose(ctrl, p, SL_F(in + 0x18), g_sl.c, g_sl.cid, 0, 0, &f)) return;
        SL_F(pad + 0x618) = SlDir(&f, p);
        InterlockedIncrement(&g_sl_nFwd);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void SlFwdHook(uint64_t pad) { g_sl_fwdOrig(pad); SlFwdAfter(pad); }

// ---- the game is about to lock on to the one he has just hit, and asks if the camera may: no, while this mod aims for him
static uint8_t SlMayHook(void) {
    if (g_sl_act && g_sl_noHit && MtModOn()) { InterlockedIncrement(&g_sl_kept); return 0; }
    return g_sl_mayOrig();
}

// ---- something he throws or casts is made, and the game asks whom he is locked on to: nobody. It gets the one this throw was aimed at, so it flies as if he were locked on, also up to somebody in the air (user 2026-12-30)
static __attribute__((noinline)) uint64_t SlShotTo(uint64_t shot) {
    __try {
        if (!g_sl_act || !MtModOn() || !g_sl.c || !*(volatile uint8_t*)(uintptr_t)(shot + g_sl_shotFlag) || g_sl_shotOwner(shot) != g_sl_player) return 0;
        const uint64_t ai = SL_Q(g_sl_player + 0x3B0), ctrl = ai ? SL_Q(ai + 8) : 0; uint64_t rec; const uint64_t row = ctrl ? SlRow(ctrl, &rec) : 0;
        if (!row || SlLocked(ctrl) || SlGun(*(volatile uint16_t*)(row + 0xC)) || SlMs(SlNow() - g_sl_last) > SL_SHOT_MS) return 0;
        SlFoe f; if (!SlLive(g_sl.c, g_sl.cid, &f) || f.wall) return 0;
        InterlockedIncrement(&g_sl_shots); return f.c;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static uint64_t SlShotHook(uint64_t shot, uint32_t kind) { const uint64_t r = g_sl_shotOrig(shot, kind); return r || kind != 1 ? r : SlShotTo(shot); }

// ---- finding the places
static uint8_t* SlCallee(const uint8_t* at) { return *at == 0xE8 ? (uint8_t*)HcRel32Dest(at, at) : 0; }
static __attribute__((noinline)) uint64_t* SlTable(uint64_t turn, uint64_t press, uint64_t start, int* n) {
    const IMAGE_NT_HEADERS64* nt = GrNt();
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    uint64_t* hit = 0;
    *n = 0;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const DWORD c = s[i].Characteristics;
        if (c & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_DISCARDABLE) || !(c & IMAGE_SCN_MEM_READ)) continue;
        const uint8_t* const at = (const uint8_t*)(B + s[i].VirtualAddress);
        const size_t size = s[i].Misc.VirtualSize;
        __try {
            for (size_t o = 0; o + SL_SLOT_START + 8 <= size; o += 8)
                if (*(const uint64_t*)(at + o + SL_SLOT_TURN) == turn && *(const uint64_t*)(at + o + SL_SLOT_PRESS) == press && *(const uint64_t*)(at + o + SL_SLOT_START) == start) {
                    hit = (uint64_t*)(at + o);
                    ++*n;
                }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    return hit;
}
static int SlFind(const char** bad) {
    const uint8_t* at[SLS_N] = {0};
    for (int i = 0; i < SLS_N; ++i) {
        GrPat p;
        if (GrParse(kSlSites[i].pat, &p) && GrScan(&p, &at[i]) == 1) continue;
        at[i] = 0;
        if (i < SLS_MUST) { *bad = kSlSites[i].name; return 0; }
    }
    const uint8_t *const turn = at[SLS_TURN] - SL_HEAD, *const start = at[SLS_START] - SL_HEAD, *const press = at[SLS_PRESS] - SL_PRESS_HEAD;
    if (at[SLS_YAW] != turn + SL_AT_YAW || at[SLS_ATTACK] != turn + SL_AT_ATTACK || at[SLS_STICK] != turn + SL_AT_STICK) { *bad = "turn code order"; return 0; }
    if (at[SLS_KEY] != start + SL_AT_KEY || at[SLS_FACE] != start + SL_AT_FACE) { *bad = "start code order"; return 0; }
    if (at[SLS_FRONT] != press + SL_AT_FRONT || at[SLS_IDS] != press + SL_AT_IDS) { *bad = "input code order"; return 0; }
    g_sl_isLocked = (uint8_t (*)(uint64_t))(void*)SlCallee(at[SLS_QUIET] + SL_AT_ISLOCKED);
    if (!g_sl_isLocked) { *bad = "is somebody locked on"; return 0; }
    int n;
    g_sl_table = SlTable((uint64_t)(uintptr_t)turn, (uint64_t)(uintptr_t)press, (uint64_t)(uintptr_t)start, &n);
    if (n != 1) { *bad = "controller table"; return 0; }
    // the parts that switch off only themselves
    g_sl_once = at[SLS_ONCE] != 0;
    if (at[SLS_RAY]) { int32_t d; memcpy(&d, at[SLS_RAY] + 13, 4); g_sl_world = (const uint64_t*)(at[SLS_RAY] + 17 + d); g_sl_ray = (SlRayFn)(void*)SlCallee(at[SLS_RAY] + 48); }
    if (!g_sl_once || !g_sl_ray) Log("not found on this game version: %s. Reach does nothing%s", g_sl_once ? "the line test" : "the extra way of a body", g_sl_ray ? "" : ", and enemies behind a wall are aimed at too");
    if (at[SLS_FWD] && at[SLS_FWD1] == at[SLS_FWD] - SL_HEAD + SL_AT_FWD1 && at[SLS_FWD2] == at[SLS_FWD] - SL_HEAD + SL_AT_FWD2) g_sl_fwdSite = (uint8_t*)at[SLS_FWD] - SL_HEAD;
    else Log("not found on this game version: what forward is measured against. Forward + button stays the game's own");
    if (at[SLS_HITLOCK]) g_sl_hitSite = (uint8_t*)at[SLS_HITLOCK] + SL_AT_HITLOCK;
    else Log("not found on this game version: where the game locks on after a hit. Switch that option off in the game");
    if (at[SLS_SHOT] && at[SLS_SHOTLOCK]) {
        const uint8_t* const who = SlCallee(at[SLS_SHOT] + SL_AT_SHOT);
        if (who && at[SLS_SHOTLOCK] == who + SL_AT_SHOTLOCK && (g_sl_shotOwner = (uint64_t (*)(uint64_t))(void*)SlCallee(who + SL_AT_SHOTOWN)) != 0) { uint16_t o; memcpy(&o, at[SLS_SHOTLOCK] + SL_AT_SHOTFLAG, 2); g_sl_shotFlag = o; g_sl_shotSite = (uint8_t*)at[SLS_SHOT] + SL_AT_SHOT; }
    }
    if (!g_sl_shotSite) Log("not found on this game version: whom a thrown thing goes to. He turns to his target, but it flies level");
    g_sl_eventSite = (uint8_t*)at[SLS_EVENTS]; g_sl_aimSite = (uint8_t*)at[SLS_AIM];
    if (!g_sl_eventSite || !g_sl_aimSite) Log("not found on this game version: %s%s. That goes as without lock-on", g_sl_eventSite ? "" : "the steps of a move ", g_sl_aimSite ? "" : "where a thrown thing flies");
    if (at[SLS_NOLOCK]) memcpy(&g_sl_noLock, at[SLS_NOLOCK] + SL_AT_NOLOCK, 4);
    if (g_sl_noLock > 0x20000) g_sl_noLock = 0;
    return 1;
}
static DWORD WINAPI SlWorker(LPVOID p) {
    (void)p;
    GrWaitCode(SL_MOD);  // an address looked up while the game's code is still packed stays lost
    GrVerify();
    const char* bad = "";
    const int ok = SlFind(&bad);
    if (ok) Log("found: controller table +%llX, forward %s, ground test %s, no lock-on +%X", (unsigned long long)((uint64_t)(uintptr_t)g_sl_table - B), g_sl_fwdSite ? "yes" : "no", g_sl_ray ? "yes" : "no", g_sl_noLock);
    else { Log("not found on this game version: %s. The mod does nothing", bad); PSkip_Off(SL_MOD, bad, SL_MOD); }
    InterlockedExchange(&g_sl_places, ok ? 1 : -1);
    return 0;
}

// ---- hooks: three entries of the controller's function table (all characters share it; the hooks look for the player first), and the start of "forward"
static int SlSwap(unsigned slot, void* hook) {
    uint64_t* const at = g_sl_table + slot / 8;
    const uint64_t old = *at, to = (uint64_t)(uintptr_t)hook;
    return HcSwap((uint8_t*)at, (const uint8_t*)&old, (const uint8_t*)&to, 8) == HC_OK;
}
static void SlHookForward(void) {
    static const uint8_t head[SL_HEAD] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08};
    uint8_t* const site = g_sl_fwdSite; uint8_t* stub;
    if (g_mt_core->hook_claim && !g_mt_core->hook_claim((uintptr_t)site, SL_HEAD, SL_MOD)) { Log("another mod owns what forward is measured against: forward + button stays the game's own"); return; }
    if (!(stub = HcNearPage(site, 0x1000))) { Log("no memory near the game's code: forward + button stays the game's own"); return; }
    const uint64_t to = (uint64_t)(uintptr_t)SlFwdHook;
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &to, 8);  // jmp [rip+0]
    HookChainCtx ctx = {site, stub + 32, SL_HEAD, (void**)&g_sl_fwdOrig};
    int chained = 0; uintptr_t prev = 0;
    const int rc = HcChainHead(site, head, SL_HEAD, (uintptr_t)stub, HookChainBack, &ctx, &chained, &prev);
    if (rc != HC_OK) { Log("what forward is measured against could not be hooked (%d): forward + button stays the game's own", rc); PSkip_Off(SL_MOD, "forward", SL_MOD); return; }
    Log("forward hooked%s", chained ? " (behind another mod's hook)" : "");
}
static void SlMayPublish(void* ctx, uintptr_t prev) { (void)ctx; g_sl_mayOrig = (uint8_t (*)(void))prev; }
static void SlHookHitLock(void) {
    uint8_t* const site = g_sl_hitSite; uint8_t* stub;
    if (g_mt_core->hook_claim && !g_mt_core->hook_claim((uintptr_t)site, 5, SL_MOD)) { Log("another mod owns the lock-on after a hit: switch that option off in the game"); return; }
    if (!(stub = HcNearPage(site, 0x1000))) { Log("no memory near the game's code: switch the lock-on after a hit off in the game"); return; }
    const uint64_t to = (uint64_t)(uintptr_t)SlMayHook;
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &to, 8);  // jmp [rip+0]
    FlushInstructionCache(GetCurrentProcess(), stub, 14);
    const int rc = HcChainCall(site, (uintptr_t)stub, SlMayPublish, 0, 0);
    if (rc != HC_OK) { Log("the lock-on after a hit could not be hooked (%d): switch that option off in the game", rc); PSkip_Off(SL_MOD, "hitlock", SL_MOD); return; }
    Log("lock-on after a hit hooked");
}
static void SlShotPublish(void* ctx, uintptr_t prev) { (void)ctx; g_sl_shotOrig = (SlShotFn)prev; }
static void SlHookShot(void) {
    uint8_t* const site = g_sl_shotSite; uint8_t* stub;
    if (g_mt_core->hook_claim && !g_mt_core->hook_claim((uintptr_t)site, 5, SL_MOD)) { Log("another mod owns whom a thrown thing goes to: it flies level"); return; }
    if (!(stub = HcNearPage(site, 0x1000))) { Log("no memory near the game's code: what he throws flies level"); return; }
    const uint64_t to = (uint64_t)(uintptr_t)SlShotHook;
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &to, 8);  // jmp [rip+0]
    FlushInstructionCache(GetCurrentProcess(), stub, 14);
    const int rc = HcChainCall(site, (uintptr_t)stub, SlShotPublish, 0, 0);
    if (rc != HC_OK) { Log("whom a thrown thing goes to could not be hooked (%d): it flies level", rc); PSkip_Off(SL_MOD, "shot", SL_MOD); return; }
    Log("throws hooked");
}
static void SlHookLent(uint8_t* site, const uint8_t* head, void* hook, SlLentFn* orig, const char* what) {
    uint8_t* stub;
    if (g_mt_core->hook_claim && !g_mt_core->hook_claim((uintptr_t)site, SL_HEAD5, SL_MOD)) { Log("another mod owns %s: that goes as without lock-on", what); return; }
    if (!(stub = HcNearPage(site, 0x1000))) { Log("no memory near the game's code: %s as without lock-on", what); return; }
    const uint64_t to = (uint64_t)(uintptr_t)hook;
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &to, 8);  // jmp [rip+0]
    HookChainCtx ctx = {site, stub + 32, SL_HEAD5, (void**)orig};
    int chained = 0; uintptr_t prev = 0;
    const int rc = HcChainHead(site, head, SL_HEAD5, (uintptr_t)stub, HookChainBack, &ctx, &chained, &prev);
    if (rc != HC_OK) { Log("%s could not be hooked (%d): as without lock-on", what, rc); PSkip_Off(SL_MOD, what, SL_MOD); return; }
    Log("%s hooked%s", what, chained ? " (behind another mod's hook)" : "");
}
static int SlHook(void) {
    static const unsigned slot[3] = {SL_SLOT_TURN, SL_SLOT_PRESS, SL_SLOT_START};
    void* const mine[3] = {(void*)SlTurnHook, (void*)SlPressHook, (void*)SlStartHook};
    for (int i = 0; i < 3; ++i) if (g_mt_core->hook_claim && !g_mt_core->hook_claim((uintptr_t)(g_sl_table + slot[i] / 8), 8, SL_MOD)) { Log("another mod owns the controller table: nothing changed"); return -1; }
    g_sl_turnOrig = (SlStepFn)(uintptr_t)g_sl_table[SL_SLOT_TURN / 8];
    g_sl_pressOrig = (SlPressFn)(uintptr_t)g_sl_table[SL_SLOT_PRESS / 8];
    g_sl_startOrig = (SlStepFn)(uintptr_t)g_sl_table[SL_SLOT_START / 8];
    MemoryBarrier();
    for (int i = 0; i < 3; ++i) if (!SlSwap(slot[i], mine[i])) {
        void* const back[3] = {(void*)(uintptr_t)g_sl_turnOrig, (void*)(uintptr_t)g_sl_pressOrig, (void*)(uintptr_t)g_sl_startOrig};
        while (i-- > 0) SlSwap(slot[i], back[i]);
        Log("the controller table could not be changed: nothing changed"); PSkip_Off(SL_MOD, "controller table", SL_MOD);
        return -1;
    }
    if (g_sl_fwdSite) SlHookForward();
    if (g_sl_hitSite) SlHookHitLock();
    if (g_sl_shotSite) SlHookShot();
    static const uint8_t ev[SL_HEAD5] = {0x48, 0x89, 0x5C, 0x24, 0x18}, am[SL_HEAD5] = {0x48, 0x89, 0x5C, 0x24, 0x08};
    if (g_sl_eventSite) SlHookLent(g_sl_eventSite, ev, (void*)SlEventHook, &g_sl_eventOrig, "the steps of a move");
    if (g_sl_aimSite) SlHookLent(g_sl_aimSite, am, (void*)SlAimHook, &g_sl_aimOrig, "where a thrown thing flies");
    Log("hooked");
    return 1;
}

// ---- is a wall between him and them? The stage line test from chest to chest, a few enemies in a frame, each about ten times a second. Not known yet = no.
#define SL_LOOKS 3
static LONG g_sl_walls;                  // how often somebody went behind a wall, for the log
static __attribute__((noinline)) void SlLook(SlFoe* f, int n, const float me[3]) {
    static struct { uint64_t c; uint32_t id; int wall, air; } seen[SL_FOES]; static int next;
    int old[SL_FOES], air[SL_FOES]; for (int i = 0; i < n; ++i) { old[i] = air[i] = 0; for (int j = 0; j < SL_FOES; ++j) if (seen[j].c == f[i].c && seen[j].id == f[i].id) { old[i] = seen[j].wall; air[i] = seen[j].air; break; } }
    __try {
        const uint64_t w = g_sl_ray ? *g_sl_world : 0;
        for (int k = 0; w && k < SL_LOOKS && k < n; ++k) {
            const int i = next++ % n;
            _Alignas(16) float a[4] = {me[0], me[1] + 110.f, me[2], 0.f}, b[4] = {f[i].x, f[i].y + 110.f, f[i].z, 0.f}, h[4] = {0}, u[4] = {0};
            int wall = 0;
            if (g_sl_ray(w, a, b, h, u, 0x4313, 1, 0)) {  // what stops a projectile
                int other = 0;
                for (int j = 0; j < n; ++j) if (j != i) { const float x = f[j].x - h[0], z = f[j].z - h[2]; if (x * x + z * z < 60.f * 60.f) other = 1; }
                const float x = h[0] - a[0], z = h[2] - a[2];
                wall = SlWall(sqrtf(x * x + z * z), SlDist(&f[i], me), other);
            }
            if (wall && !old[i]) ++g_sl_walls;
            old[i] = wall;
            // above him: does he stand on something? From his knees to 1.2 m under his feet
            if (f[i].y - me[1] <= SL_LEVEL) air[i] = 0; else { _Alignas(16) float p[4] = {f[i].x, f[i].y + 50.f, f[i].z, 0.f}, q[4] = {f[i].x, f[i].y - 120.f, f[i].z, 0.f}; air[i] = !g_sl_ray(w, p, q, h, u, 0x4013, 1, 0); }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_sl_ray = 0; Log("the line test faulted: Reach does nothing and walls are not seen from now on"); for (int i = 0; i < n; ++i) old[i] = air[i] = 0; }
    memset(seen, 0, sizeof seen);
    for (int i = 0; i < n; ++i) { f[i].wall = old[i]; f[i].air = seen[i].air = air[i]; seen[i].c = f[i].c; seen[i].id = f[i].id; seen[i].wall = old[i]; }
}

// ---- the enemies near him, once a frame. Team 0 = he and his companions, 2 = neutrals.
static __attribute__((noinline)) void SlSee(uint64_t me) {
    static uint64_t cur[1024];
    const LONG w = g_sl_now ^ 1; int k = 0;
    float far_[SL_FOES], worst = 1e9f; int out = 0;
    __try {
        const float x = SL_F(me + 0x110), y = SL_F(me + 0x114), z = SL_F(me + 0x118), most = (float)g_sl_range + 200.f;
        const uint64_t mt = SL_Q(me + 0xB0); const int32_t side = mt ? *(volatile int32_t*)(uintptr_t)(mt + 0x10) : 0;
        const int n = Actors(cur, 1024);
        for (int i = 0; i < n; ++i) {
            const uint64_t c = cur[i];
            if (c == me || SL_D(c) & 0xF) continue;  // 0 = a character
            const float dx = SL_F(c + 0x110) - x, dy = SL_F(c + 0x114) - y, dz = SL_F(c + 0x118) - z, d = dx * dx + dz * dz;
            if (!(d < most * most) || !(fabsf(dy) < SL_HIGH_CAST)) continue;
            const uint64_t t = SL_Q(c + 0xB0), hp = SL_Q(c + 0x3A0);
            if (!t || !hp) continue;
            const int32_t team = *(volatile int32_t*)(uintptr_t)(t + 0x10);
            if (team < 0 || team == side || team == 2 || SL_D(hp + 0x48) == 1 || !SL_Q(hp + 0x58)) continue;  // his friends, neutrals, the dead
            if (g_sl_noLock && *(volatile uint8_t*)(uintptr_t)(c + g_sl_noLock)) continue;
            int at = k;
            if (k == SL_FOES) { if (d >= worst) continue; at = out; } else ++k;  // full: the farthest makes room
            g_sl_list[w].f[at] = (SlFoe){c, SL_D(c + 4), x + dx, y + dy, z + dz, 0, 0}; far_[at] = d;
            if (k == SL_FOES) { worst = -1.f; for (int j = 0; j < k; ++j) if (far_[j] > worst) { worst = far_[j]; out = j; } }
        }
        const float at[3] = {x, y, z};
        SlLook(g_sl_list[w].f, k, at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_sl_list[w].n = k;
    InterlockedExchange(&g_sl_now, w);
}

static void SlLoadIni(void) {
    const int f = GetPrivateProfileIntA(SL_MOD, "Forward", 1, g_sl_ini) != 0;
    const int p = SlClamp((int)GetPrivateProfileIntA(SL_MOD, "Reach", 140, g_sl_ini), 0, 200);
    const int r = SlClamp((int)GetPrivateProfileIntA(SL_MOD, "Range", 700, g_sl_ini), 300, 1200);
    const int t = SlClamp((int)GetPrivateProfileIntA(SL_MOD, "TurnFrames", 2, g_sl_ini), 0, 20);
    const int h = GetPrivateProfileIntA(SL_MOD, "NoHitLock", 1, g_sl_ini) != 0;
    static int said;
    if (said && f == g_sl_forward && p == g_sl_pull && r == g_sl_range && t == g_sl_turn && h == g_sl_noHit) return;
    said = 1;
    InterlockedExchange(&g_sl_forward, f); InterlockedExchange(&g_sl_pull, p); InterlockedExchange(&g_sl_range, r); InterlockedExchange(&g_sl_turn, t); InterlockedExchange(&g_sl_noHit, h);
    Log("settings: forward toward the target %s, reach %d cm, range %d cm, turned within %d frames, the game's lock-on after a hit %s", f ? "on" : "off", p, r, t, h ? "does nothing" : "as set in the game");
}
// The menu and Mod Forge write the ini: it is read when its time changed. The time is taken first, so a write in between is seen next time.
static void SlIniTick(void) {
    static int read; static FILETIME seen;
    WIN32_FILE_ATTRIBUTE_DATA a; FILETIME w = {0, 0};
    if (GetFileAttributesExA(g_sl_ini, GetFileExInfoStandard, &a)) w = a.ftLastWriteTime;
    if (read && !memcmp(&w, &seen, sizeof w)) return;
    read = 1; seen = w; SlLoadIni();
}

static void SlSay(DWORD now) {
    static int lines; static LONG locked, fwd, press, lost, walls, lockedOn, kept, said[3]; static DWORD at;
    if (g_sl_doneFull) {
        if (lines++ < 6000) {
            char s[24] = "let go", w[96] = "", hit[48]; const int o = g_sl_done.others;
            if (g_sl_done.hit && o) snprintf(hit, sizeof hit, " | HIT him and %d more", o); else snprintf(hit, sizeof hit, g_sl_done.hit ? " | HIT" : o ? " | HIT %d other(s)" : " | no damage", o);
            if (g_sl_done.hit) ++said[0]; else ++said[o ? 1 : 2];
            if (g_sl_done.from) snprintf(w, sizeof w, ", the string was on %08X (%.0f ms ago, %.0f cm, %.0f deg beside the stick)", g_sl_done.from, (double)g_sl_done.since, (double)g_sl_done.fromD, (double)g_sl_done.fromOff);
            if (SlPushed(g_sl_done.stick)) snprintf(s, sizeof s, "%+.0f", (double)(g_sl_done.stick * SL_DEG));
            char y[48] = ""; if (g_sl_done.cid && abs(g_sl_done.up) > 60) snprintf(y, sizeof y, ", he is %+d cm up%s", g_sl_done.up, g_sl_done.bits & 16 ? " in the air" : "");
            if (g_sl_done.cid) Log("SWING %X %s: target %08X of %d, %.0f cm and %.0f deg off -> %.0f cm and %.0f deg%s, stick %s, carried %.0f cm%s%s, game's turn %.0f deg/frame, %d steps in %.0f ms%s%s%s", g_sl_done.id, g_sl_done.own ? "by a button" : "follows",
                g_sl_done.cid, g_sl_done.near_, (double)g_sl_done.d0, (double)g_sl_done.off0, (double)g_sl_done.d1, (double)g_sl_done.off1, y, s, (double)g_sl_done.pulled, g_sl_done.bits & 1 ? ", late flick" : "",
                g_sl_done.bits & 2 ? ", no ground: not carried" : "", (double)(g_sl_done.own0 * SL_DEG), g_sl_done.steps, (double)g_sl_done.t * 1000. / 60., g_sl_done.bits & 4 ? ", then the game locked on" : g_sl_done.bits & 8 ? ", aimed at its start" : "", w, hit);
            else if (!g_sl_done.near_) Log("SWING %X %s: nobody there, stick %s", g_sl_done.id, g_sl_done.own ? "by a button" : "follows", s);
            else { if (g_sl_done.why == 1) snprintf(y, sizeof y, " (behind a wall)"); else if (g_sl_done.why == 2) snprintf(y, sizeof y, " (%+d cm up)", g_sl_done.up);
                Log("SWING %X %s: no target of %d, stick %s, the closest %.0f cm away and %.0f deg beside it%s%s%s", g_sl_done.id, g_sl_done.own ? "by a button" : "follows", g_sl_done.near_, s, (double)g_sl_done.d0, (double)g_sl_done.off0, y, w, hit); }
        }
        InterlockedExchange(&g_sl_doneFull, 0);
    }
    if (now - at < 10000) return;
    at = now;
    if (locked == g_sl_locked && fwd == g_sl_nFwd && press == g_sl_nPress && lost == g_sl_lost && walls == g_sl_walls && lockedOn == g_sl_auto && kept == g_sl_kept) return;
    locked = g_sl_locked; fwd = g_sl_nFwd; press = g_sl_nPress; lost = g_sl_lost; walls = g_sl_walls; lockedOn = g_sl_auto; kept = g_sl_kept;
    Log("so far: attacks while locked on (left alone) %ld, frames with forward toward a target %ld, direction inputs %ld, targets gone in a swing %ld, enemies that went behind a wall %ld, lock-ons in the middle of a swing %ld, lock-ons after a hit kept away %ld | attack steps that hit the target %ld, only others %ld, no damage %ld | things thrown or cast that got their target %ld, the lock lent %ld times", locked, fwd, press, lost, walls, lockedOn, kept, said[0], said[1], said[2], g_sl_shots, g_sl_lent);
}
static void SlTick(void* ctx) {
    (void)ctx;
    static DWORD tIni, tOnline; static int state = -1, online = -1;
    static const char* const text[] = {"on", "waiting for the game's code", "not on this game version", "no character loaded", "online or co-op: the game's own", "cannot tell if this is online: the game's own", "the game's code could not be hooked (the lines above say why)"};
    const DWORD now = GetTickCount();
    if (now - tIni >= 1000 || !tIni) { tIni = now; SlIniTick(); }
    int s = !g_sl_places ? 1 : g_sl_places < 0 ? 2 : 0;
    if (!s && !g_sl_hook) g_sl_hook = SlHook();
    if (!s && g_sl_hook < 0) s = 6;
    if (!s) {
        const uint64_t me = PlayerChar();
        if (me != g_sl_player) { InterlockedExchange(&g_sl_act, 0); g_sl_player = me; online = -1; tOnline = 0; }
        if (me && (!tOnline || now - tOnline >= 250)) { tOnline = now | 1; online = N3OnlineRead(); }
        s = !me ? 3 : online > 0 ? 4 : online < 0 ? 5 : 0;
        if (!s) SlSee(me);
    }
    InterlockedExchange(&g_sl_act, !s);
    if (s != state) { static int lines; state = s; if (lines++ < 200) Log("%s", text[s]); }
    SlSay(now);
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, SL_MOD, Log);
    OwnIniPath((const void*)&SlTick, "Nioh3SoftLock.ini", g_sl_ini);
    if (!MtStart(api, SL_MOD, 418, SlTick, 1)) return 7;
    HANDLE t = CreateThread(0, 0, SlWorker, 0, 0, 0);
    if (t) CloseHandle(t); else { Log("could not start (thread, error %lu): the mod does nothing", GetLastError()); InterlockedExchange(&g_sl_places, -1); }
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
        g_gr_mod = SL_MOD;
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
