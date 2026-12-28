// gamestate_abi.h - the GameState tool's service (Nioh3GameState.dll, mod/tools/gamestate; spec tools/README-tools.md). C and C++.
// One place that knows whether a game menu, a pause or a loading screen is up, so no module asks the mod menu (or keeps its own
// copy of the addresses). It patches nothing and only reads. Everything is found by byte pattern on any game version; what is not
// found, or cannot be read right now, is reported as UNKNOWN, never as "off".
//
// Two kinds of answer:
//  - The SAMPLED state, get(): debounced, one consistent set. A reader calls svc_acquire("gamestate", <me>) while it needs it. The
//    tool then samples once per game frame (Core tick). A host that wants the samples taken at its own point of the frame calls
//    sample() there; from the first sample() on, the tool's own tick stops sampling for the rest of the session (one driver, one
//    clock). get() keeps returning the last sample when frames stop (hang reports want that); age_ms says how old it is.
//  - LIVE reads, stop_flags() / menu_now(): the game's own values at this moment, no debounce, no driver, no acquire needed.
// Any thread may call anything here; nothing blocks. The first use starts the search for the game code on a thread of the tool and
// returns "unknown" until it is done (also while the game code is still encrypted). Types only, no code that runs.
#ifndef N3_GAMESTATE_ABI_H
#define N3_GAMESTATE_ABI_H
#include <stdint.h>
#include "n3svc.h"

#define N3_GAMESTATE_SVC "gamestate"
#define N3_GAMESTATE_VERSION 3  // 2: form_set, form_on; 3: session_set, session_get, fight_held_on, match_held_set, match_held_on

// caps(): what was found on this game version
#define N3GS_CAP_SEARCHED 0x1u  // the search is over (a missing bit below then means "not on this game version")
#define N3GS_CAP_FLAGS 0x2u     // stop flags: loading, time stopped
#define N3GS_CAP_MENU 0x4u      // the game's own two "a menu is open" getters
#define N3GS_CAP_CONTROL 0x8u   // the player control-off manager (menus that keep time running: shrine, blacksmith)
#define N3GS_CAP_BLOCKS 0x10u   // the input-block list (which menu holds the pad)

// bits of N3GameState.known / .on. A bit that is clear in `known` says nothing in `on` (it is 0 there).
#define N3GS_MENU 0x1u          // a game menu is open: the getters, on after 120 ms, off after 150 ms
#define N3GS_PAUSED 0x2u        // game time is stopped while frames still run, for 250 ms or more
#define N3GS_LOADING 0x4u       // a level load runs (raw)
#define N3GS_CONTROL_OFF 0x8u   // the game took control from the player: on after 120 ms, off after 150 ms
#define N3GS_MENU_NOW 0x10u     // the getters at this sample (raw)
#define N3GS_CONTROL_NOW 0x20u  // control-off at this sample (raw)
#define N3GS_STICK_SCREEN 0x40u // the open screen uses the left stick itself (map: an input block of type 6)
// the two gates readers use: state.on & mask
#define N3GS_GATE_PAD (N3GS_MENU | N3GS_PAUSED | N3GS_CONTROL_OFF)  // a game menu / time stop holds the pad
#define N3GS_GATE_OVERLAY (N3GS_MENU | N3GS_CONTROL_OFF)  // overlays hide (a stop alone is not a menu: Practice freeze stops time too)

// bits of stop_flags() / N3GameState.stop_flags: the game's six stop bytes, first byte = bit 0
#define N3GS_STOP_LOADING 0x4
#define N3GS_STOP_PAUSED 0x18

#define N3GS_FORM_MS 500
#define N3GS_FORM_REFRESH_MS 100
#define N3GS_SESS_FRESH_MS 2000

// N3GameState.reason: loading wins over a menu, a menu over a stop
#define N3GS_REASON_UNKNOWN (-1)
#define N3GS_REASON_NONE 0
#define N3GS_REASON_MENU 1
#define N3GS_REASON_PAUSED 2
#define N3GS_REASON_LOADING 3

typedef struct N3GameState {
    uint32_t size;          // in: sizeof(N3GameState) of the caller; at most that much is written
    uint32_t known;         // N3GS_* bits that could be read
    uint32_t on;            // N3GS_* bits that are on
    int32_t reason;         // N3GS_REASON_*; UNKNOWN when nothing is on and a signal could not be read
    int32_t stop_flags;     // the six bytes as bits, -1 = unknown
    int32_t input_blocks;   // entries in the game's input-block list, -1 = unknown
    uint32_t control_mask;  // OR of the active control-off reasons (0 when unknown)
    uint32_t samples;       // samples taken this session (0 = none yet)
    uint32_t age_ms;        // age of the last sample
} N3GameState;

typedef struct N3GameStateApi {
    N3SvcHeader hdr;  // N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION)
    uint32_t (*caps)(void);                  // N3GS_CAP_*; starts the search
    int32_t (*get)(N3GameState* out);        // the last sample; 1 = filled from a sample, 0 = none yet (everything unknown)
    int32_t (*stop_flags)(void);             // live: the six stop bytes as bits, -1 = unknown
    int32_t (*menu_now)(void);               // live: calls the getters; 0 closed, bit 0 / bit 1 = which one is open, -1 = unknown
    int32_t (*sample)(void);                 // drive: take one sample now; 1 = taken, 0 = not ready or another thread is at it
    uint32_t (*pause_mask)(uint32_t mask);   // which stop bytes count as PAUSED (0 = the player's setting, PauseHintFlags); returns the mask in use
    // version 2: the player is in a soul core form that keeps the pad from the game. Whoever runs the form says so with form_set(1), again
    // at least every N3GS_FORM_REFRESH_MS, and form_set(0) at its end. form_on() = 1 while the last form_set(1) is younger than
    // N3GS_FORM_MS (whoever stalls or is gone holds nothing). Neither needs caps() or an acquire.
    void (*form_set)(int32_t on);
    int32_t (*form_on)(void);
    // version 3: shared fight-session broker (no mod reads another mod's ctx directly).
    // session_set: whoever runs a fight/practice session publishes mode (0 none, 1 Boss Match, 2 Practice), active (bit 0 = session
    // running, bit 1 = summoned boss alive) and fight_held (1 = fight session or summoned boss is live); expires after N3GS_SESS_FRESH_MS.
    // session_get: 1 = fresh (writes *mode / *active when non-null); 0 = stale or nobody publishing (writes -1 / -1).
    // fight_held_on: 1 while the last session_set(..., fight_held=1) is younger than N3GS_SESS_FRESH_MS.
    // match_held_set / match_held_on: whoever runs a boss match as its own mission holds this (1 = refresh, 0 = release); expires after
    // N3GS_SESS_FRESH_MS. None of these needs caps() or an acquire. Any thread.
    void (*session_set)(int32_t mode, int32_t active, int32_t fight_held);
    int32_t (*session_get)(int32_t* mode, int32_t* active);
    int32_t (*fight_held_on)(void);
    void (*match_held_set)(int32_t on);
    int32_t (*match_held_on)(void);
    // ---- append below, bump N3_GAMESTATE_VERSION ----
} N3GameStateApi;
N3_SVC_ASSERT_HDR(N3GameStateApi);
#endif
