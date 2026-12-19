// bossrush_hud.h - Boss Rush HUD, Boss Rematch side: the run -> N3RushHud (bossrush_hud_calc.h) -> Nioh3EngineFix_RushHud (looked up by
// name; EngineFix draws it into the game's frame, overlay/osd/rushhud.h). UI worker, every driver tick; nothing else draws the rush.
// Included by rematch.cpp inside its UI namespace (after bossrush_training.h, before bossrush_driver.h).
uint64_t g_rushSummaryUntil = 0;  // the end-of-run card shows until then (brush::EndCardUntil of g_rushEndCard)
brush::EndCard g_rushEndCard;     // 2.0.16-test11: the Cleared / Defeated card's pop-up / dismiss state (Style Meter's rule, shared/result_card.h)
// test11: the mid-run HUD's place / size, Nioh3BossRematch.ini [BossRush] HudX / HudY / HudScale (read once, written by the menu rows)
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
bool g_rushMenuOpen = false;      // the mod menu is open (ui.cpp GateReqTick: RushSetMenuOpen): A is the menu's then, not the card's
// Style Meter's timeout for its result card ([StyleMeter] ResultShowMs in Nioh3Training.ini, 0 = until confirm): the end card uses the same
int RushCardShowMs() {
    const std::wstring tini = SiblingPath(L"Nioh3Training", L"Nioh3Training.ini");
    return N3CardShowMsClamp((int)GetPrivateProfileIntW(L"StyleMeter", L"ResultShowMs", N3CARD_SHOW_MS_DEF, tini.c_str()));
}
// the game takes the confirm press: this process's window is in front, no mod menu, no game menu over the HUD (EngineFix hides it then)
bool RushCardCanPress() {
    if (g_rushMenuOpen) return false;
    const HWND fg = GetForegroundWindow(); DWORD pid = 0;
    if (!fg || (GetWindowThreadProcessId(fg, &pid), pid != GetCurrentProcessId()) || IsIconic(fg)) return false;
    static int (*efHide)() = nullptr; static bool tried = false;
    if (!tried) { tried = true; if (HMODULE ef = N3ModW(L"Nioh3EngineFix")) efHide = reinterpret_cast<int (*)()>(GetProcAddress(ef, "Nioh3EngineFix_OverlayHide")); }
    return !(efHide && efHide());
}
std::atomic<int> g_rushCardHold{0};  // 2.0.16-test8: 1 while a run or its end card is up (Style Meter keeps its result cards: Nioh3BossRematch_RushResultHold)

N3RushHudSetFn RushHudExport() {
    static N3RushHudSetFn f = nullptr;
    static uint64_t nextTry = 0;
    const uint64_t now = Ms();
    if (!f && now >= nextTry) {  // EngineFix may load after us: retry every 2 s
        nextTry = now + 2000;
        if (HMODULE m = N3ModW(L"Nioh3EngineFix")) f = reinterpret_cast<N3RushHudSetFn>(GetProcAddress(m, N3RUSHHUD_EXPORT));
    }
    return f;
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
    in.alphaPermille = brush::EndCardAlphaPermille(g_rushEndCard, now);
    in.place = RushPlace();
    int kind = 0;
    if (g_rush.phase == brush::kFighting) {
        in.speedPct = RushSpeedNow(&kind);
        in.speedEvent = kind ? N3RushKindName(kind) : "";
    }
    bool show = brush::FillHud(g_rush, now, in, h);
    g_rushCardHold.store(brush::RushCardHold(g_rush, now, g_rushSummaryUntil) ? 1 : 0);
    if (!show && !shown) return;  // already hidden: nothing to send
    const N3RushHudSetFn f = RushHudExport();
    if (!f) return;
    f(show ? &h : nullptr);
    if (show != shown) Log("BossRush: HUD %s (%s, %s)", show ? "shown" : "hidden", h.mode == N3HUD_SUMMARY ? "end-of-run card" : "run", brush::HudPosName(g_rushCfg.hudPos));
    shown = show;
}
