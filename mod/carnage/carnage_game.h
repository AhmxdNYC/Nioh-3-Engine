// carnage_game.h - Carnage Select's game side (Nioh3Carnage.dll): Carnage floor / Commander start. Was Training's
// menu/tr_carnage.h (Player tab rows 'Carnage floor', 'Depths layout', 'Carnage start'; human 2026-12-18), before that Boss Rematch's
// rematch.cpp ExecCarnage. Original work: Zack7214 (a62fc58e9 / 285313c8b). Since 2.0.28 its own mod: the menu (carnage_page.h)
// queues the pick; its own Core tick (Nioh3Mod_Init, common/mod_tick.h) runs it on the game thread once nothing blocks it (menu
// closed, offline, a save loaded, no Training session), or says why in a toast after 8 s. Needs no other mod, only the Trips tool. Pure rules: carnage_calc.h.
// Included by carnage.cpp inside namespace carnage (after carnage_read.h: the SEH-guarded reads, scans and the toast).
// ---- human 2026-12-18 Carnage floor / Commander start (rows 'Carnage floor', 'Depths layout', 'Carnage start') ----
// The whole Battlefield of Carnage (Depths too) is mission 0x7B58 (+ one field mission per battleground), started by the game's
// CarnageRequest(block*, u8 slot, u32 startOverride, params*) with a 12-byte block {u32 seed, u8 floor 1-100, u8 mode 1 field /
// 2 Commander / 3 Floor Boss, u8 Commander slot 1-5, u8 0, u8 reached}. The game's own callers: the Shrine floor menu (mode 1,
// slot 0), the Commander gate RequestAreaBossMission (mode 2, slot from the run) and the Floor Boss gate RequestLevelBossMission
// (mode 3). On load the game rebuilds the whole run from (seed, floor), so a Commander or the Floor Boss can be started directly.
// Depths floors (21-100) take the 5 Commanders and the Floor Boss of one 'template' floor 1-20 picked from the seed by the game's
// CarnageTemplate(seed, floor) (F61824 on 3.0.2); a wanted layout = retry seeds until it returns that floor. Nothing is written to
// the save or to progress by this code; the game's own clear logic runs after a win as usual (a win can raise your reached floor).
// Not on a game build without DLC2 code (no CarnageRequest / CarnageTemplate): every start is refused with "not on this game version".
// The start itself (the byte patterns, the seed, the game's call, the queue) is the Trips tool's carnage_start since 2.0.29: One boss starts the bosses
// that only stand here the same way (mod/tools/trips/trips_carnage.h).
const N3TripsApi* CwTrips() {
    const N3TripsApi* t = (const N3TripsApi*)MtSvc(N3_TRIPS_SVC, N3_TRIPS_VERSION);
    return t && N3_SVC_HAS(t, N3TripsApi, carnage_start) && t->carnage_start ? t : nullptr;
}
const char* CwNoStart() {  // nullptr = the start is there
    const N3TripsApi* t = CwTrips();
    return !t ? "the Arena Trip tool is not loaded" : t->caps & N3TRIPS_CAP_CARNAGE ? nullptr : g_codeWhy ? g_codeWhy : "the game's Carnage functions were not found in this game version";
}
const char* CwTargetName(int t) {
    static const char* const n[] = {"start of the floor", "Commander 1", "Commander 2", "Commander 3", "Commander 4", "Commander 5", "Floor Boss"};
    return t >= 0 && t <= 6 ? n[t] : "?";
}
// floors 1-20: the 5 Commanders (slot order, Commander table /2B/AED6AE3E) and the Floor Boss (same on 3.00.01 and 3.0.2)
const char* const kCwNames[20][6] = {
    {"Mezuki", "Gozuki", "Enenra", "Onryoki", "Joro-gumo", "Deathblade Demon"},
    {"Great Tengu", "Bloodedge Demon", "Tatarimokke", "Nuribotoke", "Kamaitachi", "Ibaraki Doji"},
    {"Jakotsu-baba", "Kasha", "Onryoki", "Hino-enma", "Ryomen Sukuna", "Boarhead Demon"},
    {"Great Tengu", "Nue", "Shuten Doji", "Otoroshi", "Minamoto no Yoshitsune", "Deathblade Demon"},
    {"Baba Nobuharu", "Nuribotoke", "Hino-enma", "Yamagata Masakage", "Tsuchigumo", "Takeda Shingen"},
    {"Shuten Doji", "Gozuki", "Giant Toad", "Otoroshi", "Yatsu-no-Kami", "Feathered Demon"},
    {"Okita Soji", "Onmoraki", "Joro-gumo", "Gozuki", "Kasha", "Tokugawa Yoshinobu"},
    {"Enenra", "Tatarimokke", "Yatsu-no-Kami", "Tsuchigumo", "Yamahime", "Yui Shosetsu"},
    {"Yamagata Masakage", "Fabricated Warrior", "Kamaitachi", "Gozuki", "Baba Nobuharu", "Takeda Shingen"},
    {"Minamoto no Yoshitsune", "Mezuki", "Kajiwara Kagetoki", "Yatsu-no-Kami", "Bloodedge Demon", "Minamoto no Yoritomo"},
    {"Hiruko", "Tokugawa Kunimatsu", "Okita Soji", "Takasugi Shinsaku", "Amakusa Shiro", "Deathblade Demon"},
    {"Joro-gumo", "Ibaraki Doji", "Enenra", "Hino-enma", "Tsuchigumo", "Shuten Doji"},
    {"Kanai Hanbei", "Yamahime", "Onmoraki", "Onryoki", "Amakusa Shiro", "Rodrigo"},
    {"Takasugi Shinsaku", "Feathered Demon", "Hiruko", "Kajiwara Kagetoki", "Takeda Shingen", "Demon of Obsession"},
    {"Yamahime", "Nue", "Giant Toad", "Minamoto no Yoshitsune", "Boarhead Demon", "Demon of Pride"},
    {"Baba Nobuharu", "Yamagata Masakage", "Great Tengu", "Takeda Shingen", "Tatarimokke", "Minamoto no Yoritomo"},
    {"Tokugawa Yoshinobu", "Ryomen Sukuna", "Nue", "Jakotsu-baba", "Nuribotoke", "Demon of Envy"},
    {"Yui Shosetsu", "Boarhead Demon", "Kanai Hanbei", "Yamagata Masakage", "Feathered Demon", "Rodrigo"},
    {"Demon of Pride", "Demon of Obsession", "Demon of Envy", "Tokugawa Kunimatsu", "Shuten Doji", "Hiruko"},
    {"Takeda Shingen", "Minamoto no Yoritomo", "Tokugawa Yoshinobu", "Yui Shosetsu", "Rodrigo", "Deathblade Demon"},
};
const char* CwWho(int layout, int target) {  // layout 1-20 (the floor whose Commanders / Floor Boss are used), target 1-6
    return layout >= 1 && layout <= 20 && target >= 1 && target <= 6 ? kCwNames[layout - 1][target - 1] : "";
}

int CwReached() {  // highest floor you can pick in the game's own floor menu (mission state +0x58), -1 unreadable
    if (!g_grReady.load()) return -1;
    const uint32_t r = Grva(0x47514D0);  // g:MissionMgr (common/rvas_gen.h, by pattern on any build)
    const uint64_t g = r ? (uint64_t)(B + r) : 0;
    uint64_t mm = 0, ms = 0;
    uint8_t v = 0;
    return g && CwRd(g, &mm, 8) && mm && CwRd(mm + 8, &ms, 8) && ms && CwRd(ms + 0x58, &v, 1) ? (int)v : -1;
}
void CwRefuse(const char* why) {
    Log("Carnage: start refused: %s", why);
    CwToast(cOrange, 6000, "Carnage start: %s", why);
}
// Game thread (CarnageTick), once CarnageWhy() is clear and the menu is closed.
void ExecCarnage(int arg) {
    const carn::Pick pick = carn::UnpackPick(arg);
    const int floor = pick.floor, layout = pick.layout, target = pick.target;
    if (!carn::PickOk(pick)) return CwRefuse("bad pick");
    if (const char* no = CwNoStart()) return CwRefuse(no);
    N3CarnageReq r = {sizeof r, floor, layout, target, "Carnage", 0, 0};
    if (CwTrips()->carnage_start(&r) != 1) {  // also checks the DLCs again, fail-closed
        char why[160] = "";
        CwTrips()->last_refusal(why, sizeof why);
        return CwRefuse(why[0] ? why : "refused");
    }
    const int tpl = r.shown;
    const uint32_t seed = r.seed;
    Log("Carnage: floor %d, layout of floor %d, %s%s%s, seed %07X", floor, tpl, CwTargetName(target), target ? ": " : "", target ? CwWho(tpl, target) : "", seed);
    const char* const wide = floor > 20 && target == 6 ? DepthsPredict(seed) : nullptr;  // Depths: all floor bosses
    if (target) CwToast(cGreen, 8000, "Carnage floor %d: %s - %s%s", floor, CwTargetName(target), wide ? wide : CwWho(tpl, target), floor > 20 && tpl > 0 ? " (Depths)" : "");
    else CwToast(cGreen, 8000, "Carnage floor %d: start of the floor%s", floor, floor > 20 ? " (Depths)" : "");
}
// The menu's pick, taken by the game-thread tick (0 = none).
std::atomic<int> g_cwPend{0};
std::atomic<ULONGLONG> g_cwPendAt{0};
// Core v4 tick (game thread, gated by [Mods] Carnage: Core skips it while the mod is off).
void CarnageTick(void*) {
    DepthsTick();
    const int arg = g_cwPend.load();
    if (!arg) return;
    char busy[160] = "";
    const N3TripsApi* t = CwTrips();
    const char* why = !g_grReady.load() ? "the game is still starting" : (pk::MenuOpen() || MtMenuOpen()) ? "close the menu first" : CarnageWhy();
    if (!why && t && !t->can_start(0, busy, sizeof busy)) why = busy[0] ? busy : "a trip is running";  // loading, paused, a trip of another mode
    if (why) {
        if (GetTickCount64() - g_cwPendAt.load() > 8000) { g_cwPend.store(0); CwRefuse(why); }
        return;
    }
    g_cwPend.store(0);
    ExecCarnage(arg);
}
