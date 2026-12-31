// the Return object is the game's own mission clear gadget (type 0x353). Its native
// interact opens 'This will end the mission. Proceed?'. None of the game-side blockers (12A1F80 / 1DAE4E0 / 1DB58B0 / 348274) ever fired in
// any log, so hiding the pad buttons from the game was the only thing that kept the native box away. With the boss alive (Practice /
// Stand still, ReturnGateAlways) that mask covered only ReturnGateRadius 110 u, less than the native interact reach (the idle path uses
// ReturnGateMaskRadius 400 u, 5/5 ours-only in selftest 10106). An A at the edge reached the game and the native box opened. The next A
// (meant to answer it) fell inside 110 u: we hid it from the game and our raw-A read opened our page on top, every time = stuck.
//
// One gate zone for every mode now (pure logic here, unit-tested in tests/gate_zone_test.c):
//  - inside the zone (or while our page is open, or holdMs after leaving it) the face buttons are hidden from the game (GZ_MASK);
//  - an open button that goes down inside the zone opens our page at once (GZ_OPEN), however long it stays down (the user, 12-25: one press, no
//    holding; before it was a tap of 350 ms at most, and a longer press did nothing). A button that was down before the object was there, or before the
//    player came near, opens nothing until it was up once; the menu keeps it hidden from the game until then;
//  - safety net: while a native modal (end-mission box) is up, nothing is masked and nothing is opened (GZ_NATIVE = it just appeared),
//    so the player can always answer the game's box; the caller also closes our menu then.
#pragma once
#include <stdint.h>

#define GZ_RUSH_OPEN_U 160.0f  // after a Boss Rush: this near the object a tap opens our page
enum { GZ_MASK = 1, GZ_OPEN = 2, GZ_NATIVE = 8 };
typedef struct { int seen, bWas, nativeWas; uint32_t tNear, tOpen; } GzState;

// may: a press here may open the page. btn: the button as the hand holds it, wherever the player is
static int GzStep(GzState* s, uint32_t now, int inZone, int may, int page, int nativeOpen, int btn, int holdMs) {
    int out = 0;
    if (!s->seen) { s->seen = 1; s->bWas = btn; }
    if (nativeOpen) {
        if (!s->nativeWas) out |= GZ_NATIVE;
        s->nativeWas = 1; s->tNear = 0; s->bWas = btn;
        return out;
    }
    s->nativeWas = 0;
    if (inZone || page) s->tNear = now ? now : 1;
    if (inZone || page || (s->tNear && now - s->tNear < (uint32_t)holdMs)) out |= GZ_MASK;
    if (btn && !s->bWas && inZone && may && !page && (!s->tOpen || now - s->tOpen > 800)) { s->tOpen = now ? now : 1; out |= GZ_OPEN; }
    s->bWas = btn;
    return out;
}
