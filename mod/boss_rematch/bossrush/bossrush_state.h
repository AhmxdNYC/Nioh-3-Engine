// bossrush_state.h - Boss Rush state: the saved settings (Nioh3BossRematch_bossrush.txt, temp + atomic replace like the favorites
// file), the run, the overlay lines and the per-boss readiness checks (the same checks as Boss Matches' arena Fight now).
// Included by rematch.cpp inside its UI namespace (with the other bossrush_*.h, before menu/boss_rush_menu.h).
brush::Settings g_rushCfg;
bool g_rushCfgLoaded = false;
brush::Run g_rush;
brush::WinWatch g_rushWin;
rcore::TitleWatch g_rushTitle;
int g_rushCopySrc = brush::kStory;
uint32_t g_rushDeathSeen = 0, g_rushRefusals0 = 0, g_rushStarts0 = 0;
long g_rushFights0 = 0;
int g_rushRetPrev = 0;
char g_rushWait[96] = "";  // gate the queued boss is waiting on (shown in the menu and the overlay)
uint64_t g_rushDoneShowUntil = 0;
SRWLOCK g_rushOvLock = SRWLOCK_INIT;
char g_rushOv[2][64] = {};
uint32_t g_rushOvC[2] = {};
int g_rushOvN = 0;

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
// the ids of the selected run (preset from the live catalogue, or the custom list)
std::vector<std::string> RushListIds(int preset) {
    return preset == brush::kCustom ? g_rushCfg.custom : brush::PresetIds(preset, g_rows);
}
// nullptr = this boss can be requested now (the same checks as Boss Matches' arena Fight now), else the reason
const char* RushRowWhy(int row) {
    if (row < 0 || (size_t)row >= g_rows.size()) return "not in the boss catalogue";
    const Row& r = g_rows[(size_t)row];
    if (r.route == rcore::kE) return "a Picture Scroll has no boss arena";
    if ((r.route != rcore::kR && r.route != rcore::kH && r.route != rcore::kD) || !r.missionId) return "no Fight now route";
    if (const char* dlc = DlcLockForRow(row)) return dlc;
    const uint8_t st = g_status[(size_t)row].load();
    if (st == 0) return "progress not read yet (open Boss Matches once)";
    if (st != 2) return "not beaten yet on this save";
    return CanArena(row);  // Boss Matches' arena Fight now checks (CanMatchArena without its progress fallback: beaten bosses only)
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
// the run's arena row (One arena mode): the picked boss's arena, or the run's first boss's; -1 = own arenas
int RushRunArenaRow() {
    if (g_rushCfg.arena != brush::kArenaOne || g_rush.e.empty()) return -1;
    return g_rushCfg.arenaBoss.empty() ? RushRowById(g_rush.e[0].id) : RushRowById(g_rushCfg.arenaBoss);
}
// the boss arenas the One arena picker offers (catalogue order): every row Boss Matches can travel to
std::vector<int> RushArenaRows() {
    std::vector<int> v;
    for (size_t i = 0; i < g_rows.size(); ++i) if (!RushArenaWhy((int)i)) v.push_back((int)i);
    return v;
}
const char* RushIdWhy(const std::string& id) { return brush::ValidId(id) ? RushRowWhy(RushRowById(id)) : "bad boss id"; }
