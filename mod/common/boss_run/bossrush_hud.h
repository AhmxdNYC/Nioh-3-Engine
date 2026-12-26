// bossrush_hud.h - Boss Rush HUD: the run -> N3RushHud (bossrush_hud_calc.h) -> the overlay service's card() (Menu & Overlay draws it into
// the game's frame, overlay/osd/rushhud.h). Boss Rush worker, every driver tick; nothing else draws the rush.
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_records.h, before bossrush_driver.h).
uint64_t g_rushSummaryUntil = 0;  // the end-of-run card shows until then (brush::EndCardUntil of g_rushEndCard)
brush::EndCard g_rushEndCard;     // 2.0.16-test11: the Cleared / Defeated card's pop-up / dismiss state (Style Meter's rule, shared/result_card.h)
N3CardPads g_rushEndPads;         // whether that card or the game has A and the D-pad (common/card_fight.h)
void RushCardPadOff() { N3CardPadsTick(&g_rushEndPads, BR_ID, 0, 0, 0, 0, 0); }
// test11: the mid-run HUD's place / size, Nioh3BossRush.ini [BossRush] HudX / HudY / HudScale (read once, written by the menu rows)
brush::HudPlace g_rushPlace;
bool g_rushPlaceRead = false;
const brush::HudPlace& RushPlace() {
    if (!g_rushPlaceRead) {
        g_rushPlaceRead = true;
        g_rushPlace.x = brush::HudPlaceClamp(IniInt(BR_SEC, L"HudX", brush::kHudDefX), brush::kHudDefX);
        g_rushPlace.y = brush::HudPlaceClamp(IniInt(BR_SEC, L"HudY", brush::kHudDefY), brush::kHudDefY);
        g_rushPlace.scale = brush::HudScaleClamp(IniInt(BR_SEC, L"HudScale", brush::kHudDefScale));
        Log(BR_LOG ": HUD place x %d y %d (per mille; default %d / %d), size %d %% ([" BR_SEC_A "] HudX / HudY / HudScale)", g_rushPlace.x, g_rushPlace.y, brush::kHudDefX, brush::kHudDefY, g_rushPlace.scale);
    }
    return g_rushPlace;
}
void RushPlaceSave() {
    const wchar_t* ini = IniPath();
    if (!ini || !ini[0]) return;
    wchar_t b[16];
    swprintf(b, 16, L"%d", g_rushPlace.x); WritePrivateProfileStringW(BR_SEC, L"HudX", b, ini);
    swprintf(b, 16, L"%d", g_rushPlace.y); WritePrivateProfileStringW(BR_SEC, L"HudY", b, ini);
    swprintf(b, 16, L"%d", g_rushPlace.scale); WritePrivateProfileStringW(BR_SEC, L"HudScale", b, ini);
}
// The menu's HUD layout (shared/abi/hudparts_abi.h) reads and changes it from its own thread: a change waits for the worker (RushTickImpl)
SRWLOCK g_rushHudLock = SRWLOCK_INIT;
int32_t g_rushHudNow[4] = {1, brush::kHudDefX, brush::kHudDefY, brush::kHudDefScale}, g_rushHudNew[4];  // on, x, y, size
bool g_rushHudAsk = false;
void RushHudPartTick() {
    const brush::HudPlace p = RushPlace();
    AcquireSRWLockExclusive(&g_rushHudLock);
    const bool ask = g_rushHudAsk; g_rushHudAsk = false;
    int32_t n[4]; memcpy(n, g_rushHudNew, sizeof n);
    if (!ask) { g_rushHudNow[0] = g_rushCfg.hud; g_rushHudNow[1] = p.x; g_rushHudNow[2] = p.y; g_rushHudNow[3] = p.scale; }
    ReleaseSRWLockExclusive(&g_rushHudLock);
    if (!ask) return;
    g_rushPlace.x = brush::HudPlaceClamp(n[1], brush::kHudDefX); g_rushPlace.y = brush::HudPlaceClamp(n[2], brush::kHudDefY); g_rushPlace.scale = brush::HudScaleClamp(n[3]);
    RushPlaceSave();
    if (g_rushCfg.hud != (n[0] != 0)) { g_rushCfg.hud = n[0] != 0; RushSave(); }
}
void RushHudPart(const N3HudPartsApi* api, int number, const char* name) {  // Nioh3Mod_Init
    static const N3HudField f[] = {{"HUD in a fight", nullptr, N3HUD_ONOFF, 0, 1, 1, nullptr}, {"Left-right", nullptr, N3HUD_PLACE, 0, 1000, brush::kHudDefX, nullptr},
                                   {"Up-down", nullptr, N3HUD_PLACE, 0, 1000, brush::kHudDefY, nullptr}, {"Size", nullptr, N3HUD_PERCENT, 50, 200, brush::kHudDefScale, nullptr}};
    N3HudPart p{}; p.size = sizeof p; p.number = number; p.name = name; p.field = f; p.fields = 4;
    p.get = [](int32_t i) -> int32_t { AcquireSRWLockShared(&g_rushHudLock); const int32_t v = i >= 0 && i < 4 ? g_rushHudAsk ? g_rushHudNew[i] : g_rushHudNow[i] : 0; ReleaseSRWLockShared(&g_rushHudLock); return v; };
    p.set = [](const int32_t* v, int32_t n) -> int32_t { if (n != 4) return 0; AcquireSRWLockExclusive(&g_rushHudLock); memcpy(g_rushHudNew, v, sizeof g_rushHudNew); g_rushHudAsk = true; ReleaseSRWLockExclusive(&g_rushHudLock); return 1; };
    if (api && api->add) api->add(&p);
}
bool g_rushMenuOpen = false;      // our tab is open (the page provider): A is the menu's then, not the card's
// the end card's own timeout, [BossRush] ResultShowMs in Nioh3BossRush.ini (2000 .. 600000; 0 = the default, 12 s: it never stays for good)
int RushCardShowMs() { return brush::EndCardShowMs(IniInt(BR_SEC, L"ResultShowMs", 0)); }
// the game takes the confirm press: this process's window is in front, no mod menu, no game menu over the HUD (the overlay hides it then)
bool RushCardCanPress() {
    if (g_rushMenuOpen || (g_menuState && g_menuState->menu_open && g_menuState->menu_open())) return false;
    const HWND fg = GetForegroundWindow(); DWORD pid = 0;
    if (!fg || (GetWindowThreadProcessId(fg, &pid), pid != GetCurrentProcessId()) || IsIconic(fg)) return false;
    return !(g_menuState && g_menuState->overlay_hide && g_menuState->overlay_hide());
}
// the pad as the card may use it: its own buttons, and once the game has them back (the player moves on) the shared reading
uint16_t RushCardPad(uint16_t pad) {
    SmPadPoll p; uint8_t lt, rt;
    if (g_rushEndPads.p.why && N3PadRead(&p, N3IN_PAD_SHARED)) SmPadOr(&p, &pad, &lt, &rt);
    return pad;
}
std::atomic<int> g_rushCardHold{0};  // 2.0.16-test8: 1 while a run or its end card is up (Style Meter keeps its result cards: service "bossrush" result_hold, bossrush.cpp)

const char* RushStyleTick(uint64_t now);  // bossrush_style.h: the end card's Style line ("" = none)

bool RushPickUp();  // bossrush_picks.h: the pick is on screen, in the HUD's layer
std::string RushPickList();
std::string RushPickEnd(const char* style);

bool RushCardOk() { return g_overlay && g_overlay->card; }  // the overlay service draws the card
void RushHoldSet(int v) {  // Style Meter's combo: it keeps its own result cards while ours is up (rule 4: an optional read on its side)
    g_rushCardHold.store(v);
}
void RushPublish(uint64_t now) {
    static N3RushHud h;  // UI worker only (5 KB)
    static bool shown = false;
    RushRecTick(now);  // Boss Rush records (bossrush_records.h): follow the run, record it once it is done
    brush::HudInputs in;
    in.name = BR_NAME;
    in.on = g_rushCfg.hud;
    in.pos = g_rushCfg.hudPos;
    in.summaryUntil = g_rushSummaryUntil;
    in.wait = g_rushWait;
    in.note = RushRecNote();
    static std::string style, picks;
    style = RushPickEnd(RushStyleTick(now));  // and the run score
    picks = RushPickList();
    in.picks = picks.c_str();
    in.style = style.c_str();  // the run's style rank from the Style Meter's own results (bossrush_style.h)
    in.alphaPermille = brush::EndCardAlphaPermille(g_rushEndCard, now);
    in.place = RushPlace();
    int kind = 0;
    if (g_rush.phase == brush::kFighting) {
        in.speedPct = RushSpeedNow(&kind);
        in.speedEvent = kind ? N3RushKindName(kind) : "";
    }
    bool show = brush::FillHud(g_rush, now, in, h);
    RushHoldSet(brush::RushCardHold(g_rush, now, g_rushSummaryUntil) ? 1 : 0);
    if (RushPickUp()) show = false;
    if (!show && !shown) return;  // already hidden: nothing to send
    if (!RushCardOk()) return;
    g_overlay->card(show ? &h : nullptr);
    if (show != shown) Log(BR_LOG ": HUD %s (%s, %s)", show ? "shown" : "hidden", h.mode == N3HUD_SUMMARY ? "end-of-run card" : "run", brush::HudPosName(g_rushCfg.hudPos));
    shown = show;
}
