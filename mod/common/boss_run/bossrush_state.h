// bossrush_state.h - Boss Rush state: the boss catalogue (the T-static Boss Catalogue, common/boss_catalog.h), the saved settings
// (Nioh3BossRush_lists.txt beside Nioh3BossRush.dll, temp + atomic replace), the run and the per-boss readiness checks (each a tool's answer: bossrush_tools.h).
// Included by the mod's .cpp (bossrush/bossrush.cpp, roguelike/roguelike.cpp) inside namespace bossrush (after bossrush_tools.h).
using rcore::Row;
constexpr int kMaxRows = 512;  // the catalogue cap (Boss Rematch's kMaxRows: the menu's item ranges are sized for it)
std::vector<Row> g_rows;  // the boss catalogue, loaded once on the worker before the tab is offered (read-only afterwards)
bool g_rowsLoaded = false;

brush::Settings g_rushCfg;
bool g_rushCfgLoaded = false;
brush::Run g_rush;
brush::WinWatch g_rushWin;
rcore::TitleWatch g_rushTitle;
int g_rushCopySrc = brush::kStory;
uint32_t g_rushShuffle = 0;  // the random presets' current draw (a new one after every start); 0 = not drawn yet
int g_rushRunArena = -1;     // the running run's arena row (fixed at the start; the arena row may change it for the next boss)
uint32_t g_rushDeathSeen = 0, g_rushRefusals0 = 0, g_rushStarts0 = 0;
int g_rushLossSeen = 0;  // the Trips tool's rush-fight losses already counted (a beaten player in a rush fight)
uint32_t g_rushFights0 = 0;
int g_rushRetPrev = 0;
char g_rushWait[96] = "";  // gate the queued boss is waiting on (shown in the menu and the HUD)

// ---- the boss catalogue: the Bosses tool's (its service, common/boss_catalog_svc.h). Arena points: the catalogue's own (arena_x ..
// arena_boxgeo, boss_pos), else the Trips tool's arena list (common/arena_points.h). Rule 13: no read from another mod's folder.
void RushCatalogueLoad() {
    if (g_rowsLoaded) return;
    g_rowsLoaded = true;
    std::string text;
    if (!n3cat::CatalogueText(g_core, text) || rcore::ParseCatalogue(text, g_rows, kMaxRows) <= 0) {
        g_rows.clear();
        Log(BR_LOG ": no boss catalogue from the Bosses tool: " BR_NAME " has no bosses");
        return;
    }
    const int nt = n3cat::FillArenaPoints(static_cast<const N3TripsApi*>(N3SvcGet(g_core, N3_TRIPS_SVC, 1)), g_rows);
    Log(BR_LOG ": boss catalogue from the Bosses tool: %d rows, %d take their arena point from the Trips tool", (int)g_rows.size(), nt);
}

// ---- DLC lock (Boss Matches' rule: the mission's era record and System::HasDLC1/2, common/dlc_read.h; the message: boss_catalog.h) ----
uint32_t MissionIdOfRow(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return 0;
    const Row& r = g_rows[(size_t)row];
    if (r.route == rcore::kE) return 0;  // Picture Scrolls share mission 0xCC96 (era 0), not a Keian record
    if (r.missionId) return r.missionId;
    if (r.storyMission && r.storyMission <= 0xFFFF) return r.storyMission;
    return 0;
}
const char* DlcLockForRow(int row) {
    if (row >= 0 && (size_t)row < g_rows.size() && g_rows[(size_t)row].route == rcore::kE) return N3ScrollDlcWhy(g_rows[(size_t)row].emakiIndex, N3OwnsDlcBit(8), N3OwnsDlcBit(9));
    const uint32_t id = MissionIdOfRow(row);
    const uint32_t gd = id ? Grva(0x45B9E30) : 0;
    const int era = gd ? N3MissionEra((uintptr_t)B + gd, id) : -1;
    return rcore::DlcLockMessage(era, N3OwnsDlcBit(8), N3OwnsDlcBit(9));
}

std::wstring RushPath() { return DataPath(BR_LISTS); }
bool RushSave();
void RushSettingsRead();  // the mod's .cpp: what it does once with the settings just read
void RushLoad() {
    if (g_rushCfgLoaded) return;
    g_rushCfgLoaded = true;
    std::string text;
    if (ReadText(RushPath(), text)) brush::LoadText(text, g_rushCfg);
    if (g_rushCfg.preset < 0 || g_rushCfg.preset >= brush::kPresetCount) g_rushCfg.preset = brush::kStory;
    RushSettingsRead();
    Log(BR_LOG ": settings loaded (preset %s, %d custom)", brush::PresetKey(g_rushCfg.preset), (int)g_rushCfg.custom.size());
}
bool RushSave() {  // the complete file or the old one: a temp file, then an atomic replace (as the favorites file)
    if (!WriteTextAtomic(RushPath(), brush::SaveText(g_rushCfg))) { Log(BR_LOG ": settings NOT saved (%lu)", GetLastError()); return false; }
    return true;
}
int RushRowById(const std::string& id) {
    for (size_t i = 0; i < g_rows.size(); ++i) if (id == g_rows[i].id) return (int)i;
    return -1;
}
const char* RushNameOf(const std::string& id) { const int r = RushRowById(id); return r >= 0 ? g_rows[(size_t)r].name : id.c_str(); }
// the ids of the selected run (preset from the live catalogue, or the custom list). The random presets show the draw the next start plays.
// test11 (user 2:18): the rows of a DLC the player does not own (DlcLockForRow, the check every Boss Matches / Training row uses).
// Cached for 1 s (the menu rows are redrawn every frame).
const std::vector<char>& RushDlcLocked() {
    static std::vector<char> v;
    static uint64_t at = 0;
    const uint64_t t = GetTickCount64();
    if (!at || t - at > 1000 || v.size() != g_rows.size()) {
        at = t;
        v.assign(g_rows.size(), 0);
        for (size_t i = 0; i < g_rows.size(); ++i) v[i] = DlcLockForRow((int)i) ? 1 : 0;
    }
    return v;
}
uint32_t RushPickShuffle();  // bossrush_picks.h: with run picks on, the run code draws the bosses too; 0 = off
std::vector<std::string> RushListIds(int preset) {
    if (!g_rushShuffle) g_rushShuffle = (uint32_t)GetTickCount64() * 2654435761u | 1u;
    if (const uint32_t code = RushPickShuffle(); code && preset != brush::kCustom) return brush::PresetIds(preset, g_rows, code, &RushDlcLocked());
    return preset == brush::kCustom ? g_rushCfg.custom : brush::PresetIds(preset, g_rows, g_rushShuffle, &RushDlcLocked());
}
void RushReshuffle() { g_rushShuffle = ((uint32_t)GetTickCount64() ^ (g_rushShuffle * 2654435761u)) | 1u; }

// ---- what the tools can do for a row ----
bool RushHereSupported() { return !RushToolsWhy() && ((g_trips->caps & N3TRIPS_CAP_SWAP) || (g_summon->caps & N3_SUMMON_CAP_SPAWN)); }
bool RushTravelSupported() { return g_trips && (g_trips->caps & N3TRIPS_CAP_TRAVEL); }
bool RushTravelFightSupported() { return RushTravelSupported(); }
brush::ArenaTable RushArenaTable() {
    static_assert((int)brush::kTableReady == N3TRIPS_READY && (int)brush::kTableLoading == N3TRIPS_LOADING && (int)brush::kTableNone == N3TRIPS_NONE, "the same order");
    return (brush::ArenaTable)N3TripsStateOf(g_trips ? g_trips->caps : 0, N3TRIPS_CAP_TRAVEL);
}
const char* RushTravelWhy() {  // nullptr = the Trips tool can take the player to an arena
    if (!g_trips) return NeedTrips();
    const brush::ArenaTable t = RushArenaTable();
    return t == brush::kTableReady ? nullptr : t == brush::kTableLoading ? brush::kArenasLoading : "arena travel is not available on this game version";
}
const char* RushSummonWhy() {  // nullptr = the tools can put a boss into the run's arena
    if (const char* why = RushToolsWhy()) return why;
    if (RushHereSupported()) return nullptr;
    return RushArenaTable() == brush::kTableLoading ? brush::kArenasLoading : "summoning in place is not available on this game version";
}
// Why no run can start at all, short, for the page's first line and the arena row: a tool is missing, it still loads, or not on this game version. nullptr = it can
const char* RushNoRunWhy() {
    if (const char* why = RushToolsWhy()) return why;
    if (RushArenaTable() == brush::kTableLoading) return N3_WHY_LOADING;
    return RushHereSupported() && (g_trips->caps & (N3TRIPS_CAP_TRAVEL | N3TRIPS_CAP_NATIVE)) ? nullptr : N3_WHY_VERSION;
}
const char* RushPageWhy(const char* gate) {  // gate = why the game cannot start one right now. What no waiting helps goes first; nullptr = ready
    if (const char* host = RushHostWhy()) return host;
    const char* why = RushNoRunWhy();
    const bool loading = why && RushArenaTable() == brush::kTableLoading && !RushToolsWhy();
    if (why && !loading) return why;
    if (!g_bosses) return NeedSummon();
    if (!(g_bosses->caps & N3_BOSSES_CAP_PLAYERDIED)) return N3_WHY_VERSION;
    if (g_rows.empty()) return "the boss list is missing";
    return gate && *gate ? gate : why;
}
// the native Fight now to a boss's own arena (the run's first boss in its own arena, or 'Train in this arena' with no boss)
const char* CanArena(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "boss row unavailable";
    if (!g_trips) return NeedTrips();
    if (!(g_trips->caps & N3TRIPS_CAP_NATIVE)) return RushArenaTable() == brush::kTableLoading ? brush::kArenasLoading : "Fight now is not available on this game version";
    const Row& r = g_rows[(size_t)row];
    if (r.route != rcore::kR && r.route != rcore::kH && r.route != rcore::kD) return "Fight now is for replayable missions only";
    if (!r.fightStart) return "no start point next to this boss in the catalogue (use the replay)";
    if (const char* why = r.NoArenaWhy()) return why;
    if (!r.arenaOk && !r.atFight) return "no arena position yet";
    return N3GearGate(g_trips, r.missionId, r.world);  // common/gear_gate.h: never a mission load that takes the player's gear
}
const char* CanMatchArena(int row) { return CanArena(row); }
// nullptr = this boss can be brought into the run's arena (the Trips tool's in-place swap, or the Bosses tool's summon), else why not
const char* RushHereWhy(int row) {
    if (const char* why = RushSummonWhy()) return why;
    if (row < 0 || (size_t)row >= g_rows.size() || !g_rows[(size_t)row].missionId || g_rows[(size_t)row].route == rcore::kE) return "not a summonable boss";
    static char why[120];
    why[0] = 0;
    if (!g_summon->can(g_rows[(size_t)row].missionId, 0, why, (int)sizeof why)) return why[0] ? why : "the Bosses tool cannot summon it";
    return nullptr;
}
// nullptr = this boss can be in a run, else the reason (brush::RowWhy). test11 (user 2:17): no save progress: the run brings every boss
// into the run's arena on any save; the DLC check is Boss Matches' own rule (DlcLockForRow).
const char* RushRowWhy(int row) {
    brush::RowCan c;
    c.inCatalogue = row >= 0 && (size_t)row < g_rows.size();
    if (c.inCatalogue) {
        const Row& r = g_rows[(size_t)row];
        c.pictureScroll = r.route == rcore::kE;
        c.bossRoute = (r.route == rcore::kR || r.route == rcore::kH || r.route == rcore::kD) && r.missionId;
        if (c.bossRoute && !c.pictureScroll) {
            c.dlc = DlcLockForRow(row);
            if (!c.dlc) { c.summon = RushHereWhy(row); if (c.summon) c.ownArena = CanArena(row); }
        }
    }
    return brush::RowWhy(c);
}
// nullptr = the native Fight now can send the player to this row's arena with no boss ('Train in this arena': native arenas only; a
// Picture Scroll has no arena to summon in), else the reason
const char* RushArenaWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "not in the boss catalogue";
    const Row& r = g_rows[(size_t)row];
    if (rcore::ArenaTrainRouteFor(r, NativeEntryGateFind(r.missionId, r.placement) != 0) != rcore::kAtNative) return "Fight now cannot travel to this arena without its boss";
    if (const char* dlc = DlcLockForRow(row)) return dlc;
    if (const char* w = CanArena(row)) return w;
    return nullptr;
}
// nullptr = the Trips tool's rush travel can take the player to this row's arena (no boss, no session), else the reason
const char* RushTrainTripWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "not in the boss catalogue";
    const Row& r = g_rows[(size_t)row];
    if (!brush::ArenaListRow(r)) return "not in the arena list";
    if (const char* why = RushToolsWhy()) return why;
    if (const char* why = RushTravelWhy()) return why;
    if (!RushHereSupported()) return "arena travel is not available on this game version";
    if (const char* dlc = DlcLockForRow(row)) return dlc;
    if (!r.arenaOk && !r.atFight) return "no arena position yet";
    return nullptr;
}
// how the run reaches this arena (no-boss trip first), and why not
brush::TripKind RushTripKind(int row) { return brush::PickTrip(!RushArenaWhy(row), !RushTrainTripWhy(row)); }
const char* RushArenaPickWhy(int row) { return RushTripKind(row) != brush::kTripNone ? nullptr : RushTrainTripWhy(row); }
// the arena picker rows: Training's arena list, grouped by region, A-Z inside
std::vector<int> RushArenaRows() { return brush::ArenaPickOrder(g_rows); }
// the default arena: the first one (picker order) the native Fight now reaches with no boss, else the first the rush travel reaches; -1 = none
int RushDefaultArenaRow() {
    const auto rows = RushArenaRows();
    for (int r : rows) if (!RushArenaWhy(r)) return r;
    for (int r : rows) if (!RushTrainTripWhy(r)) return r;
    return -1;
}
int RushDefaultArenaRowCached() {  // the menu rows (redrawn every frame)
    static uint64_t at = 0;
    static uint32_t caps = 0;
    static int v = -1;
    const uint64_t t = GetTickCount64();
    const uint32_t c = g_trips ? g_trips->caps : 0;  // what Trips can do just changed (its arenas loaded): the old answer is no longer true
    if (!at || c != caps || t - at > 500) { at = t; caps = c; v = RushDefaultArenaRow(); }
    return v;
}
bool RushActsOn();   // bossrush_acts.h: the next run has a new arena for each boss; without cards never
bool RushActsRun();  // the run that is on has them
// the arena a pick means for a run whose first boss is firstId
int RushArenaRowFor(const std::string& pick, const std::string& firstId) {
    if (RushActsOn()) return RushDefaultArenaRow();  // one that can be reached at all; which ones: RushActsBegin
    if (pick == brush::kArenaFirstBoss) return RushRowById(firstId);
    if (pick.empty()) return RushDefaultArenaRow();
    return RushRowById(pick);
}
constexpr const char* kArenaRowPick = BR_CARDS ? "" : brush::kArenaFirstBoss;  // what the first row of the arena list saves
const char* RushArenaPickName(const std::string& pick) {
    if (pick == brush::kArenaFirstBoss && !RushActsOn()) return "First boss's arena";
    if (pick.empty() || RushActsOn()) { const int r = RushDefaultArenaRowCached(); return r >= 0 && RushActsOn() ? "A new one for each boss" : r >= 0 ? g_rows[(size_t)r].name : RushArenaTable() == brush::kTableLoading ? N3_WHY_LOADING : "none"; }
    return RushNameOf(pick);
}
// the run's arena row (fixed at the start); -1 = unknown (the run cannot go on)
int RushRunArenaRow() { return g_rush.e.empty() ? -1 : g_rushRunArena; }
const char* RushIdWhy(const std::string& id) { return brush::ValidId(id) ? RushRowWhy(RushRowById(id)) : "bad boss id"; }
