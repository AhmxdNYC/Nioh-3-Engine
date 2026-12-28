// one_boss.h - Boss Rush's One boss (folder one): what it has from the run's half: a difficulty of its own, the HUD, records and random weather. The fight itself,
// its trip and the way back are the folder's; one/host.h is all that crosses. Boss Rush worker only, but for the difficulty (the One boss page sets it).
// Rules: one_boss_calc.h. Included by bossrush.cpp inside namespace bossrush (last).
std::atomic<int> g_oneTier{-1};  // brush::Difficulty, -1 = not read yet. [BossRush] OneDifficulty
int OneTier() {
    int t = g_oneTier.load();
    if (t < 0) { t = brush::OneTierClamp(IniInt(BR_SEC, L"OneDifficulty", 0)); g_oneTier.store(t); }
    return t;
}
void OneTierSet(int t) {
    g_oneTier.store(t);
    wchar_t v[8];
    swprintf(v, 8, L"%d", t);
    const bool ok = WritePrivateProfileStringW(BR_SEC, L"OneDifficulty", v, IniPath()) != 0;
    Log(BR_LOG ": One boss difficulty -> %s%s", brush::DiffName(t), ok ? "" : " (NOT saved)");
}
void OneTierStep(int dir) { OneTierSet(brush::OneTierNext(OneTier(), dir)); }
const char* OneTierWhy() { return OneTier() == brush::kDiffDefault || RushModsSupported() ? nullptr : NeedCombat(); }

brush::OneFight g_one;  // the fight being followed
uint32_t g_oneSeed = 1;
uint32_t g_oneAssist = 0;
bool g_oneModsSent = false, g_oneHud = false;
uint64_t g_oneModsAt = 0;
int g_oneModsTier = -1;
void OneModsSend(bool on, uint64_t now) {
    const int tier = OneTier();
    on = on && tier != brush::kDiffDefault && RushModsSupported();
    if (!on) {
        if (g_oneModsSent && RushModsSupported()) { g_combat->mods_set(BR_ID, nullptr); Log(BR_LOG ": One boss: modifiers off"); }
        g_oneModsSent = false;
        return;
    }
    static uint64_t colors = 0;
    if (now - colors >= 1000) { colors = now; RushKiColorsSync(); }
    if (g_oneModsSent && tier == g_oneModsTier && now - g_oneModsAt < 1000) return;
    const N3RushCfg c = brush::BuildRushCfgMode(brush::DiffMods(tier), 0, g_oneSeed, brush::kModeMixed);
    const bool ok = g_combat->mods_set(BR_ID, &c) != 0;
    if (!g_oneModsSent || tier != g_oneModsTier) Log(BR_LOG ": One boss: modifiers %s (%s)", ok ? "set" : "REFUSED", brush::DiffName(tier));
    g_oneModsSent = ok;
    g_oneModsTier = tier;
    g_oneModsAt = now;
}
void OneHud(bool on, uint64_t now) {  // the same HUD as a run, with this one fight in it
    static N3RushHud h;
    if (on) {
        brush::HudInputs in;
        in.name = "One boss";
        in.on = g_rushCfg.hud;
        in.pos = g_rushCfg.hudPos;
        in.place = RushPlace();
        int kind = 0;
        in.speedPct = RushSpeedNow(&kind);
        in.speedEvent = kind ? N3RushKindName(kind) : "";
        on = brush::FillHud(g_one.run, now, in, h);
    }
    if ((!on && !g_oneHud) || !RushCardOk()) return;
    g_overlay->card(on ? &h : nullptr);
    if (on != g_oneHud) Log(BR_LOG ": One boss: HUD %s", on ? "shown" : "hidden");
    g_oneHud = on;
}
void OneRecord(bool won, uint64_t now) {
    brush::RushResult x = brush::OneResult(g_one, won, g_oneAssist != 0);
    SYSTEMTIME st;
    GetLocalTime(&st);
    char d[24], t[24];
    snprintf(d, sizeof d, "%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    x.date = d;
    AcquireSRWLockExclusive(&g_rushRecLock);
    RushRecLoadLocked();
    int idx = -1;
    const int flags = brush::RecApply(g_rushRec, x, &idx);
    const bool saved = idx >= 0 && RushRecSaveLocked();
    ReleaseSRWLockExclusive(&g_rushRecLock);
    const char* best = brush::RecNoteText(flags, x.assisted);
    Log(BR_LOG ": One boss: %s %s in %s%s%s%s", x.key.c_str(), won ? "won" : "lost", brush::TimeText(x.runMs, t, sizeof t), x.assisted ? " (assisted)" : "", best[0] ? ", " : "", best);
    if (!saved) Log(BR_LOG ": One boss: record NOT saved");
    if (won) addon::Say("%s beaten in %s (%s)%s%s", g_one.run.e[0].name.c_str(), brush::TimeText(x.runMs, t, sizeof t), g_one.run.diff.c_str(), best[0] ? "   " : "", best);
}
// what runs in One boss now, for the weather of a fight (common/boss_run/bossrush_weather.h)
const brush::Run* OneRun() { return g_one.run.Active() ? &g_one.run : nullptr; }
// The Ki bar colours are Boss Rush's setting: also for a boss another mode gave the rhythm (Boss Practice), told once when his fight begins.
void OneColorsElsewhere(uint64_t now) {
    static uint64_t at = 0;
    static bool was = false;
    if (now - at < 500 || !On() || !g_combat || !g_combat->mods_info) return;
    at = now;
    const bool live = g_combat->mods_info(nullptr, nullptr) == 1;
    if (live && !was) { RushLoad(); RushKiColorsSync(); }
    was = live;
}
void OneTick(uint64_t now) {
    OneColorsElsewhere(now);
    addon::MatchNow m;
    addon::MatchRead(m);
    if (g_rush.Active() || g_rushEndCard.open) {  // a run has the tools and the HUD; it sends its own
        g_one = brush::OneFight{};
        g_oneModsSent = g_oneHud = false;
        return;
    }
    const bool ours = On() && m.kind != addon::kMatchNone;
    if (ours) RushLoad();
    if (!g_one.run.Active() && ours && m.fighting) {
        const int tier = OneTier();
        if (brush::OneBegin(g_one, m.id, m.name, tier, m.kind == addon::kMatchShrine, m.journey, m.journeyName, m.ends, now)) {
            g_oneAssist = 0;
            Log(BR_LOG ": One boss: the fight with %s is on (%s, %s%s)", m.id, brush::DiffName(tier), m.kind == addon::kMatchShrine ? "from the shrine" : "in the arena", BossCantDie() ? ", Boss infinite health ON" : "");
        }
    }
    OneModsSend(ours, now);
    if (g_one.run.Active()) {
        static uint64_t sampled = 0;
        if (now - sampled >= 250) { sampled = now; g_oneAssist |= RushAssistsNow(); }
        if (OneTier() != g_one.tier) g_oneAssist |= brush::kAsChanged;
        switch (brush::OneStep(g_one, ours, m.ends, m.fights, m.fighting, now)) {
            case brush::kOneWon: OneRecord(true, now); break;
            case brush::kOneLost: OneRecord(false, now); break;
            default: break;
        }
        if (!g_one.run.Active()) g_oneSeed = g_oneSeed * 1664525u + 1013904223u;
    }
    OneHud(ours && g_one.run.Active() && !g_one.ended, now);
}
