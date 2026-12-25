// style_soul.h - one Style Meter bonus per soul core used, however it was started (SoulCorePts). Pure, no game access.
// Test: stylemeter/tests/style_soul_test.c. Fed once per frame by stylemeter.c SmSoulTick.
//
// A use shows up to three signs, and any of them can be missing:
//   action  the player's seal throw 0x28FD / 0x28B4 (standing) / 0x28B2 (running) / 0x28B6 (cores that call a human) goes on to 0x28FB / 0x28AF.
//           Some cores start with 0x28FB; a crouched throw lasts one frame and goes back to the crouch (0x82A) with no 0x28FB.
//   drop    a d-pad item's count falls by one. Training's infinite soul cores can put it back before we look.
//   form    Soul Cores starts a form (its form tick changes). It may use no item, and comes up to ~8 s late on a cold load.
// One throw is one use at most, so later signs of a paid throw pay nothing. A drop without a throw (sold, dropped, offered, another item)
// is no use. A throw cut off at once (crouch cancel, a hit) is no use either, unless the item was gone by then. A transformation with no
// seal throw and no Soul Cores form shows none of the signs.
#ifndef N3_STYLE_SOUL_H
#define N3_STYLE_SOUL_H
#include <stdint.h>
#include "../common/seal_acts.h"
#define SS_DROP_MS 2000       // a drop belongs to the throw until this long after the throw action
#define SS_CUT_DROP_MS 300    // ... and after a cut throw only this long (the count is read a little late)
#define SS_CUT_FORM_MS 1000   // a form this long after a cut throw's start comes from a real yokai, not from the throw action
#define SS_FORM_WAIT_MS 9000  // a form this late still belongs to the last throw (cold load)
#define SS_FORM_JOIN_MS 500   // a form seen just before its own throw action
#define SS_FORM_GAP_MS 1500   // two form starts closer than this are one
#define SS_JOIN_MS 300        // 0x28FB again this soon is the same throw
typedef struct SmSoul {
    uint32_t act, pre;                 // last action / the action before the throw
    uint32_t t0, tFam, tForm, tick;    // throw start / last frame in a throw action / last form start seen / Soul Cores' tick of it
    uint8_t open, fd, cont, cut, paid, form, hold, formSeen;  // open: a throw is known; fd: it began with the standing throw; hold: a form waits for the throw's end
} SmSoul;
static inline int SmSoulStart(uint32_t a) { return N3SealThrow(a) || a == 0x28B2 || a == 0x28B6; }
static inline int SmSoulCont(uint32_t a) { return N3SealGoesOn(a); }
static inline int SmSoulPay(SmSoul* s) { if (s->paid) return 0; s->paid = 1; return 1; }
// 1 while a drop could still decide the current throw: the caller reads the counts every frame then.
static inline int SmSoulWatch(const SmSoul* s, uint32_t now) { return s->open && !s->paid && now - s->tFam < SS_DROP_MS; }
// now: GetTickCount ms. act: the player's action id. drop: some item count fell by one since the last call. tick: Soul Cores' form tick
// (GetTickCount, 0 = none). Returns the number of new uses (0 or 1).
static inline int SmSoulStep(SmSoul* s, uint32_t now, uint32_t act, int drop, uint32_t tick) {
    int n = 0;
    if (act != s->act) {
        const int same = s->open && now - s->tFam < SS_JOIN_MS;
        if (SmSoulStart(act) || (act == 0x28FB && !SmSoulStart(s->act) && !same)) {
            const int joined = s->formSeen && !s->open && now - s->tForm < SS_FORM_JOIN_MS;
            s->open = 1; s->pre = s->act; s->t0 = s->tFam = now; s->fd = (uint8_t)N3SealThrow(act);
            s->cont = s->cut = s->hold = 0; s->paid = s->form = (uint8_t)joined;
        } else if (s->open && s->fd && !s->cont && N3SealThrow(s->act) && !SmSoulCont(act)) {
            s->cut = act != 0x82A && act != s->pre;  // back to the crouch / the same move = a throw that only lasts a frame
        }
        s->act = act;
    }
    if (s->open && (SmSoulStart(act) || SmSoulCont(act))) {
        if (SmSoulCont(act) && now - s->tFam < SS_JOIN_MS) { s->cont = 1; s->cut = 0; n += SmSoulPay(s); }
        s->tFam = now;
    }
    if (drop && s->open && now - s->tFam < (uint32_t)(s->cut ? SS_CUT_DROP_MS : SS_DROP_MS)) n += SmSoulPay(s);
    if (tick && tick != s->tick) {
        s->tick = tick;
        if (now - tick < 2000) {
            const int again = s->formSeen && now - s->tForm < SS_FORM_GAP_MS;
            s->formSeen = 1; s->tForm = now;
            if (s->open && now - s->t0 >= SS_FORM_WAIT_MS) s->open = 0;
            if (!s->open) n += !again;
            else if (!s->form) { s->form = 1; s->hold = !s->paid; }
            else if (!again) n += 1;
        }
    }
    if (s->hold && !(s->fd && !s->cont && N3SealThrow(act))) {  // the throw action is over: was it cut off?
        s->hold = 0;
        if (!s->cut || now - s->t0 >= SS_CUT_FORM_MS) n += SmSoulPay(s);
        else s->form = 0;  // the form of a cut throw; a yokai that still comes starts another one
    }
    return n > 0;
}
#endif
