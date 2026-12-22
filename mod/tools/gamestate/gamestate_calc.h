// gamestate_calc.h - the GameState tool's pure rules (tests: tests/gamestate_calc_test.c). No Windows types, no game reads.
// The rules are the ones the mod menu had before it used this tool, moved here unchanged; the test replays random input through a
// copy of the old code (tests/old_pausedetect.h).
#ifndef N3_GAMESTATE_CALC_H
#define N3_GAMESTATE_CALC_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../../shared/abi/gamestate_abi.h"

// ---- layout read out of the matched code ----
typedef struct { uint32_t stop, frame; } GsLayout;  // offsets in GameMain: first of the six stop bytes, the frame counter
static inline uint32_t GsU32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
// stopCode = the "stop" match, frameCode = the "frame" match. The code tests the bytes for reasons 4 and 3 (in that order) and zeroes
// one time scale for both. 0 = the code does not say what we expect: nothing is used.
static inline int GsLayoutFrom(const uint8_t* stopCode, const uint8_t* frameCode, GsLayout* out) {
    const uint32_t b4 = GsU32(stopCode + 2), scale = GsU32(stopCode + 11), b3 = GsU32(stopCode + 21), scale2 = GsU32(stopCode + 30);
    const uint32_t frame = GsU32(frameCode + 3);
    if (b4 != b3 + 1 || scale != scale2 || b3 < 0x103 || b4 >= scale || scale >= 0x4000) return 0;
    if ((frame & 3) || frame <= b4 + 1 || frame >= scale) return 0;
    out->stop = b3 - 3;
    out->frame = frame;
    return 1;
}

// ---- the setting ----
// [Menu] PauseHintFlags: the stop bytes that count as PAUSED, by the names they had on 2.02 (588..58D) or have on 3.00.x (590..595),
// whichever game runs. Anything else in the text is skipped; no name at all = N3GS_STOP_PAUSED.
static inline uint32_t GsPauseSetting(const char* s) {
    uint32_t m = 0;
    while (*s) {
        char* e = 0;
        const unsigned long v = strtoul(s, &e, 16);
        if (e == s) { ++s; continue; }
        if (v >= 0x588 && v <= 0x58D) m |= 1u << (v - 0x588);
        else if (v >= 0x590 && v <= 0x595) m |= 1u << (v - 0x590);
        s = e;
    }
    return m ? m : N3GS_STOP_PAUSED;
}

// ---- one sample ----
typedef struct {
    int flagsOk; uint8_t flags; uint32_t frame;  // stop bytes as bits + the frame counter, read together
    int menuOk, menuNow;
    int ctlOk; uint32_t ctlMask;
    int blocks;       // -1 unknown
    int stickBlock;   // an entry of type 6
} GsIn;
typedef struct { uint64_t since, lastOn; int shown; } GsDeb;
typedef struct {
    uint32_t lastFrame;
    uint64_t frameAdvAt, pauseSince;
    int paused;
    GsDeb menu, ctl;
} GsMem;

#define GS_STOP_HARD 0x23u  // bytes 0, 1, 5: shutdown / system stops, never a pause
#define GS_STICK_BLOCK 6u   // input-block type of the map: the stick pans it

static inline int GsDebounce(GsDeb* d, int now, uint64_t t) {  // on after 120 ms, off after 150 ms
    if (now) { if (!d->since) d->since = t ? t : 1; d->lastOn = t; }
    else d->since = 0;
    d->shown = (d->since && t - d->since >= 120) || (d->shown && t - d->lastOn < 150);
    return d->shown;
}
static inline int GsReason(uint32_t known, uint32_t on) {
    if (on & N3GS_LOADING) return N3GS_REASON_LOADING;
    if (on & N3GS_MENU) return N3GS_REASON_MENU;
    if (on & N3GS_PAUSED) return N3GS_REASON_PAUSED;
    return (known & (N3GS_LOADING | N3GS_MENU)) == (N3GS_LOADING | N3GS_MENU) ? N3GS_REASON_NONE : N3GS_REASON_UNKNOWN;
}
// Fills known / on / reason / stop_flags / input_blocks / control_mask of *o. An unreadable signal counts as off inside the
// debounce (as before) and is left out of `known`.
static inline void GsStep(GsMem* m, const GsIn* in, uint32_t mask, uint64_t t, N3GameState* o) {
    uint32_t known = 0, on = 0;
    if (in->flagsOk && in->frame != m->lastFrame) { m->lastFrame = in->frame; m->frameAdvAt = t; }
    const int cand = in->flagsOk && (in->flags & mask) && !(in->flags & GS_STOP_HARD & ~mask) && t - m->frameAdvAt < 300;
    if (!cand) { m->pauseSince = 0; m->paused = 0; }
    else {
        if (!m->pauseSince) m->pauseSince = t;
        if (t - m->pauseSince >= 250) m->paused = 1;
    }
    const int menuNow = in->menuOk && in->menuNow, ctlNow = in->ctlOk && (in->ctlMask & 1u);
    const int menu = GsDebounce(&m->menu, menuNow, t), ctl = GsDebounce(&m->ctl, ctlNow, t);
    if (in->flagsOk) known |= N3GS_PAUSED | N3GS_LOADING;
    if (in->menuOk) known |= N3GS_MENU | N3GS_MENU_NOW;
    if (in->ctlOk) known |= N3GS_CONTROL_OFF | N3GS_CONTROL_NOW;
    if (in->blocks >= 0) known |= N3GS_STICK_SCREEN;
    if (menu) on |= N3GS_MENU;
    if (m->paused) on |= N3GS_PAUSED;
    if (in->flagsOk && (in->flags & N3GS_STOP_LOADING)) on |= N3GS_LOADING;
    if (ctl) on |= N3GS_CONTROL_OFF;
    if (menuNow) on |= N3GS_MENU_NOW;
    if (ctlNow) on |= N3GS_CONTROL_NOW;
    if (in->blocks > 0 && in->stickBlock) on |= N3GS_STICK_SCREEN;
    known |= on;  // a signal lost a moment ago is still on until its debounce ends
    o->known = known;
    o->on = on;
    o->reason = GsReason(known, on);
    o->stop_flags = in->flagsOk ? (int32_t)in->flags : -1;
    o->input_blocks = in->blocks;
    o->control_mask = in->ctlOk ? in->ctlMask : 0;
}
static inline void GsUnknown(N3GameState* o) {
    memset(o, 0, sizeof *o);
    o->reason = N3GS_REASON_UNKNOWN;
    o->stop_flags = o->input_blocks = -1;
}

// ---- the search ----
// Before the game code is decrypted nothing matches. Each round looks for one site (another one every time, so one that is gone on a
// new version cannot hold up the rest); after the first hit every site is looked for, until two rounds in a row agree.
typedef struct { int round, lastFound; } GsSearch;
static inline int GsSearchProbe(const GsSearch* s, int n) { return s->round % n; }
// found = sites matched in a full pass; returns 1 when the result is final
static inline int GsSearchDone(GsSearch* s, int found, int n) {
    const int same = found > 0 && found == s->lastFound;
    s->lastFound = found;
    return found >= n || same;
}
#endif
