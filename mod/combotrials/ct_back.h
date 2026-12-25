// ct_back.h - after a mistake: back to where the try began, facing the same way, standing idle in the same stance; Ki full, and what was used up is there again.
// Everything runs on the game's thread in this mod's own Core tick, which is asked for only while a trial is played (and once more to give back the last items).
// The move is the game's own (common/player_put.h): place, direction and the change to idle are one call. The stance is set by the function the game sets it with.
// What was used up comes back through the Trips tool, as at every Fight again (tools/trips/trips_refill.h try_*): health, Ki, ailments, ninjutsu, soul cores, elixirs,
// ammo; the Amrita gauge as it was when the trial began. Arts Proficiency is never touched. Nothing is refilled here: without that tool, or where it finds
// nothing on a game version, nothing comes back. Never online or in co-op.
// "Full" (g_bk.full): nothing stands still at the mistake, the feed asks for all this in the same frame. While he is being hit or is attached to something it waits for the
// end of that, CT_WAIT_MS at most. Back at the start the game runs on for CT_HOME_FRAMES (what the game had kept of his last buttons comes now and is taken back, and
// the camera is there); until that is over no button counts (CtBkMuted). The game never stands still for it.
// Needs common/player_put.h, common/item_counts.h, and g_stanceOff / ReadStance of combotrials.cpp.
#pragma once
#include "ct_back_calc.h"
#include "ct_foe.h"
#define CT_HOME_FRAMES 3
#define CT_WAIT_MS 3000.0
#define CT_HURT(act) ((act) >= 0x2710u && (act) < 0x2EE0u)  // 0x2721 was seen in a log when he was hit; that all of these are such actions is not proven, the log says which it was
#define CTBK_MOVE 1
#define CTBK_FILL 2

static void CtBkTick(void*);
static const N3TripsApi* CtTrips();  // combotrials.cpp; nullptr = not there, or too old
#define CT_OWNER "ComboTrials"
struct CtHome { CtPose p; bool have, floor; uint64_t pl; int stance; uint64_t hp; double t; };
static struct {
    volatile LONG gate;        // Core's gate: 0 = the tick costs nothing
    volatile LONG on, want;    // CTBK_*: a trial is played with these settings / the worker asks: put him back now
    volatile LONG menuUp;      // a game menu is open, or that is not known
    volatile LONG begin;       // a new trial: look at everything afresh
    int handle;
    bool canMove;
    CtFloor floor;
    CtPose now; uint64_t pl; double nowT; bool nowOk;
    CtHome cand, home;         // at the newest press that may be step 1 / at step 1 of this try
    bool seen;                 // the player had the standstill to look at the mistake
    double putT; int again;    // when he was put back, and how often since then
    const N3TripsApi* trips; bool svc, began, owed;  // the refill service; it does the refill of this trial; his first try has begun; a try used something since the last refill
    volatile LONG full;        // a mistake in "Full" that is not dealt with yet
    volatile LONG mute;        // just put back: what he presses now is still of the last try
    volatile LONG64 beat;      // real time of the last frame that waited for a safe moment
    double waitT, restT; int rest;  // since when it waits, -1 = it does not; the frames until his buttons count again
} g_bk;
static bool CtBkMuted() { return g_bk.mute != 0; }
static const volatile double* volatile g_ctGms;  // the Frames tool's clock
static uintptr_t g_ctStanceFn;  // "take this stance" (ct_sites.h kCtStancePat); 0 = not found
static __attribute__((noinline)) int CtBkStance(uint64_t pl) {
    uint64_t comp = 0, ctrl = 0;
    return pl && Rd64(pl + 0x3B0, &comp) && comp && Rd64(comp + 8, &ctrl) && ctrl && g_stanceOff ? ReadStance(ctrl) : -1;
}
static __attribute__((noinline)) bool CtBkAlive(uint64_t pl, uint64_t* st, uint64_t* hp) {
    uint64_t max = 0; *hp = 0;
    __try { return Rd64(pl + 0x3A0, st) && *st && *(const volatile int32_t*)(*st + 0x48) != 1 && Rd64(*st + 0x58, hp) && Rd64(*st + 0x50, &max) && *hp && *hp <= max && max <= 100000000ull; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static __attribute__((noinline)) bool CtBkWhere(uint64_t* pl, CtPose* p) {
    __try {
        if (!(*pl = N3PlayerNow())) return false;
        memcpy(p, (const void*)(*pl + 0x110), 12);
        p->yaw = N3PlayerYaw(*pl);
        return CtPoseOk(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// ---- the feed's part (the game's thread)
static void CtBkPress(double now) {  // a press that may be step 1
    CtHome& h = g_bk.cand;
    h = CtHome();
    if (!g_bk.gate || !g_bk.nowOk) return;
    if (g_bk.svc && !g_bk.began) g_bk.trips->try_begin(CT_OWNER);  // the Amrita gauge he starts his first try with
    uint64_t st;
    h.have = CtBkAlive(g_bk.pl, &st, &h.hp);
    h.pl = g_bk.pl; h.t = now; h.stance = CtBkStance(h.pl);
    h.floor = CtFloorHome(&g_bk.floor, &g_bk.now, g_bk.nowT, &h.p) != 0;
}
static void CtBkBegin(double now) {  // step 1 is done
    g_bk.began = true; if (g_bk.on & CTBK_FILL) g_bk.owed = true;
    if (!g_bk.cand.have || now - g_bk.cand.t > 1500) CtBkPress(now);
    g_bk.home = g_bk.cand; g_bk.putT = 0;
    if (g_bk.gate && g_bk.on & CTBK_MOVE) CtFoesSee(g_bk.pl);
}
static bool CtBkLate(double t0, double press) {  // he was just put back and makes a move nobody asked for: the button of the mistake, kept by the game
    return g_bk.putT > 0 && t0 >= g_bk.putT && t0 - g_bk.putT < 500 && press <= g_bk.putT && g_bk.again < 2;
}
static void CtBkDone() { if (g_bk.on & CTBK_FILL) InterlockedOr(&g_bk.want, CTBK_FILL); }  // the whole trial was right: he stays where he is
// ---- the worker's part
static void CtBkWarm() {  // looks up everything now, not in a frame of the game
    int n; uint32_t size;
    const bool ride = N3PlayerRideOff() > 0;
    N3Items(&n, &size);
    g_bk.trips = CtTrips();
#ifndef CT_TEST_BACK
    g_bk.canMove = ride && Grva(0x20A914) && Grva(0x356018) && Grva(0x20CF24) && Grva(0x1C27010);
#else
    g_bk.canMove = ride;
#endif
    if (!g_bk.canMove) { static bool told; if (!told) PSkip_Off("ComboTrials", "back to the start", nullptr); told = true; }
    N3EventSceneCheck();
    CtFoeWarm();
}
static bool CtBkOpen(const Nioh3CoreApi* core, int on) {  // a trial is played
    if (!on || !NIOH3_CORE_HAS_V4(core) || !core->tick_add) return false;
    CtBkWarm();
    if (!g_bk.handle && (g_bk.handle = core->tick_add(62, CtBkTick, nullptr, &g_bk.gate, "ComboTrials")) == 0) { Log("no way back to the start: Core gave no tick"); return false; }
    InterlockedExchange(&g_bk.want, 0); InterlockedExchange(&g_bk.full, 0); InterlockedExchange(&g_bk.mute, 0); InterlockedExchange(&g_bk.begin, 1); InterlockedExchange(&g_bk.on, on); InterlockedExchange(&g_bk.gate, 1);
    return true;
}
static void CtBkClose() { InterlockedExchange(&g_bk.on, 0); InterlockedExchange(&g_bk.want, 0); InterlockedExchange(&g_bk.full, 0); InterlockedExchange(&g_bk.mute, 0); }  // the tick gives back what is owed and closes its own gate
// ---- the tick's part
static void CtBkOwed() {  // the trial is over: what its last try used
    if (g_bk.svc && g_bk.owed && N3OnlineRead() == 0) g_bk.trips->try_again(CT_OWNER);
    g_bk.owed = false;
}
static __attribute__((noinline)) int CtBkMove(const CtHome& h) {  // CTB_*
    uint64_t st, hp;
    if (!g_bk.canMove) return CTB_NOGAME;
    if (!h.have || !h.floor) return CTB_NOHOME;
    if (N3OnlineRead() != 0) return CTB_ONLINE;
    if (!g_bk.nowOk || g_bk.pl != h.pl) return CTB_OTHER;
    if (!CtBkAlive(h.pl, &st, &hp)) return CTB_DEAD;
    if (N3EventScene()) return CTB_SCENE;
    if (const int no = CtBackFits(&h.p, &g_bk.now)) return no;
    __try {
        if (N3PlayerRides(h.pl)) return CTB_RIDES;
        const int stance = CtBkStance(h.pl);
        if (g_ctStanceFn && stance != h.stance && stance >= 0 && stance < 3 && h.stance >= 0 && h.stance < 3)  // the Ninja style is no stance: not forced
            ((void (*)(uint64_t, int))g_ctStanceFn)(*(uint64_t*)(h.pl + 0x3B0), h.stance);
        N3PlayerPut(h.pl, h.p.x, h.p.y, h.p.z, h.p.yaw);
        const int cam = N3CameraReset();
        const CtPose& a = g_bk.now;
        Log("back to the start: %.1f m away, %.1f m in height, stance %d -> %d, camera %s", sqrtf((a.x - h.p.x) * (a.x - h.p.x) + (a.z - h.p.z) * (a.z - h.p.z)) / 100, (a.y - h.p.y) / 100, stance, CtBkStance(h.pl), cam > 0 ? "behind him" : "left as it is");
        return CTB_OK;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return CTB_NOGAME; }
}
static __attribute__((noinline)) const char* CtBkNotYet() {  // nullptr = he can be put back now
    if (CT_HURT(g_mv.act)) return "he is being hit";
    __try { return g_bk.nowOk && N3PlayerRides(g_bk.pl) == 1 ? "he is attached to something" : nullptr; } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
static void CtBkSettle() {  // every frame without an order: the frames after a mistake in "Full"
    if (!g_bk.mute || g_bk.nowT <= g_bk.restT) return;
    g_bk.restT = g_bk.nowT;
    if (--g_bk.rest > 0) return;
    InterlockedExchange(&g_bk.mute, 0);
    if (g_wake) SetEvent(g_wake);
}
static void CtBkAgain();  // combotrials.cpp: the trial starts over (also when nothing was moved)
static bool CtBkFailed();
static void CtBkTick(void*) {  // Core's tick: the game's thread, once per frame, no lock of anybody held
    const LONG on = g_bk.on;
    const bool offline = N3OnlineRead() == 0;
    if (!on) {  // the trial is over: what is still owed, then nothing more
        CtBkOwed();
        if (g_bk.svc) g_bk.trips->try_end(CT_OWNER);
        g_bk.svc = false;
        g_bk.home = g_bk.cand = CtHome();
        InterlockedExchange(&g_bk.gate, 0);
        if (g_bk.on) InterlockedExchange(&g_bk.gate, 1);  // started again just now
        return;
    }
    g_bk.nowT = g_ctGms ? *g_ctGms : 0;
    g_bk.nowOk = CtBkWhere(&g_bk.pl, &g_bk.now);
    uint64_t st = 0, hp = 0;
    const bool alive = g_bk.nowOk && CtBkAlive(g_bk.pl, &st, &hp);
    if (g_bk.begin && alive) {
        InterlockedExchange(&g_bk.begin, 0);
        CtBkOwed();  // of the trial before
        g_bk.began = false; g_bk.svc = g_bk.trips && g_bk.trips->try_begin(CT_OWNER) != 0;
        if (!g_bk.svc && on & CTBK_FILL) Log("no refill between the tries: %s", g_bk.trips ? "not on this game version" : "the Trips tool is missing or too old");
        memset(&g_bk.floor, 0, sizeof g_bk.floor);
        g_bk.home = g_bk.cand = CtHome(); g_bk.putT = 0;
    }
    if (alive) CtFloorStep(&g_bk.floor, &g_bk.now, g_bk.nowT); else g_bk.floor.have = 0;
    const LONG want = InterlockedExchange(&g_bk.want, 0);
    if (!want) { CtBkSettle(); return; }
    const bool full = g_bk.full != 0;
    bool put = false;
    if (full && want & CTBK_MOVE) {
        const char* const why = CtBkNotYet();
        if (why && g_bk.waitT < 0) { g_bk.waitT = g_bk.nowT; Log("back to the start: it waits, %s (action 0x%X)", why, g_mv.act); }
        if (why && g_bk.nowT - g_bk.waitT < CT_WAIT_MS) { g_bk.beat = (LONG64)GetTickCount64(); InterlockedOr(&g_bk.want, want); return; }
        if (g_bk.waitT >= 0) Log("back to the start: it waited %.0f ms", g_bk.nowT - g_bk.waitT);
        g_bk.waitT = -1;
    }
    if (want & CTBK_MOVE) {
        const int no = CtBkMove(g_bk.home);
        put = !no;
        if (put && CtBkFailed()) CtFoesBack(g_bk.pl);
        if (no) Log("not put back to the start: %s", k_ct_back[no]);
        else { if (!g_bk.putT) g_bk.again = 0; g_bk.putT = g_bk.nowT; memset(&g_bk.floor, 0, sizeof g_bk.floor); }
    }
    if (want & CTBK_FILL && g_bk.svc) { if (offline) g_bk.trips->try_again(CT_OWNER); g_bk.owed = false; }
    if (full) { g_bk.rest = CT_HOME_FRAMES; g_bk.restT = g_bk.nowT; InterlockedExchange(&g_bk.mute, 1); }
    else if (g_bk.mute) { g_bk.rest = CT_HOME_FRAMES; g_bk.restT = g_bk.nowT; }  // a kept button: once more
    CtBkAgain();
    if (full) InterlockedExchange(&g_bk.full, 0);  // after the trial has started over: the mod's thread takes a mistake that is not "full" for one of "One by one"
}
