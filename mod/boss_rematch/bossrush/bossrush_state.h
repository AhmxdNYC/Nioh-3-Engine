// bossrush_state.h - Boss Rush state: the saved settings (Nioh3BossRematch_bossrush.txt, temp + atomic replace like the favorites
// file), the run and the per-boss readiness checks (the same checks as Boss Matches' arena Fight now).
// Included by rematch.cpp inside its UI namespace (with the other bossrush_*.h, before menu/boss_rush_menu.h).
brush::Settings g_rushCfg;
bool g_rushCfgLoaded = false;
brush::Run g_rush;
brush::WinWatch g_rushWin;
rcore::TitleWatch g_rushTitle;
int g_rushCopySrc = brush::kStory;
uint32_t g_rushShuffle = 0;  // the random presets' current draw (a new one after every start); 0 = not drawn yet
int g_rushRunArena = -1;     // the running run's arena row (fixed at the start; the arena row may change it for the next boss)
uint32_t g_rushDeathSeen = 0, g_rushRefusals0 = 0, g_rushStarts0 = 0;
int g_rushLossSeen = 0;  // Training's rush-fight losses already counted (a beaten player in a rush session)
long g_rushFights0 = 0;
int g_rushRetPrev = 0;
char g_rushWait[96] = "";  // gate the queued boss is waiting on (shown in the menu and the HUD)

std::wstring RushPath() { return DataPath(L"Nioh3BossRematch_bossrush.txt"); }
void RushLoad() {
    if (g_rushCfgLoaded) return;
    g_rushCfgLoaded = true;
    std::string text;
    if (ReadText(RushPath(), text)) brush::LoadText(text, g_rushCfg);
    if (g_rushCfg.preset < 0 || g_rushCfg.preset >= brush::kPresetCount) g_rushCfg.preset = brush::kStory;
    Log("BossRush: settings loaded (preset %s, %d custom)", brush::PresetKey(g_rushCfg.preset), (int)g_rushCfg.custom.size());
}
bool RushSave() {  // the complete file or the old one: a temp file, then an atomic replace (as the favorites file)
    const std::string text = brush::SaveText(g_rushCfg);
    const std::wstring path = RushPath(), tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Log("BossRush: settings NOT saved (%lu)", GetLastError()); return false; }
    DWORD wrote = 0;
    const bool ok = WriteFile(h, text.data(), (DWORD)text.size(), &wrote, nullptr) && wrote == text.size();
    CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        Log("BossRush: settings NOT saved");
        return false;
    }
    return true;
}
int RushRowById(const std::string& id) {
    for (size_t i = 0; i < g_rows.size(); ++i) if (id == g_rows[i].id) return (int)i;
    return -1;
}
const char* RushNameOf(const std::string& id) { const int r = RushRowById(id); return r >= 0 ? g_rows[(size_t)r].name : id.c_str(); }
// the ids of the selected run (preset from the live catalogue, or the custom list). The random presets show the draw the next start plays.
// test11 (user 2:18): the rows of a DLC the player does not own (DlcLockForRow, rematch.cpp:1188, the check every Boss Matches / Training
// row uses). Cached for 1 s (the menu rows are redrawn every frame).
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
std::vector<std::string> RushListIds(int preset) {
    if (!g_rushShuffle) g_rushShuffle = (uint32_t)GetTickCount64() * 2654435761u | 1u;
    return preset == brush::kCustom ? g_rushCfg.custom : brush::PresetIds(preset, g_rows, g_rushShuffle, &RushDlcLocked());
}
void RushReshuffle() { g_rushShuffle = ((uint32_t)GetTickCount64() ^ (g_rushShuffle * 2654435761u)) | 1u; }
const char* RushHereWhy(int row);  // bossrush_training.h
// nullptr = this boss can be in a run, else the reason (brush::RowWhy). test11 (user 2:17): no save progress: the run summons every boss
// with Training's summon in the run's arena, as Training does on any save; the DLC check is Boss Matches' own (DlcLockForRow).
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
// nullptr = Boss Matches can send the player to this row's arena with no boss ('Train in this arena': the same route and checks as
// ArenaTrainWhy, native arenas only; a Picture Scroll has no arena to summon in), else the reason
const char* RushArenaWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "not in the boss catalogue";
    const Row& r = g_rows[(size_t)row];
    if (rcore::ArenaTrainRouteFor(r, NativeEntryGateFind(r.missionId, r.placement) != 0) != rcore::kAtNative) return "Boss Matches cannot travel to this arena without its boss";
    if (const char* dlc = DlcLockForRow(row)) return dlc;
    if (const char* w = CanArena(row)) return w;
    if (g_status[(size_t)row].load() != 2 && !g_clearGuardOk) return "progress protection unavailable";
    return nullptr;
}
bool RushHereSupported();  // bossrush_training.h (CanMatchArena: rematch.cpp, declared before its anonymous namespace)
// nullptr = Training's arena trip can take the player to this row's arena (the 'Training - Choose an arena' pick: Fight now in
// Practice, the arena's boss waits in Idle until the run's summon replaces it), else the reason
const char* RushTrainTripWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "not in the boss catalogue";
    const Row& r = g_rows[(size_t)row];
    if (!brush::ArenaListRow(r)) return "not in Training's arena list";
    if (!RushHereSupported() || !RushTravelSupported()) return "needs a newer Nioh3Training";  // its rush travel (no boss, no session)
    if (const char* dlc = DlcLockForRow(row)) return dlc;
    return CanMatchArena(row);
}
// how the run reaches this arena (no-boss trip first), and why not
brush::TripKind RushTripKind(int row) { return brush::PickTrip(!RushArenaWhy(row), !RushTrainTripWhy(row)); }
const char* RushArenaPickWhy(int row) { return RushTripKind(row) != brush::kTripNone ? nullptr : RushTrainTripWhy(row); }
// the arena picker rows: Training's arena list, grouped by region, A-Z inside
std::vector<int> RushArenaRows() { return brush::ArenaPickOrder(g_rows); }
// the default arena: the first one (picker order) Boss Matches reaches with no boss, else the first Training's trip reaches; -1 = none
int RushDefaultArenaRow() {
    const auto rows = RushArenaRows();
    for (int r : rows) if (!RushArenaWhy(r)) return r;
    for (int r : rows) if (!RushTrainTripWhy(r)) return r;
    return -1;
}
int RushDefaultArenaRowCached() {  // the menu rows (redrawn every frame)
    static uint64_t at = 0;
    static int v = -1;
    const uint64_t t = GetTickCount64();
    if (!at || t - at > 500) { at = t; v = RushDefaultArenaRow(); }
    return v;
}
// the arena a pick means for a run whose first boss is firstId
int RushArenaRowFor(const std::string& pick, const std::string& firstId) {
    if (pick == brush::kArenaFirstBoss) return RushRowById(firstId);
    if (pick.empty()) return RushDefaultArenaRow();
    return RushRowById(pick);
}
const char* RushArenaPickName(const std::string& pick) {
    if (pick == brush::kArenaFirstBoss) return "First boss's arena";
    if (pick.empty()) { const int r = RushDefaultArenaRowCached(); return r >= 0 ? g_rows[(size_t)r].name : "none available"; }
    return RushNameOf(pick);
}
// the run's arena row (fixed at the start); -1 = unknown (the run cannot go on)
int RushRunArenaRow() { return g_rush.e.empty() ? -1 : g_rushRunArena; }
const char* RushIdWhy(const std::string& id) { return brush::ValidId(id) ? RushRowWhy(RushRowById(id)) : "bad boss id"; }
