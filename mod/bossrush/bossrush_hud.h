// bossrush_hud.h - Boss Rush HUD: the run -> N3RushHud (bossrush_hud_calc.h) -> the overlay service's card() (Menu & Overlay draws it into
// the game's frame, overlay/osd/rushhud.h). Boss Rush worker, every driver tick; nothing else draws the rush.
// Included by bossrush.cpp inside namespace bossrush (after bossrush_records.h, before bossrush_driver.h).
uint64_t g_rushSummaryUntil = 0;  // the end-of-run card shows until then (brush::EndCardUntil of g_rushEndCard)
brush::EndCard g_rushEndCard;     // 2.0.16-test11: the Cleared / Defeated card's pop-up / dismiss state (Style Meter's rule, shared/result_card.h)
N3CardPads g_rushEndPads;         // whether that card or the game has A and the D-pad (common/card_fight.h)
void RushCardPadOff() { N3CardPadsTick(&g_rushEndPads, "BossRush", 0, 0, 0, 0, 0); }
// test11: the mid-run HUD's place / size, Nioh3BossRush.ini [BossRush] HudX / HudY / HudScale (read once, written by the menu rows)
brush::HudPlace g_rushPlace;
bool g_rushPlaceRead = false;
const brush::HudPlace& RushPlace() {
    if (!g_rushPlaceRead) {
        g_rushPlaceRead = true;
        g_rushPlace.x = brush::HudPlaceClamp(IniInt(L"BossRush", L"HudX", brush::kHudDefX), brush::kHudDefX);
        g_rushPlace.y = brush::HudPlaceClamp(IniInt(L"BossRush", L"HudY", brush::kHudDefY), brush::kHudDefY);
        g_rushPlace.scale = brush::HudScaleClamp(IniInt(L"BossRush", L"HudScale", brush::kHudDefScale));
        Log("BossRush: HUD place x %d y %d (per mille; default %d / %d), size %d %% ([BossRush] HudX / HudY / HudScale)", g_rushPlace.x, g_rushPlace.y, brush::kHudDefX, brush::kHudDefY, g_rushPlace.scale);
    }
    return g_rushPlace;
}
void RushPlaceSave() {
    const wchar_t* ini = IniPath();
    if (!ini || !ini[0]) return;
    wchar_t b[16];
    swprintf(b, 16, L"%d", g_rushPlace.x); WritePrivateProfileStringW(L"BossRush", L"HudX", b, ini);
    swprintf(b, 16, L"%d", g_rushPlace.y); WritePrivateProfileStringW(L"BossRush", L"HudY", b, ini);
    swprintf(b, 16, L"%d", g_rushPlace.scale); WritePrivateProfileStringW(L"BossRush", L"HudScale", b, ini);
}
bool g_rushMenuOpen = false;      // our tab is open (the page provider): A is the menu's then, not the card's
// B8 (audit M23): the end card's own timeout, [BossRush] ResultShowMs in Nioh3BossRush.ini (0 = until confirm, the default; 2000 ..
// 600000 = also hides after that many ms; shared/result_card.h rules). It no longer reads Style Meter's key in Training's ini.
int RushCardShowMs() { return N3CardShowMsClamp(IniInt(L"BossRush", L"ResultShowMs", N3CARD_SHOW_MS_DEF)); }
// the game takes the confirm press: this process's window is in front, no mod menu, no game menu over the HUD (the overlay hides it then)
bool RushCardCanPress() {
    if (g_rushMenuOpen || (g_menuState && g_menuState->menu_open && g_menuState->menu_open())) return false;
    const HWND fg = GetForegroundWindow(); DWORD pid = 0;
    if (!fg || (GetWindowThreadProcessId(fg, &pid), pid != GetCurrentProcessId()) || IsIconic(fg)) return false;
    return !(g_menuState && g_menuState->overlay_hide && g_menuState->overlay_hide());
}
std::atomic<int> g_rushCardHold{0};  // 2.0.16-test8: 1 while a run or its end card is up (Style Meter keeps its result cards: service "bossrush" result_hold, bossrush.cpp)

const char* RushStyleTick(uint64_t now);  // bossrush_style.h: the end card's Style line ("" = none)

bool RushCardOk() { return g_overlay && g_overlay->card; }  // the overlay service draws the card
void RushHoldSet(int v) {  // Style Meter's combo: it keeps its own result cards while ours is up (rule 4: an optional read on its side)
    g_rushCardHold.store(v);
}
void RushPublish(uint64_t now) {
    static N3RushHud h;  // UI worker only (5 KB)
    static bool shown = false;
    RushRecTick(now);  // Boss Rush records (bossrush_records.h): follow the run, record it once it is done
    brush::HudInputs in;
    in.on = g_rushCfg.hud;
    in.pos = g_rushCfg.hudPos;
    in.summaryUntil = g_rushSummaryUntil;
    in.wait = g_rushWait;
    in.note = RushRecNote();
    in.style = RushStyleTick(now);  // the run's style rank from the Style Meter's own results (bossrush_style.h)
    in.alphaPermille = brush::EndCardAlphaPermille(g_rushEndCard, now);
    in.place = RushPlace();
    int kind = 0;
    if (g_rush.phase == brush::kFighting) {
        in.speedPct = RushSpeedNow(&kind);
        in.speedEvent = kind ? N3RushKindName(kind) : "";
    }
    bool show = brush::FillHud(g_rush, now, in, h);
    RushHoldSet(brush::RushCardHold(g_rush, now, g_rushSummaryUntil) ? 1 : 0);
    if (!show && !shown) return;  // already hidden: nothing to send
    if (!RushCardOk()) return;
    g_overlay->card(show ? &h : nullptr);
    if (show != shown) Log("BossRush: HUD %s (%s, %s)", show ? "shown" : "hidden", h.mode == N3HUD_SUMMARY ? "end-of-run card" : "run", brush::HudPosName(g_rushCfg.hudPos));
    shown = show;
}
