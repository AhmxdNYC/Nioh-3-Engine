// ew_hud_calc.h - Pure formatting & positioning for the 3-Weapon Gameplay HUD overlay.
// Two styles:
//   0 = diamonds: three of them like the game's own, the weapon in hand and the next one below
//   1 = list: all three weapons, one per line
// Pure C, no Windows calls. Test: mod/combatflow/tests/ew_hud_test.c.
#ifndef N3_EW_HUD_CALC_H
#define N3_EW_HUD_CALC_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    EWH_STYLE_DIAMONDS = 0,  // Compact Nioh native-style 3-diamond set bar + active/3rd readout
    EWH_STYLE_LIST = 1,      // Full 3-weapon list
    EWH_STYLE_N = 2,
};

enum {
    EWH_POS_BR = 0,  // Bottom-right (docked with native weapon HUD)
    EWH_POS_BL = 1,  // Bottom-left
    EWH_POS_TR = 2,  // Top-right
    EWH_POS_TL = 3,  // Top-left
    EWH_POS_N = 4,
};

enum {
    EWH_COL_HEADER = 0,
    EWH_COL_ACTIVE = 1,
    EWH_COL_NEXT = 2,
    EWH_COL_NORMAL = 3,
    EWH_COL_DIM = 4,
};

enum {
    EWH_DM_EMPTY = 0,   // muted outline diamond (slot unassigned)
    EWH_DM_NORMAL = 1,  // parchment outline diamond (equipped, not in hand)
    EWH_DM_NEXT = 2,    // subtle cyan-gold diamond (next in cycle / RB+UP)
    EWH_DM_ACTIVE = 3,  // bright Nioh gold filled diamond (in hand now)
};

typedef struct {
    int valid;           // 1 = live player & ring data available
    int style;           // 0 = Samurai, 1 = Ninja
    int activePos;       // 0..2 = ring position currently in hand, -1 = unknown
    int directMode;      // 0 = Cycle 1-2-3, 1 = Direct RB+Up = 3rd
    int hasThird;        // 1 = Weapon 3 is assigned and present in bag
    int hudStyle;        // EWH_STYLE_DIAMONDS / EWH_STYLE_LIST
    char names[3][48];   // display names for slots 1..3 (empty = unassigned)
} EwHudInput;

typedef struct {
    int hudStyle;        // EWH_STYLE_*
    int nLines;          // 0 if invalid, 2 for Diamonds, 4 for List
    char lines[4][72];
    int color[4];        // EWH_COL_*
    int key[4];          // 1 = the buttons RB + d-pad up in front of the line
    int activeRow;       // 1..3 for List, 0 for Diamonds, -1 if none
    int diamond[3];      // EWH_DM_* for slots 1..3 (used by Native Diamonds renderer)
} EwHudModel;

static inline int EwHudNextPos(const EwHudInput* in) {
    if (!in || !in->valid || in->activePos < 0 || in->activePos > 2) return -1;
    if (in->directMode) return in->hasThird ? 2 : -1;
    const int n = in->hasThird ? 3 : 2;
    return (in->activePos + 1) % n;
}

static inline void EwHudBuild(const EwHudInput* in, EwHudModel* out) {
    memset(out, 0, sizeof *out);
    out->activeRow = -1;
    if (!in || !in->valid) return;
    out->hudStyle = (in->hudStyle == EWH_STYLE_LIST) ? EWH_STYLE_LIST : EWH_STYLE_DIAMONDS;

    const int nextPos = EwHudNextPos(in);
    for (int p = 0; p < 3; ++p) {
        const int isEmpty = (in->names[p][0] == 0);
        if (p == in->activePos) out->diamond[p] = EWH_DM_ACTIVE;
        else if (isEmpty) out->diamond[p] = EWH_DM_EMPTY;
        else if ((in->directMode && p == 2) || (!in->directMode && p == nextPos)) out->diamond[p] = EWH_DM_NEXT;
        else out->diamond[p] = EWH_DM_NORMAL;
    }

    if (out->hudStyle == EWH_STYLE_DIAMONDS) {
        const int ap = (in->activePos >= 0 && in->activePos < 3) ? in->activePos : 0;
        const char* curNm = in->names[ap][0] ? in->names[ap] : "Weapon";
        snprintf(out->lines[0], sizeof out->lines[0], "%d  %s", ap + 1, curNm);
        out->color[0] = EWH_COL_ACTIVE;
        if (in->directMode) {
            if (in->hasThird && in->names[2][0]) {
                snprintf(out->lines[1], sizeof out->lines[1], "%s", in->names[2]);
                out->key[1] = 1;
                out->color[1] = (ap == 2) ? EWH_COL_DIM : EWH_COL_NEXT;
            } else {
                snprintf(out->lines[1], sizeof out->lines[1], "Weapon 3: none yet");
                out->color[1] = EWH_COL_DIM;
            }
        } else {
            const int np = (nextPos >= 0 && nextPos < 3) ? nextPos : 1;
            const char* nxtNm = in->names[np][0] ? in->names[np] : "(empty)";
            snprintf(out->lines[1], sizeof out->lines[1], "Next: %s", nxtNm);
            out->color[1] = in->names[np][0] ? EWH_COL_NEXT : EWH_COL_DIM;
        }
        out->nLines = 2;
        out->activeRow = 0;
        return;
    }

    snprintf(out->lines[0], sizeof out->lines[0], "%s weapons", in->style ? "Ninja" : "Samurai");
    out->color[0] = EWH_COL_HEADER;

    for (int p = 0; p < 3; ++p) {
        const int isAct = (p == in->activePos);
        const int isEmpty = (in->names[p][0] == 0);
        const char* nm = isEmpty ? "(empty)" : in->names[p];
        const char* tag = "";
        if (isAct) tag = "  (in hand)";
        else if (in->directMode && p == 2 && !isEmpty) out->key[p + 1] = 1;
        else if (!in->directMode && p == nextPos && !isEmpty) tag = "  (next)";

        snprintf(out->lines[p + 1], sizeof out->lines[p + 1], "%d  %s%s", p + 1, nm, tag);
        if (isAct) {
            out->color[p + 1] = EWH_COL_ACTIVE;
            out->activeRow = p + 1;
        } else if (isEmpty) {
            out->color[p + 1] = EWH_COL_DIM;
        } else if (tag[0] || out->key[p + 1]) {
            out->color[p + 1] = EWH_COL_NEXT;
        } else {
            out->color[p + 1] = EWH_COL_NORMAL;
        }
    }
    out->nLines = 4;
}

// Compute screen-relative (x, y) inside a game client rect of size (cw, ch) for panel (pw, ph).
static inline void EwHudPlace(int corner, int cw, int ch, int pw, int ph, int* x, int* y) {
    const int mx = cw / 40 > 24 ? cw / 40 : 24;
    const int my = ch / 24 > 32 ? ch / 24 : 32;
    const int c = (corner >= 0 && corner < EWH_POS_N) ? corner : EWH_POS_BR;
    if (c == EWH_POS_BR) {
        *x = cw - pw - mx;
        *y = ch - ph - my - (ch / 6);  // above the game's own weapon display
    } else if (c == EWH_POS_BL) {
        *x = mx;
        *y = ch - ph - my - (ch / 6);
    } else if (c == EWH_POS_TR) {
        *x = cw - pw - mx;
        *y = my;
    } else {
        *x = mx;
        *y = my;
    }
    if (*x < 8) *x = 8;
    if (*y < 8) *y = 8;
}

#endif  // N3_EW_HUD_CALC_H
