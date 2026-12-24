// user 2026-12-23 Shift + M move list as a mod menu page. Training builds this snapshot of the boss's move list on the game thread
// (move_list_panel_game.h, from move_list_panel.h); Boss Rematch copies it (Nioh3Training_MoveListSnap) for its 'Move list' page, so the page
// gets the mod menu's own keyboard / pad navigation and menu pause. Plain C struct shared by both mods; bump MLM_VERSION on any change.
#pragma once
#include <stdint.h>
enum { MLM_VERSION = 1, MLM_PAGES = 3, MLM_ROWS = 128, MLM_NAME = 48, MLM_FACTS = 64, MLM_BOSS = 48 };
typedef struct {
    uint32_t id;
    uint8_t red, cur, pad[2];
    char name[MLM_NAME];
    char facts[MLM_FACTS];
} MlmRow;
typedef struct {
    uint32_t size, version;
    uint32_t chr;       // boss shown (0 = none)
    uint32_t cur;       // the action he is doing now (0xFFFFFFFF = none / not in sight)
    int32_t state;      // his state now (MS_REG / MS_DARK / MS_LOW, -1 = not in sight)
    int32_t inSight;
    int32_t page;       // the page to open on (page of the current move, else of his state)
    int32_t n[MLM_PAGES];
    char boss[MLM_BOSS];
    MlmRow r[MLM_PAGES][MLM_ROWS];
} MlmSnap;
// the page after `page` that has moves (dir +1 / -1), wrapping; `page` itself when no other one has any
static inline int MlmStep(const MlmSnap* s, int page, int dir) {
    for (int k = 1; k <= MLM_PAGES; ++k) {
        const int p = ((page + (dir < 0 ? -k : k)) % MLM_PAGES + MLM_PAGES) % MLM_PAGES;
        if (s->n[p] > 0) return p;
    }
    return page;
}
