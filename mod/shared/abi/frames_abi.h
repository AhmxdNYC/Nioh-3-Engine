// frames_abi.h - the Frames tool's service (Nioh3Frames.dll, mod/tools/frames; spec tools/README-tools.md). C and C++.
// One owner for the frame probe: the hit-record setup hook 2B4A3C (every attack collider that opens a hit window) and the Ki pulse
// flag test 2362ED7 (a counter the Style Meter's Yokai Realm purify detector reads). On top of them the tool keeps, once per game
// frame (Core tick), the action run of every tracked boss and of the player: action id, start, hit windows, hit-stop time, on one
// game clock (ms of game time: pauses and loads do not count). Users: the Frame Meter, the Style Meter, Training's timing trainers
// (Crouch Cancel, Beyond Infinity, Ki Pulse). None of them hosts another; each binds this table itself (user rules 3 / 12 / 13).
// Every site is found by byte pattern (Grva) on any game version and claimed in Core's hook ledger; a site not found leaves its
// caps bit clear ("not on this game version"). Types only, no code that runs.
//
// Data. fp / fpw point at the tool's arrays; their element layout is FmSlot / FmWin of common/frame_probe.h (frozen T-static
// header; fp_stride / fpw_stride carry sizeof for a check). fp[0 .. N3FR_SLOTS-1] are the boss slots (letters A..Z, stable while
// the boss lives: a boss keeps its letter, a new boss takes the first free one), fp[N3FR_PLAYER] is the player.
// slot_actor / slot_chr mirror fp[s].a / chr for the boss slots (0 = free). Read them inside a feed (the tool holds its lock and
// has finished this frame's bookkeeping), or between lock() / unlock() on another thread.
// Feeds. feed_add(order, fn, ctx, gate, owner): fn(ctx, gdt) runs on the game thread after each frame's bookkeeping, lock held,
// lower order first. gdt = this frame's game-time step (ms). pulse / pulseUb / pulseGrab of each slot are this frame's new hit
// windows: the tool clears them after the last feed (a feed must not clear them). Suggested orders: Style capture 10, Frame Meter
// 20, Style score 30, trainers 40..60.
// Needs. need(owner, flags): what this user wants tracked (N3FR_NEED_*; 0 = nothing, the user is off). The hook goes in on the first
// need; the player is tracked while any user asks for N3FR_NEED_PLAYER. A user also holds svc_acquire("frames") while it needs it.
#ifndef N3_FRAMES_ABI_H
#define N3_FRAMES_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_FRAMES_SVC "frames"
#define N3_FRAMES_VERSION 2  // 2: clock_hold, clock_state

// caps: what resolved on this game version
#define N3FR_CAP_PROBE 0x1u    // hit-record setup hook 2B4A3C in
#define N3FR_CAP_KIFLAG 0x2u   // Ki pulse flag test 2362ED7 hooked (ki_flag counts)
#define N3FR_CAP_BOSSES 0x4u   // boss slots come from the "bosses" service (absent = only the player is tracked)

// needs
#define N3FR_NEED_BOSSES 0x1u  // track the boss slots (and install the probe hook)
#define N3FR_NEED_PLAYER 0x2u  // track the player's action runs too
#define N3FR_NEED_KIFLAG 0x4u  // install the Ki pulse flag hook

// clock_hold / clock_state: the fight is held
#define N3FR_CLOCK_FROZEN 0x1  // the fight stands still: clocks that measure it stop
#define N3FR_CLOCK_STEP 0x2    // one step of it runs inside the freeze: those clocks run for the step

#define N3FR_SLOTS 26          // boss slots A..Z
#define N3FR_PLAYER 26         // fp index of the player
#define N3FR_WIN 128           // open colliders tracked

typedef void (*N3FrFeedFn)(void* ctx, double gdt);
typedef struct N3FrKiFlag { volatile uint32_t seq, pad; struct { volatile uint64_t comp; volatile uint32_t f13c, pad2; } slot[8]; } N3FrKiFlag;

typedef struct N3FramesApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3FramesApi, N3_FRAMES_VERSION)
    uint32_t caps;    // N3FR_CAP_* resolved at publish (hooks go in lazily: read caps_now)
    uint32_t fp_stride;   // sizeof(FmSlot) of the tool build (common/frame_probe.h)
    uint32_t fpw_stride;  // sizeof(FmWin)
    uint32_t reserved;
    uint32_t (*caps_now)(void);
    // what this user wants tracked (N3FR_NEED_*, 0 = nothing). Returns the caps now. owner <= 15 chars, one entry per owner.
    uint32_t (*need)(const char* owner, uint32_t flags);
    // per-frame feed: handle > 0, 0 = refused (table full / bad args). gate (optional) read each frame: 0 = skipped.
    int (*feed_add)(int order, N3FrFeedFn fn, void* ctx, volatile long* gate, const char* owner);
    void (*feed_remove)(int handle);
    // the probe state (layout: common/frame_probe.h)
    void* fp;                        // FmSlot[N3FR_SLOTS + 1]
    void* fpw;                       // FmWin[N3FR_WIN]
    const volatile double* gms;      // the game clock, ms
    const volatile uint32_t* frame;  // frames ticked since the hook went in
    const uint64_t* slot_actor;      // [N3FR_SLOTS]
    const uint32_t* slot_chr;        // [N3FR_SLOTS]
    // the probe lock (the feeds already run under it). lock: 1 = taken, 0 = timed out (do not read then).
    int (*lock)(void);
    void (*unlock)(void);
    // Ki pulse flag test (2362ED7): points at N3FrKiFlag (seq counts the tests; slot[seq & 7] = the pulse object and its +0x13C).
    // seq stays 0 without N3FR_CAP_KIFLAG.
    const volatile void* ki_flag;
    // [Debug] FrameProbe log lines on / off (the Frame Meter's debug key; log only)
    void (*log_set)(int on);
    // ---- v2 (check N3_SVC_HAS(api, N3FramesApi, clock_state)). Any thread. Whoever stops the fight on purpose (a freeze, a frame step) says so, when it
    // changes; whoever measures the fight asks. The answer is everybody's N3FR_CLOCK_* together and names nobody. The game's own pause is not in it.
    int (*clock_hold)(const char* owner, int state);  // N3FR_CLOCK_*, 0 = lets go. 1 = taken, 0 = no name or no room
    int (*clock_state)(void);
} N3FramesApi;
N3_SVC_ASSERT_HDR(N3FramesApi);
#endif
