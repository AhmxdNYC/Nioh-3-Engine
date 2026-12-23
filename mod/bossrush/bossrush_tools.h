// bossrush_tools.h - Boss Rush's tools (tools plan 3.3; rules 12 / 13). Every game capability a run uses is a tool service bound
// through Core v4 (svc_get); none comes from another mod any more:
//   trips    (trips_abi.h,   Nioh3Trips.dll)   the run arena trip, the in-place swap that brings each boss, the gate, the trip label
//   summon   (summon_abi.h,  Nioh3Bosses.dll)  "can this boss be summoned"; a plain summon when the in-place swap is not on this build
//   bosses   (bosses_abi.h,  Nioh3Bosses.dll)  win / death counters (boss-mode end, the player's death, a summoned boss's death)
//   combat   (combat_abi.h,  Nioh3Combat.dll)  the Rush modifiers (speed events, health, damage, momentum, move cancelling), Ki bar tint
//   overlay  (overlay_abi.h, Menu & Overlay)   the HUD / end card and the in-run toast line
//   menustate(menustate_abi.h, Menu & Overlay) "a game menu hides overlays", "the mod menu is open" (the end card's confirm)
// A missing service is normal: the row says "needs the <Tool> tool" and the run does not start without what it needs.
// The player's assists for the records (can't die, Practice stats, freeze) are Core ctx keys (shared/assist_ctx.h) their owner
// publishes; Boss Rush looks no mod up (rule 13). No fresh beat = no assist.
// Included by bossrush.cpp inside namespace bossrush (after bossrush_base.h).
const N3TripsApi* g_trips = nullptr;
const N3SummonApi* g_summon = nullptr;
const N3BossesApi* g_bosses = nullptr;
const N3CombatApi* g_combat = nullptr;
const N3OverlayApi* g_overlay = nullptr;
const N3MenuStateApi* g_menuState = nullptr;
const N3StyleMeterSvc* g_styleMeter = nullptr;  // not a tool: the Style Meter combo (rule 4, bossrush_style.h); nullptr = no style line

// bind every missing service (they publish during their own init; tools load before mods, but publishing may come later): every 2 s
void ToolsBind() {
    static ULONGLONG next = 0;
    static int tries = 0;
    const ULONGLONG now = Ms();
    if (now < next) return;
    next = now + 2000;
    const bool say = ++tries == 5;  // still missing after 5 tries: one log line each
    struct Want { const char* name; uint32_t ver; const void** slot; const char* without; };
    const Want w[] = {{N3_TRIPS_SVC, 1, (const void**)&g_trips, "Trips tool missing: a run cannot start"},
                      {N3_SUMMON_SVC, 1, (const void**)&g_summon, "Bosses tool missing: a run cannot start"},
                      {N3_BOSSES_SVC, 1, (const void**)&g_bosses, "Bosses tool missing: no win or death counters"},
                      {N3_COMBAT_SVC, 1, (const void**)&g_combat, "Combat tool missing: no run modifiers, no Ki bar colour"},
                      {N3_OVERLAY_SVC, 1, (const void**)&g_overlay, "Menu & Overlay tool missing or off: no messages on screen during a run"},
                      {N3_MENUSTATE_SVC, 1, (const void**)&g_menuState, "Menu & Overlay tool missing or off: the HUD does not hide in menus"},
                      {N3_STYLEMETER_SVC, 1, (const void**)&g_styleMeter, "Style Meter missing: no style score of the run"}};
    for (const Want& x : w) {
        if (*x.slot) continue;
        if (const void* t = N3SvcGet(g_core, x.name, x.ver)) {
            *x.slot = t;
            Log("BossRush: service '%s' v%u found (caps 0x%X)", x.name, ((const N3SvcHeader*)t)->version,
                x.slot == (const void**)&g_trips ? g_trips->caps : x.slot == (const void**)&g_summon ? g_summon->caps : x.slot == (const void**)&g_bosses ? g_bosses->caps
                : x.slot == (const void**)&g_combat ? g_combat->caps : 0u);
        } else if (say) {
            Log("BossRush: no '%s' service (%s)", x.name, x.without);
        }
    }
}
// reference counts: held while a run is on (the tools install their hooks lazily on the first reference); released at its end and
// when Boss Rush is turned off (Nioh3Mod_SetEnabled(0))
bool g_toolsHeld = false;
void ToolsHold(bool on) {
    if (on == g_toolsHeld || !NIOH3_CORE_HAS_V4(g_core)) return;
    g_toolsHeld = on;
    for (const char* n : {N3_TRIPS_SVC, N3_SUMMON_SVC, N3_BOSSES_SVC, N3_COMBAT_SVC, N3_FRAMES_SVC}) {
        const int refs = on ? g_core->svc_acquire(n, "BossRush") : g_core->svc_release(n, "BossRush");
        Log("BossRush: %s '%s' (refs %d)", on ? "acquired" : "released", n, refs);
    }
}
// the overlay's in-run toast line (shown with the mod menu closed; the open tab shows the toast itself)
void ToastOverlay(const char* text, uint32_t color, int ms) {
    if (!g_overlay || !N3_SVC_HAS(g_overlay, N3OverlayApi, toast) || !g_overlay->toast) return;
    if (g_menuState && g_menuState->menu_open && g_menuState->menu_open()) return;
    g_overlay->toast(text, color, ms < 500 ? 500 : ms > 15000 ? 15000 : ms);
}

// ---- the "needs" texts (B8 / audit M24 rule: say what is missing, never "too old") ----
const char* NeedTrips() { return "needs the Trips tool (Mods\\Tools\\Trips\\Nioh3Trips.dll)"; }
const char* NeedSummon() { return "needs the Bosses tool (Mods\\Tools\\Bosses\\Nioh3Bosses.dll)"; }
const char* NeedCombat() { return "needs the Combat tool (Mods\\Tools\\Combat\\Nioh3Combat.dll)"; }
const char* NeedCore() { return "needs the 2.0.28 loader (Core v4 tools)"; }
// nullptr = the trip tool can bring the run's bosses (in-place swap or plain summon), else why not
const char* RushToolsWhy() {
    if (!NIOH3_CORE_HAS_V4(g_core)) return NeedCore();
    if (!g_trips) return NeedTrips();
    if (!g_summon) return NeedSummon();
    return nullptr;
}

// ---- the player's assists (Core ctx, shared/assist_ctx.h; records only) ----
// the Practice stat ids (practice/practice_stats.h PS_*, the ctx key's number; checked by bossrush/tests/boss_rush_test.cpp)
enum { kPsInfKi = 0, kPsDmgDealt = 1, kPsDmgTaken = 2, kPsBossKiDrain = 3, kPsBossSpeed = 4, kPsInfNin = 5, kPsPlayerSpeed = 6, kPsKiDealt = 8,
       kPsOneHitKi = 9, kPsHoldKi = 11, kPsKiFloor = 16, kPsInfSoul = 35 };
bool AssistFresh() {  // a publisher refreshed the keys lately
    if (!NIOH3_CORE_HAS_V4(g_core)) return false;
    const int64_t beat = g_core->ctx_get(N3_ASSIST_BEAT, 0);
    return beat > 0 && (int64_t)GetTickCount64() - beat < N3_ASSIST_FRESH_MS;
}
int AssistGet(const char* key) { return AssistFresh() ? (int)g_core->ctx_get(key, -1) : -1; }
int CantDieGet() { return AssistGet(N3_ASSIST_CANT_DIE); }  // -1 = none published
bool PstAvailable() { return AssistFresh(); }
int PstGet(int what) { char k[48]; snprintf(k, sizeof k, N3_ASSIST_PS_FMT, what); return AssistGet(k); }
int FreezeState() { return AssistGet(N3_ASSIST_FREEZE); }  // < 0 = none, else bit 0 = frozen
