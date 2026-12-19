// result_card.h - the result card's pop-up timing and its dismiss rule, shared by Style Meter's fight result card
// (style_meter/style_meter_game.h SrCardTick) and Boss Rush's Cleared / Defeated card (boss_rematch/bossrush/bossrush_hud.h).
// 2.0.16-test11 (user 02:14: the Boss Rush card should pop up and dismiss like the Style Meter results page, the same code, not a copy).
// Pure C (no Windows): tests/result_card_test.c and Nioh3BossRematch/tests/boss_rush_test.cpp. The confirm button read is
// common/card_confirm.h (A on any pad, Enter on the keyboard).
#ifndef N3_RESULT_CARD_H
#define N3_RESULT_CARD_H

#define N3CARD_FADE_IN_MS 250
#define N3CARD_FADE_OUT_MS 350
#define N3CARD_ARM_MS 800  // a confirm press counts only after the card has been up this long (button mashing at the kill)
#define N3CARD_SHOW_MS_DEF 0  // Nioh3Training.ini [StyleMeter] ResultShowMs default: 0 = the card stays until confirm

// [StyleMeter] ResultShowMs: 0 = until confirm; 2000 .. 600000 = also hides after that many ms; anything else = the default
static inline int N3CardShowMsClamp(int v) { return v != 0 && (v < 2000 || v > 600000) ? N3CARD_SHOW_MS_DEF : v; }

// Card opacity 0..1 at ageMs. showMs <= 0: no timeout. closeMs >= 0: ms since the player closed it (fades out).
static inline float N3CardAlpha(double ageMs, int showMs, double closeMs) {
    if (ageMs < 0) return 0.f;
    float a = ageMs < N3CARD_FADE_IN_MS ? (float)(ageMs / N3CARD_FADE_IN_MS) : 1.f;
    if (showMs > 0) { if (ageMs >= showMs) return 0.f; if (ageMs > showMs - N3CARD_FADE_OUT_MS) { const float b = (float)((showMs - ageMs) / N3CARD_FADE_OUT_MS); if (b < a) a = b; } }
    if (closeMs >= 0) { if (closeMs >= N3CARD_FADE_OUT_MS) return 0.f; const float b = 1.f - (float)(closeMs / N3CARD_FADE_OUT_MS); if (b < a) a = b; }
    return a;
}
// Confirm press edge: down now, up on the previous poll, and the button was seen released since the card came up.
static inline int N3CardConfirmEdge(int down, int* wasDown, int* sawUp) {
    const int edge = down && !*wasDown && *sawUp;
    if (!down) *sawUp = 1;
    *wasDown = down; return edge;
}
// One card's dismiss state.
typedef struct N3CardState { double t0, closeT; int closed, wasDown, sawUp; } N3CardState;
// a new card is up at `now`: a button held from before it (the kill, the last hit) must be released first
static inline void N3CardOpen(N3CardState* c, double now) { c->t0 = now; c->closeT = -1e18; c->closed = 0; c->wasDown = 1; c->sawUp = 0; }
// one poll: canPress = the card is on screen and the game takes input (focused, not loading, no menu over it); down = confirm held.
// Returns 1 when this press closed the card (armed: up N3CARD_ARM_MS, a fresh press).
static inline int N3CardPoll(N3CardState* c, double now, int canPress, int down) {
    if (!c->closed && canPress && now - c->t0 >= N3CARD_ARM_MS) {
        if (N3CardConfirmEdge(down, &c->wasDown, &c->sawUp)) { c->closed = 1; c->closeT = now; return 1; }
    } else if (!c->closed) c->wasDown = 1;  // a press must start while the card is up and armed
    return 0;
}
// the card's opacity now (showMs: the timeout, <= 0 = until confirm)
static inline float N3CardAlphaNow(const N3CardState* c, double now, int showMs) { return N3CardAlpha(now - c->t0, showMs, c->closed ? now - c->closeT : -1.0); }
// the card is gone: closed and faded out, or timed out
static inline int N3CardGone(const N3CardState* c, double now, int showMs) {
    return (c->closed && now - c->closeT >= N3CARD_FADE_OUT_MS) || (showMs > 0 && now - c->t0 >= showMs);
}
#endif
