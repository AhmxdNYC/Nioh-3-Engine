// bossrush_records.h - Boss Rush best records (the rules: bossrush_records_calc.h; the file helpers, shared with the
// Style Meter's best scores: ../shared/tsv_store.h, tsv_file.h). UI worker: RushRecTick runs from RushPublish (bossrush_hud.h) every driver tick; the
// menu (menu/boss_rush_menu.h) reads through RushRecFind / RushRecAt. Never reads or writes game memory: the assists come from
// the assists' Core ctx keys (shared/assist_ctx.h: player can't die, Practice stats, Practice freeze; no publisher = no assist).
// A run is keyed when it is first seen (its bosses, the preset, the difficulty and arena at the start), sampled every 250 ms while it runs
// (an assist on at any sample makes it assisted; the difficulty or arena changed mid-run too), and recorded once when it is done.
// File: Nioh3BossRush_records.tsv beside the ini, read on first use, rewritten (temp file + atomic replace) after each recorded run.
// A file with unreadable lines is copied to <file>.bad once before it is first rewritten (those lines are not carried over).
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_mods.h, before bossrush_hud.h).
brush::RecTable g_rushRec;           // g_rushRecLock
SRWLOCK g_rushRecLock = SRWLOCK_INIT;
bool g_rushRecLoaded = false, g_rushRecBad = false;
uint64_t g_rushRecT0 = 0;            // the run (its t0) being followed
bool g_rushRecDone = false;          // that run was recorded (or skipped)
std::string g_rushRecKey, g_rushRecName, g_rushRecDiff0;
int g_rushRecArena0 = -1;
uint32_t g_rushRecAssist = 0;
uint64_t g_rushRecSampleAt = 0;
char g_rushRecNote[32] = "";         // the end card's "New best!" line ("" = none)

std::wstring RushRecPath() { return DataPath(BR_RECORDS); }
int RushRecLine(const char* line, void* ctx) {
    brush::RushRec r;
    return brush::RecParseLine(line, r) && brush::RecAdd(*static_cast<brush::RecTable*>(ctx), r) ? 1 : 0;
}
void RushRecLoadLocked() {
    if (g_rushRecLoaded) return;
    g_rushRecLoaded = true;
    g_rushRec.r.clear();
    static char line[brush::kRecLine];
    int bad = 0;
    const std::wstring p = RushRecPath();
    const int n = N3TsvReadW(p.c_str(), line, (int)sizeof line, RushRecLine, &g_rushRec, &bad);
    if (n < 0) return;  // no records yet
    g_rushRecBad = bad > 0;
    Log(BR_LOG ": %d records loaded%s", (int)g_rushRec.r.size(), bad ? " (unreadable lines skipped; the file is kept as .bad before it is rewritten)" : "");
}
int RushRecWrite(FILE* f, void* ctx) {
    const std::string s = brush::RecSerialize(*static_cast<const brush::RecTable*>(ctx));
    return fwrite(s.data(), 1, s.size(), f) == s.size();
}
bool RushRecSaveLocked() {
    const std::wstring p = RushRecPath();
    if (g_rushRecBad) {
        g_rushRecBad = false;
        const std::wstring bad = p + L".bad";
        Log(BR_LOG ": records file had unreadable lines: copy kept as .bad (%s)", CopyFileW(p.c_str(), bad.c_str(), FALSE) ? "ok" : "failed");
    }
    const bool ok = N3TsvSaveW(p.c_str(), RushRecWrite, &g_rushRec) != 0;
    if (!ok) Log(BR_LOG ": records NOT saved (%lu)", GetLastError());
    return ok;
}

// ---- the menu's reads (copies, under the lock) ----
bool RushRecFind(const std::string& key, bool assisted, brush::RushRec* out) {
    AcquireSRWLockExclusive(&g_rushRecLock);
    RushRecLoadLocked();
    const int i = key.empty() ? -1 : g_rushRec.Find(key, assisted);
    if (i >= 0 && out) *out = g_rushRec.r[(size_t)i];
    ReleaseSRWLockExclusive(&g_rushRecLock);
    return i >= 0;
}
int RushRecCount() {
    AcquireSRWLockExclusive(&g_rushRecLock);
    RushRecLoadLocked();
    const int n = (int)g_rushRec.r.size();
    ReleaseSRWLockExclusive(&g_rushRecLock);
    return n;
}
bool RushRecAt(int i, brush::RushRec* out) {
    AcquireSRWLockExclusive(&g_rushRecLock);
    RushRecLoadLocked();
    const bool ok = i >= 0 && i < (int)g_rushRec.r.size();
    if (ok && out) *out = g_rushRec.r[(size_t)i];
    ReleaseSRWLockExclusive(&g_rushRecLock);
    return ok;
}

// ---- the key ----
int RushRecPresetOf(const std::string& label) {  // the run's preset (Begin's label is PresetName(preset))
    for (int p = 0; p < brush::kPresetCount; ++p) if (label == brush::PresetName(p)) return p;
    return g_rushCfg.preset;
}
std::string RushPickTag();  // bossrush_picks.h: runs with picks have records of their own
std::string RushRecDiff() { return brush::RecDiffPart(g_rushCfg.difficulty, g_rushCfg.mods, RushRhythm() ? g_rushCfg.mode : brush::kModeMixed) + (RushRhythm() ? "" : brush::kRecSteady) + RushPickTag(); }
int RushRecArena() { return RushActsRun() ? -1 : g_rushRunArena; }  // a new arena for each boss: the record names none
std::string RushRecKeyFor(int preset, const std::vector<std::string>& ids, int arenaRow, std::string* name) {
    const bool arenaOk = arenaRow >= 0 && (size_t)arenaRow < g_rows.size();
    if (name) *name = brush::RecName(preset, (int)ids.size(), g_rushCfg.difficulty, arenaOk ? g_rows[(size_t)arenaRow].name : "");
    return brush::RecKey(brush::RecRushPart(preset, ids), RushRecDiff(), arenaOk ? g_rows[(size_t)arenaRow].id : "");
}
// the record the menu's current choice would play (the bosses Start would keep, the arena it would use); the running run's own key while
// a run is on. "" = no bosses. Cached for 500 ms (the menu rows are redrawn every frame).
std::string RushRecSelKey() {
    if (g_rush.Active() || (g_rush.phase == brush::kDone && g_rushRecT0 == g_rush.t0 && !g_rushRecKey.empty())) return g_rushRecKey;
    static uint64_t at = 0;
    static std::string k;
    const uint64_t t = Ms();
    if (at && t - at < 500) return k;
    at = t;
    std::vector<std::string> ids;
    for (const auto& id : RushListIds(g_rushCfg.preset)) if (brush::ValidId(id) && !RushRowWhy(RushRowById(id))) ids.push_back(id);
    k = ids.empty() ? std::string() : RushRecKeyFor(g_rushCfg.preset, ids, RushActsOn() ? -1 : RushArenaRowFor(g_rushCfg.arenaBoss, ids[0]), nullptr);
    return k;
}

bool BossCantDie() { return N3_SVC_HAS(g_bosses, N3BossesApi, rule) && g_bosses->rule(N3_BR_BOSS_INF) > 0; }  // Fight options: Boss infinite health

// ---- following a run ----
uint32_t RushAssistsNow() {  // the assists on now (brush::AssistMask)
    brush::AssistIn a;
    a.cantDie = CantDieGet();
    a.bossInf = N3_SVC_HAS(g_bosses, N3BossesApi, rule) ? g_bosses->rule(N3_BR_BOSS_INF) : -1;  // a Fight option: the Bosses tool's
    if (PstAvailable()) {
        a.infKi = PstGet(kPsInfKi); a.infNin = PstGet(kPsInfNin); a.infSoul = PstGet(kPsInfSoul);
        a.dmgDealtPct = PstGet(kPsDmgDealt); a.kiDealtPct = PstGet(kPsKiDealt); a.dmgTakenPct = PstGet(kPsDmgTaken);
        a.bossKiDrain = PstGet(kPsBossKiDrain); a.oneHitKi = PstGet(kPsOneHitKi); a.holdKi = PstGet(kPsHoldKi); a.kiFloorPct = PstGet(kPsKiFloor);
        a.bossSpeedPct = PstGet(kPsBossSpeed); a.playerSpeedPct = PstGet(kPsPlayerSpeed);
    }
    const int fz = FreezeState();  // < 0 = none published / not live, else bit 0 = frozen
    a.frozen = fz >= 0 ? (fz & 1) : -1;
    return brush::AssistMask(a);
}
// live: the run is on (its difficulty / arena are compared with the start; RushEnd has already cleared the arena at the end)
void RushRecSample(uint64_t now, bool live) {
    g_rushRecSampleAt = now;
    uint32_t m = RushAssistsNow();
    if (live && (RushRecDiff() != g_rushRecDiff0 || RushRecArena() != g_rushRecArena0)) m |= brush::kAsChanged;
    if (m & ~g_rushRecAssist) Log(BR_LOG ": this run is assisted from here on (%s): its record is kept apart", brush::AssistText(m & ~g_rushRecAssist).c_str());
    g_rushRecAssist |= m;
}
void RushRecBegin(uint64_t now) {
    g_rushRecT0 = g_rush.t0;
    g_rushRecDone = false;
    g_rushRecNote[0] = 0;
    g_rushRecAssist = 0;
    std::vector<std::string> ids;
    for (const auto& e : g_rush.e) ids.push_back(e.id);
    g_rushRecKey = RushRecKeyFor(RushRecPresetOf(g_rush.label), ids, RushRecArena(), &g_rushRecName);
    g_rushRecDiff0 = RushRecDiff();
    g_rushRecArena0 = RushRecArena();
    RushRecSample(now, g_rush.Active());
    Log(BR_LOG ": record key %s (%s)", g_rushRecKey.c_str(), g_rushRecName.c_str());
}
void RushRecEnd(uint64_t now) {
    g_rushRecDone = true;
    const brush::Run& r = g_rush;
    if (r.outcome == brush::kFailed || r.outcome == brush::kNone) { Log(BR_LOG ": run not recorded (%s: the mod could not carry it on)", brush::OutcomeText(r.outcome)); return; }
    RushRecSample(now, false);
    brush::RushResult x;
    x.key = g_rushRecKey; x.name = g_rushRecName;
    SYSTEMTIME st; GetLocalTime(&st);
    char d[24]; snprintf(d, sizeof d, "%04u-%02u-%02u %02u:%02u", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    x.date = d;
    x.assisted = g_rushRecAssist != 0;
    x.cleared = r.outcome == brush::kCleared;
    x.beaten = r.Cleared(); x.total = r.Total(); x.deaths = r.deaths;
    x.runMs = (uint32_t)r.Elapsed(now);
    uint64_t reach = 0;
    for (const auto& e : r.e) if (e.cleared) reach += e.splitMs;  // the splits run back to back from the start: their sum = the last kill
    x.reachMs = (uint32_t)reach;
    AcquireSRWLockExclusive(&g_rushRecLock);
    RushRecLoadLocked();
    int idx = -1;
    const int flags = brush::RecApply(g_rushRec, x, &idx);
    const bool saved = idx >= 0 && RushRecSaveLocked();
    ReleaseSRWLockExclusive(&g_rushRecLock);
    snprintf(g_rushRecNote, sizeof g_rushRecNote, "%s", brush::RecNoteText(flags, x.assisted));
    char a[24];
    Log(BR_LOG ": record %s%s: %s %d/%d in %s -> %s%s%s", x.key.c_str(), x.assisted ? " (assisted)" : "", brush::OutcomeText(r.outcome), x.beaten, x.total,
        brush::TimeText(x.runMs, a, sizeof a), idx < 0 ? "not kept (no key or the records are full)" : g_rushRecNote[0] ? g_rushRecNote : "no new best",
        idx >= 0 && !saved ? " (NOT saved)" : "", x.assisted ? (" - " + brush::AssistText(g_rushRecAssist)).c_str() : "");
}
// every driver tick (RushPublish)
void RushRecTick(uint64_t now) {
    if (g_rush.phase == brush::kIdle || !g_rush.t0 || g_rush.e.empty()) return;
    if (g_rush.t0 != g_rushRecT0) RushRecBegin(now);
    if (g_rush.Active()) { if (now - g_rushRecSampleAt >= 250) RushRecSample(now, true); return; }
    if (g_rush.phase == brush::kDone && !g_rushRecDone) RushRecEnd(now);
}
// the end card's line for the run on screen ("" = none)
const char* RushRecNote() { return g_rush.phase == brush::kDone && g_rushRecT0 == g_rush.t0 && g_rushRecDone ? g_rushRecNote : ""; }
