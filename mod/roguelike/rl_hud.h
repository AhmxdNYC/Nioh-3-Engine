// rl_hud.h - Roguelike: the HUD of a fight (rl_show_draw.h) and the end card (a choice as every other) in the mod's overlay layer. The choice picture has the same layer: only one of the three is ever
// up. The end card waits for New run or Leave (after a death he stands in the arena meanwhile: kRlRest); everything it offers is on the page too. The worker, after RlTick. Included inside the mod's namespace, after rl_records.h.
#pragma once

struct RlShown { std::vector<uint32_t> px; bool up = false; RlHudPic hud{}; int W = 0, H = 0, scale = 0; } g_shown;
struct RlCard { uint32_t seen = 0; bool open = false, opened = false; char said[72] = ""; } g_card;
bool (*g_rlEndCopy)(char* say, int cap) = nullptr;  // rl_share.h: the ended run as a code on the clipboard; nullptr = no codes here, then no such row

void RlHide() {
    if (g_shown.up && !g_pkUp && g_overlay && g_overlay->layer_hide) g_overlay->layer_hide(RUN_CARDS_LAYER);  // the choice picture is in this layer now: it stays
    g_shown.up = false; g_shown.W = 0;
}
void RlShow(const RlHudPic& p, int scale, int x1000, int y1000) {  // x1000: the right edge
    const HWND game = GetForegroundWindow(); RECT c;
    if (!game || !GetClientRect(game, &c) || c.right < 640 || c.bottom < 360) return;
    RlShown& s = g_shown;
    const int H = (c.bottom * 16 > c.right * 9 ? c.right * 9 / 16 : c.bottom) * scale / 100, w = PkPx(kRlHudW, H), h = PkPx(RlHudTall(p), H);
    int x = N3PlaceAnchor(c.right, x1000, 0) - w, y = N3PlaceAnchor(c.bottom, y1000, 0);
    x = x > c.right - w ? c.right - w : x; x = x < 0 ? 0 : x; y = y > c.bottom - h ? c.bottom - h : y; y = y < 0 ? 0 : y;
    const bool draw = !s.up || s.W != c.right || s.H != c.bottom || s.scale != scale || memcmp(&p, &s.hud, sizeof p);
    if (draw) { s.px.assign((size_t)w * h, 0); if (!RlPaintHud(s.px.data(), w, h, H, p)) return; s.hud = p; }
    s.up = g_overlay->layer_set(RUN_CARDS_LAYER, x, y, w, h, c.right, c.bottom, draw ? s.px.data() : nullptr, w * 4, 1.f) != 0;
    s.W = c.right; s.H = c.bottom; s.scale = scale;
}
bool RlCanDraw() { return g_overlay && g_overlay->layer_set && g_overlay->layer_live && g_overlay->layer_live(); }
void RlHudFill(RlHudPic& p) {
    const RlRun& g = g_rl; char t[32]; const int left = rl::LeftNow(g.f);
    snprintf(p.room, sizeof p.room, "Room %d", g.r.room + 1);
    n3run::TimeText(g.runMs / 1000 * 1000, t, sizeof t); if (char* dot = strchr(t, '.')) *dot = 0;
    snprintf(p.time, sizeof p.time, "%s", t);
    rl::RoomTitle(g.r.now, p.title, sizeof p.title);
    snprintf(p.left, sizeof p.left, "%d left      Act %d      %d boss%s down", left, rl::LoopOf(g.r) + 1, g.r.bosses, g.r.bosses == 1 ? "" : "es");
    const std::string all = RunCardsList(true); int more = 0;  // its first line is the score of a Boss Rush
    for (size_t at = all.find('\n'); at != std::string::npos;) {
        const size_t e = all.find('\n', at + 1);
        if (p.n < 7) snprintf(p.line[p.n++], sizeof p.line[0], "%s", all.substr(at + 1, e == std::string::npos ? e : e - at - 1).c_str()); else ++more;
        at = e;
    }
    if (more) snprintf(p.line[p.n++], sizeof p.line[0], "and %d more", more);
    if (rhythm::Has(g.rhythm, g.tier) && p.n < (int)(sizeof p.line / sizeof p.line[0])) snprintf(p.line[p.n++], sizeof p.line[0], "%s", rhythm::kShort);
}
PkView RlEndView() {  // after a run, in the look of every other choice
    const RlEndInfo& e = g_rl.end; char t[32], b[32], best[64] = "", ct[8];
    PkView v = RunPickBlank(); v.half = 1;
    if (g_recNote.no == e.no) {
        if (g_recNote.best) snprintf(best, sizeof best, ". New best!");
        else if (g_recNote.rec.rooms) snprintf(best, sizeof best, ". Best: %d in %s", g_recNote.rec.rooms, n3run::TimeText((uint64_t)g_recNote.rec.ms, b, sizeof b));
    }
    snprintf(v.head, sizeof v.head, "%s", e.died ? "You died" : "The run is over");
    snprintf(v.next, sizeof v.next, "%d room%s, %d boss%s, %s%s", e.rooms, e.rooms == 1 ? "" : "s", e.bosses, e.bosses == 1 ? "" : "es", n3run::TimeText(e.ms, t, sizeof t), best);
    v.face[0].icon = n3run::kIcDice; v.face[1].icon = n3run::kIcGate; v.face[1].kind = n3run::kPkPlain;
    snprintf(v.face[0].name, sizeof v.face[0].name, "New run"); snprintf(v.face[0].text, sizeof v.face[0].text, "%s", RlHere(RlCfgCls(RlCfgGet())) ? "Starts right here." : "Starts by itself when your character is loaded again."); snprintf(v.face[0].tag, sizeof v.face[0].tag, "New");
    snprintf(v.face[1].name, sizeof v.face[1].name, "Back to my character"); snprintf(v.face[1].text, sizeof v.face[1].text, "Your own gear and level, as before."); snprintf(v.face[1].tag, sizeof v.face[1].tag, "Leave");
    if (g_rlEndCopy) {
        v.face[2].icon = n3run::kIcUp; v.face[2].kind = n3run::kPkPlain; snprintf(v.face[2].name, sizeof v.face[2].name, "Copy code"); snprintf(v.face[2].tag, sizeof v.face[2].tag, "Share");
        snprintf(v.face[2].text, sizeof v.face[2].text, "%s", g_card.said[0] ? g_card.said : "For a friend: the same run to try, and how far you came.");
    }
    if (!e.died && e.why[0]) { snprintf(v.list, sizeof v.list, "%s", e.why); if (v.list[0] >= 'a' && v.list[0] <= 'z') v.list[0] = (char)(v.list[0] - 32); }
    else if (e.assist) snprintf(v.list, sizeof v.list, "With help from Training: it has a record of its own");
    snprintf(v.score, sizeof v.score, "%s, %s%s%s", rl::ClassAt(e.cls).name, brush::DiffName(e.tier), rhythm::Has(e.rhythm, e.tier) ? ", " : "", rhythm::Has(e.rhythm, e.tier) ? rhythm::kShort : "");
    snprintf(v.foot, sizeof v.foot, "Run code %s", rl::CodeText(e.cls, e.code, ct));
    return v;
}
void RlCardClose() { if (g_card.opened) RunPickClose(); g_card.open = g_card.opened = false; }
// The end card: from a moment after the run until it is answered. It goes by itself when the player plays on.
bool RlCardTick(uint64_t now) {
    const RlEndInfo& e = g_rl.end;
    if (e.no != g_card.seen) { g_card.seen = e.no; g_card.said[0] = 0; RlCardClose(); g_card.open = e.have && (e.died || e.rooms > 0); }
    if (!g_card.open) return false;
    if (!On() || RlBusy(g_rl.state) || RlOtherRun() || (g_rl.state == kRlOff && now - g_rl.since > 12000)) { RlCardClose(); return false; }
    if (now - e.at < (e.died ? 1200u : 300u)) return false;
    if (!g_card.opened) { g_card.opened = true; RunPickOpened(now, g_rlEndCopy ? 3 : 2); }
    const int got = RunPickInput(now);
    if (got == kSawAway || got == kSawNoOverlay) { PkHide(); g_pkPad.seen = false; return false; }
    if (got == 2) { if (g_rlEndCopy) g_rlEndCopy(g_card.said, sizeof g_card.said); RunPickOpened(now, 3); g_pkPad.sel = 2; return true; }  // the card stays
    if (got >= 0) {
        Log(RL_OWNER ": end card: %s", got ? "leave" : "new run");
        if (!got) { const RlCfg c = RlCfgGet(); RlAskAgain(true, c.code, RlCfgCls(c), RlCfgArm(c, 0), RlCfgArm(c, 1), c.tier); }
        else if (g_rl.state == kRlRest) RlAskLeave();
        RlCardClose();
        return false;
    }
    PkView v = RlEndView();
    RunPickShow(v);
    return true;
}
void RlHudTick(uint64_t now) {
    const RlCfg c = RlCfgGet();
    if (RlCardTick(now)) return;
    if (g_pkUp || !c.hud || g_rl.state != kRlFight || !RlCanDraw()) { RlHide(); return; }
    RlHudPic p{}; RlHudFill(p);
    RlShow(p, c.scale, c.x, c.y);
}
