// rush_hud_abi.h - Boss Rush HUD snapshot: Nioh3BossRush (its worker, ~33 ms) -> the overlay service's card() (any thread).
// The overlay draws it into the game's frame (overlay/osd/rushhud.h, layout overlay/rushhud_calc.h). Plain C, fixed size, no pointers.
// A snapshot not refreshed for N3RUSHHUD_STALE_MS is hidden (the publisher stopped, or Boss Rush unloaded).
// Grow only by appending fields and raising N3RUSHHUD_VERSION; the overlay accepts size >= N3RUSHHUD_V1_SIZE (the newer fields of an
// older sender read as zero).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define N3RUSHHUD_VERSION 6  // 2: note (the end card's "New best!"); 3: alphaPermille (the end card's pop-up / dismiss fade), placeX / placeY / scalePct;
                             // 4: style (the end card's Style Meter line); 5: picks; 6: tag
#define N3RUSHHUD_MAX_SPLITS 96
#define N3RUSHHUD_STALE_MS 1000
#define N3RUSHHUD_DBG_LINES 8

enum { N3HUD_HIDE = 0, N3HUD_RUN = 1, N3HUD_SUMMARY = 2 };                // mode
enum { N3HUD_POS_LEFT = 0, N3HUD_POS_RIGHT = 1, N3HUD_POS_TOP = 2, N3HUD_POS_COUNT = 3 };  // pos (Boss Rush settings: hud_pos)
enum { N3HUD_QUEUED = 0, N3HUD_STARTING = 1, N3HUD_FIGHTING = 2 };       // phase (mode RUN)
enum { N3HUD_SPLIT_PENDING = 0, N3HUD_SPLIT_CLEARED = 1, N3HUD_SPLIT_DIED = 2, N3HUD_SPLIT_CURRENT = 3 };
enum { N3HUD_INFHP_ON = 1, N3HUD_INFHP_CANTDIE = 2 };  // infHp: Infinite health ON (no HP lost) / Can't die (hits land, never the last HP)
enum { N3HUD_OUT_CLEARED = 0, N3HUD_OUT_DIED = 1, N3HUD_OUT_ENDED = 2 };  // outcome (mode SUMMARY)

typedef struct N3RushHudSplit {
    char name[40];
    uint32_t ms;    // split time (cleared)
    int32_t state;  // N3HUD_SPLIT_*
} N3RushHudSplit;

typedef struct N3RushHud {
    uint32_t size, version;
    int32_t mode, pos;
    int32_t cur, total, cleared;  // cur = 0-based index of the current boss
    uint32_t runMs, bossMs;       // run timer, current boss's timer
    int32_t phase;
    int32_t nextSecs;             // RUN + QUEUED: > 0 "Next: <boss> in N", 0 = now, < 0 = waiting on a gate (status says why)
    int32_t speedPct;             // live boss speed (100 = stock); 0 = unknown
    int32_t outcome;              // SUMMARY
    char diff[24];                // difficulty name
    char boss[48];                // current (RUN) boss name
    char speedEvent[16];          // live speed event ("Fast", "Overdrive", ...); "" = none
    char status[96];              // RUN: the gate the next boss waits on; SUMMARY: why the run ended ("" = none)
    char outcomeText[24];         // SUMMARY: "Cleared" / "Died" / "Ended"
    int32_t nSplits;
    N3RushHudSplit split[N3RUSHHUD_MAX_SPLITS];
    int32_t infHp;                // N3HUD_INFHP_* bits: the player's Infinite health mode(s) seen while the run was live (2.0.16-test6)
    int32_t nDbg;                 // unused since 2.0.18 (the dev-test text was removed); kept so the layout and the version sizes stay the same
    char dbg[N3RUSHHUD_DBG_LINES][112];  // unused (see nDbg)
    // version 2
    char note[32];                // SUMMARY: a small line under the bar ("New best!", Boss Rush records); "" = none
    // version 3 (2.0.16-test11: the end card pops up and is dismissed like Style Meter's result card, shared/result_card.h)
    int32_t alphaPermille;        // SUMMARY: the card's opacity 0 .. 1000 (a version < 3 sender: drawn at 1000)
    int32_t placeX, placeY;       // RUN: the HUD's right edge / top, per mille of the width / height (-1 = the default top-right place;
                                  // Style Meter's rule, shared/hud_place.h); a version < 3 sender: the default
    int32_t scalePct;             // RUN: the HUD's size % (Style Meter's size steps); 0 / a version < 3 sender = 100
    // version 4 (2.0.28: the whole run's final style score and rank from the Style Meter, bossrush/one/bossrush/bossrush_style_calc.h)
    char style[96];               // SUMMARY: the Style line under the bar ("Final style score 12,340   ·   Rank A"); "" = none
    // version 5 (Boss Rush "Run picks")
    char picks[320];              // RUN: small lines under the HUD, separated by \n, the first one in gold; "" = none
    // version 6
    char tag[16];                 // the small word over the name and the end card's title ("BOSS RUN"); "" / an older sender = "BOSS RUSH"
} N3RushHud;
#define N3RUSHHUD_V1_SIZE ((uint32_t)offsetof(N3RushHud, note))  // version 1 ended with dbg

// card(): copies the snapshot (null or mode HIDE = hide now). Returns 1 when the overlay will draw it (overlay live).
typedef int (*N3RushHudSetFn)(const N3RushHud* hud);
