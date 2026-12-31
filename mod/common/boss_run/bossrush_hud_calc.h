// bossrush_hud_calc.h - Boss Rush HUD snapshot: the run (bossrush_run_calc.h) -> N3RushHud (../shared/rush_hud_abi.h), which the overlay
// draws into the game's frame (overlay/osd/rushhud.h). Also the HUD position keys of the saved settings. Pure: tests/boss_rush_test.cpp.
// The driver (bossrush_driver.h RushPublish) sends it through the overlay service's card() every tick.
#pragma once
#include <cstdio>
#include <cstring>
#include <string>
#include "bossrush_run_calc.h"
#include "../../shared/rush_hud_abi.h"
#include "../../shared/result_card.h"  // 2.0.16-test11: Style Meter's result card timing and dismiss rule (the same code)
#include "../../shared/hud_place.h"    // 2.0.16-test11: Style Meter's place / size rule (its menu rows' steps, the meter's anchor)

namespace brush {

// ---- the end card (user 02:14: the Cleared / Defeated card pops up and is dismissed like the Style Meter results page) ----
// Style Meter's own rule (shared/result_card.h): a 250 ms fade in, a confirm press (A / Enter, common/card_confirm.h) armed after 800 ms
// closes it with a 350 ms fade out. It always times out, and it closes at once when something new begins (bossrush_end_calc.h EndScene):
// in 2.0.28 it had no timeout and stayed over the next fight.
constexpr int kEndCardMs = 12000;  // [BossRush] ResultShowMs 0 or missing
struct EndCard {
    N3CardState st{};
    bool open = false;
    int showMs = 0;
    uint64_t deadline = 0;
};
inline int EndCardShowMs(int ini) { const int v = N3CardShowMsClamp(ini); return v > 0 ? v : kEndCardMs; }
inline void EndCardOpen(EndCard& e, uint64_t now, int showMs) {
    N3CardOpen(&e.st, (double)now);
    e.open = true; e.showMs = EndCardShowMs(showMs);
    e.deadline = now + (uint64_t)e.showMs;
}
// the card is up until then (the HUD's summaryUntil, RushCardHold): the deadline, or the end of the fade after a confirm
inline uint64_t EndCardUntil(const EndCard& e) {
    if (!e.open) return 0;
    if (e.st.closed) { const uint64_t f = (uint64_t)e.st.closeT + N3CARD_FADE_OUT_MS; return f < e.deadline ? f : e.deadline; }
    return e.deadline;
}
// one tick: canPress = the card is on screen and the game takes input; down = confirm held. true = this press closed the card.
inline bool EndCardTick(EndCard& e, uint64_t now, bool canPress, bool down) {
    if (!e.open) return false;
    const bool hit = N3CardPoll(&e.st, (double)now, canPress ? 1 : 0, down ? 1 : 0) != 0;
    if (now >= EndCardUntil(e)) e.open = false;
    return hit;
}
// its opacity now, 0 .. 1000
inline int EndCardAlphaPermille(const EndCard& e, uint64_t now) {
    if (!e.open || now >= EndCardUntil(e)) return 0;
    return (int)(N3CardAlphaNow(&e.st, (double)now, e.showMs) * 1000.f + 0.5f);
}

// ---- 2.0.16-test11 the mid-run HUD's place and size (user 02:28: movable like the Style Meter display, the same system) ----
// Nioh3BossRematch.ini [BossRush] HudX / HudY (per mille of the game window: the HUD's right edge / top) and HudScale (%, the 'Style
// meter size' steps). The menu rows step them exactly as the Style meter left/right, up/down and size rows (N3PlaceStep / N3StepList);
// The overlay places the HUD with N3PlaceAnchor (overlay/rushhud_calc.h).
// test12 (user 02:43 'I also put the hud in default spot I'm choosing for people'): the default place is the user's own, read from the
// installed Nioh3BossRematch.ini [BossRush] HudX=990 HudY=200 HudScale=100 (02:44): a missing key, -1 (the old 'default') and A on a
// row all mean this place.
constexpr int kHudDefX = 990, kHudDefY = 200, kHudDefScale = 100;
struct HudPlace { int x = kHudDefX, y = kHudDefY, scale = kHudDefScale; };
inline int HudPlaceClamp(int v, int def) { return v < 0 ? def : v > 1000 ? 1000 : v; }
inline int HudScaleClamp(int v) { static const int st[] = N3_SIZE_STEPS; return v <= 0 ? kHudDefScale : v < st[0] ? st[0] : v > 200 ? 200 : v; }
// one Left / Right step of HudX (axis 0) / HudY (axis 1) / HudScale (axis 2); A (dir 0) on a place row = back to the default place
inline HudPlace HudPlaceStep(HudPlace p, int axis, int dir) {
    static const int sizes[] = N3_SIZE_STEPS;
    if (axis == 2) { p.scale = dir ? N3StepList(sizes, p.scale, dir) : kHudDefScale; return p; }
    int& v = axis ? p.y : p.x;
    const int def = axis ? kHudDefY : kHudDefX;
    v = !dir ? def : N3PlaceStep(v < 0 ? def : v, dir);
    return p;
}
inline void HudPlaceText(int v, int def, char* b, size_t n) { char t[24]; N3PlaceText(v < 0 ? def : v, t, sizeof t); snprintf(b, n, "%s%s", t, v < 0 || v == def ? " (default)" : ""); }

// ---- position (settings hud_pos=left|right|top) ----
inline const char* HudPosKey(int p) { return p == N3HUD_POS_RIGHT ? "right" : p == N3HUD_POS_TOP ? "top" : "left"; }
inline const char* HudPosName(int p) { return p == N3HUD_POS_RIGHT ? "Right" : p == N3HUD_POS_TOP ? "Top centre" : "Left"; }
inline int HudPosParse(const std::string& v, int def) {
    for (int p = 0; p < N3HUD_POS_COUNT; ++p) if (v == HudPosKey(p)) return p;
    return def;
}
inline int HudPosStep(int p, int dir) { return ((p + (dir < 0 ? N3HUD_POS_COUNT - 1 : 1)) % N3HUD_POS_COUNT + N3HUD_POS_COUNT) % N3HUD_POS_COUNT; }

// ---- the snapshot ----
struct HudInputs {
    bool on = true;              // settings: HUD on
    int pos = N3HUD_POS_LEFT;    // settings: where
    uint64_t summaryUntil = 0;   // the end-of-run card shows until then
    const char* wait = "";       // the gate the queued boss waits on ("" = none)
    int speedPct = 0;            // Training's live boss speed (0 = unknown)
    const char* speedEvent = ""; // its event name ("" = none)
    const char* note = "";       // the end card's small line ("New best!", bossrush_records.h; "" = none)
    int alphaPermille = 1000;    // the end card's opacity (EndCardAlphaPermille)
    const char* style = "";      // the end card's Style line (bossrush_style_calc.h StyleLine; "" = none)
    const char* name = "";       // the mode's name (BR_NAME), the HUD's tag in capitals ("" = Boss Rush)
    const char* picks = "";      // the run's cards, one a line ("" = none)
    HudPlace place;              // test11: the mid-run HUD's place / size ([BossRush] HudX / HudY / HudScale)
};
inline int HudSplitState(const Run& r, int i) {
    const Entry& x = r.e[(size_t)i];
    if (x.cleared) return N3HUD_SPLIT_CLEARED;
    if (x.deaths) return N3HUD_SPLIT_DIED;
    if (r.Active() && i == r.cur) return N3HUD_SPLIT_CURRENT;
    return N3HUD_SPLIT_PENDING;
}
inline int HudOutcome(Outcome o) { return o == kCleared ? N3HUD_OUT_CLEARED : o == kDiedEnd ? N3HUD_OUT_DIED : N3HUD_OUT_ENDED; }
inline int HudPhase(Phase p) { return p == kQueued ? N3HUD_QUEUED : p == kStarting ? N3HUD_STARTING : N3HUD_FIGHTING; }
// 2.0.16-test8: Style Meter keeps its per-fight result cards while this is true: the run is live, or it is over and its end card is still
// up. The HUD's on / off setting does not matter.
inline bool RushCardHold(const Run& r, uint64_t now, uint64_t summaryUntil) { return r.Active() || (r.phase == kDone && now < summaryUntil); }
// the cards for the HUD: whole lines only; the last one says how many more there are
inline void PicksFit(const char* s, char* out, int cap) {
    const int len = (int)strlen(s);
    if (len < cap) { memcpy(out, s, (size_t)len + 1); return; }
    int at = 0;  // the end of the last line that leaves room for "and 99 more"
    for (int i = 0; i < cap - 14; ++i) if (s[i] == '\n') at = i;
    int more = 0; for (int i = at; i < len; ++i) more += s[i] == '\n';
    snprintf(out, (size_t)cap, "%.*s\nand %d more", at, s, more);
}
// fills h; false = nothing to show (HUD off, no run, or the card's time is over): send mode HIDE
inline bool FillHud(const Run& r, uint64_t now, const HudInputs& in, N3RushHud& h) {
    memset(&h, 0, sizeof h);
    h.size = sizeof h; h.version = N3RUSHHUD_VERSION; h.mode = N3HUD_HIDE;
    h.pos = in.pos >= 0 && in.pos < N3HUD_POS_COUNT ? in.pos : N3HUD_POS_LEFT;
    h.placeX = HudPlaceClamp(in.place.x, kHudDefX); h.placeY = HudPlaceClamp(in.place.y, kHudDefY); h.scalePct = HudScaleClamp(in.place.scale);
    const bool summary = r.phase == kDone && now < in.summaryUntil && r.Total() > 0;
    if (!in.on || (!r.Active() && !summary)) return false;
    h.mode = summary ? N3HUD_SUMMARY : N3HUD_RUN;
    for (size_t i = 0; in.name && in.name[i] && i + 1 < sizeof h.tag; ++i) h.tag[i] = in.name[i] >= 'a' && in.name[i] <= 'z' ? (char)(in.name[i] - 32) : in.name[i];
    h.cur = r.cur; h.total = r.Total(); h.cleared = r.Cleared();
    h.infHp = r.infHp;
    h.runMs = (uint32_t)r.Elapsed(now); h.bossMs = (uint32_t)r.Segment(now);
    snprintf(h.diff, sizeof h.diff, "%s", r.diff.c_str());
    if (const Entry* e = r.Current()) snprintf(h.boss, sizeof h.boss, "%s", e->name.c_str());
    h.nSplits = r.Total() < N3RUSHHUD_MAX_SPLITS ? r.Total() : N3RUSHHUD_MAX_SPLITS;
    for (int i = 0; i < h.nSplits; ++i) {
        snprintf(h.split[i].name, sizeof h.split[i].name, "%s", r.e[(size_t)i].name.c_str());
        h.split[i].ms = (uint32_t)r.e[(size_t)i].splitMs;
        h.split[i].state = HudSplitState(r, i);
    }
    if (summary) {
        h.outcome = HudOutcome(r.outcome);
        snprintf(h.outcomeText, sizeof h.outcomeText, "%s", OutcomeText(r.outcome));
        if (r.outcome != kCleared) snprintf(h.status, sizeof h.status, "%s", r.why);
        snprintf(h.note, sizeof h.note, "%s", in.note ? in.note : "");
        snprintf(h.style, sizeof h.style, "%s", in.style ? in.style : "");
        h.alphaPermille = in.alphaPermille < 0 ? 0 : in.alphaPermille > 1000 ? 1000 : in.alphaPermille;
        return true;
    }
    PicksFit(in.picks ? in.picks : "", h.picks, (int)sizeof h.picks);
    h.phase = HudPhase(r.phase);
    const int secs = NextInSecs(r, now);
    const bool waiting = r.phase == kQueued && !secs && in.wait && in.wait[0];
    h.nextSecs = secs > 0 ? secs : waiting ? -1 : 0;
    if (waiting) snprintf(h.status, sizeof h.status, "%s", in.wait);
    if (r.phase == kFighting) {
        h.speedPct = in.speedPct;
        snprintf(h.speedEvent, sizeof h.speedEvent, "%s", in.speedEvent ? in.speedEvent : "");
    }
    return true;
}

}  // namespace brush
