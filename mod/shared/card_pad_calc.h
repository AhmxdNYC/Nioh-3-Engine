// card_pad_calc.h - who has A and the D-pad while a result card is up: the card, until a new fight begins. Then the game gets them back for
// good (for this card), and while that fight is on the card does not listen to them either. Style Meter's result card and Boss Rush's end
// card. A card appears right after a fight, so nothing that still belongs to that fight may count: the bosses that stand when it opens, a
// hit from or on somebody dead (common/card_fight.h drops those), a combo or a button that goes on. Pure C: tests/card_pad_test.cpp.
#ifndef N3_CARD_PAD_CALC_H
#define N3_CARD_PAD_CALC_H
#include <stdint.h>
#include <string.h>
#include "result_card.h"

#define N3CARD_PAD_A 0x1000
#define N3CARD_PAD_DPAD 0x000F
#define N3CARD_PAD_MINE (N3CARD_PAD_A | N3CARD_PAD_DPAD)
#define N3CARD_CALM_MS 500    // the player stood without an attack or a dodge this long: the next one is a new one
#define N3CARD_FIGHT_MS 8000  // a fight without a boss is over when nobody was hit for this long

// what the mods know now (common/card_fight.h asks the tools)
typedef struct N3CardFightNow {
    int known;        // the tools that see a fight are there. 0 = the card takes no button from the game at all
    uint32_t starts;  // boss fights begun so far (the game's boss bar opened)
    int boss, hud;    // bosses that stand now / those of them on the game's own boss bar
    uint32_t hits;    // hits so far between the player and somebody alive, given or taken
    int own;          // the caller itself knows that a new fight is on
    int attack, dodge;  // the player's move now: an attack that opened its hit window / a dodge
    int held;         // any button or trigger is down
} N3CardFightNow;

enum { N3CARD_KEEPS = 0, N3CARD_FIGHT, N3CARD_HIT, N3CARD_ATTACK, N3CARD_DODGE };
typedef struct N3CardPad {
    int why;                   // N3CARD_*: not 0 = given back to the game, for the rest of this card
    int fight;                 // given back and the fight is on: the card does not listen
    int init, calm, sawUp, stale, bossMin, hudMin;
    uint32_t starts, hits;
    double calmT, actT;
} N3CardPad;
static inline void N3CardPadOpen(N3CardPad* p) { memset(p, 0, sizeof *p); }  // a new card

// One look, openedAt = when the card came up.
static inline void N3CardPadStep(N3CardPad* p, const N3CardFightNow* s, double now, double openedAt) {
    const int move = s->attack || s->dodge;
    int why = N3CARD_KEEPS;
    if (!p->init) {
        p->init = 1; p->starts = s->starts; p->hits = s->hits; p->bossMin = s->boss; p->hudMin = s->hud; p->calmT = -1; p->actT = -1e18;
    }
    if (s->boss < p->bossMin) p->bossMin = s->boss;
    if (s->hud < p->hudMin) p->hudMin = s->hud;
    if (!s->held) p->sawUp = 1;
    if (!p->calm) {
        if (move || !p->sawUp) p->calmT = -1;
        else if (p->calmT < 0) p->calmT = now;
        else if (now - p->calmT >= N3CARD_CALM_MS) p->calm = 1;
    }
    if (s->own || s->starts != p->starts || s->boss > p->bossMin) why = N3CARD_FIGHT;
    else if (s->hits != p->hits) why = N3CARD_HIT;
    else if (move && p->calm && now - openedAt >= N3CARD_ARM_MS) why = s->attack ? N3CARD_ATTACK : N3CARD_DODGE;
    if (!p->why) p->why = why;
    if (s->hits != p->hits || (move && p->why && s->boss > 0)) p->actT = now;
    p->hits = s->hits;
    p->fight = p->why && (s->own || s->hud > p->hudMin || now - p->actT < N3CARD_FIGHT_MS);
}
// 1 = the game must not get A and the D-pad now. up = the card is on screen and not closed.
static inline int N3CardPadHides(const N3CardPad* p, const N3CardFightNow* s, int up) { return up && s->known && !p->why; }
// The pad's buttons as the card may use them: none during a fight, and none that is still held from it.
static inline uint16_t N3CardPadFor(N3CardPad* p, uint16_t buttons) {
    if (p->fight) p->stale = 1;
    else if (!(buttons & N3CARD_PAD_MINE)) p->stale = 0;
    return p->stale ? 0 : buttons;
}
static inline const char* N3CardPadWhy(const N3CardPad* p) {
    static const char* const t[] = {"", "a new fight began", "a hit with a living enemy", "the player attacks", "the player dodges"};
    return t[p->why];
}
#endif
