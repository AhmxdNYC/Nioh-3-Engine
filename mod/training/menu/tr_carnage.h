// tr_carnage.h - Carnage floor / Commander start (Player tab rows 'Carnage floor', 'Depths layout', 'Carnage start'; human 2026-12-18).
// Included by menu/training_pages.cpp. Moved from Boss Rematch (rematch.cpp ExecCarnage) with the Player tab: Training starts it itself,
// on its own game-thread pump (TrPagesGameTick), so the row works with Boss Rematch off. Every game function is found by its byte
// pattern (any build). The menu queues the pick; the pump runs it once nothing blocks it (menu closed, offline, a save loaded), or
// says why in a toast after 8 s.
// ---- human 2026-12-18 Carnage floor / Commander start (Player Training Tools rows 'Carnage floor', 'Depths layout', 'Carnage start') ----
// The whole Battlefield of Carnage (Depths too) is mission 0x7B58 (+ one field mission per battleground), started by the game's
// CarnageRequest(block*, u8 slot, u32 startOverride, params*) with a 12-byte block {u32 seed, u8 floor 1-100, u8 mode 1 field /
// 2 Commander / 3 Floor Boss, u8 Commander slot 1-5, u8 0, u8 reached}. The game's own callers: the Shrine floor menu (mode 1,
// slot 0), the Commander gate RequestAreaBossMission (mode 2, slot from the run) and the Floor Boss gate RequestLevelBossMission
// (mode 3). On load the game rebuilds the whole run from (seed, floor), so a Commander or the Floor Boss can be started directly.
// Depths floors (21-100) take the 5 Commanders and the Floor Boss of one 'template' floor 1-20 picked from the seed by the game's
// CarnageTemplate(seed, floor) (F61824 on 3.0.2); a wanted layout = retry seeds until it returns that floor. Nothing is written to
// the save or to progress by this code; the game's own clear logic runs after a win as usual (a win can raise your reached floor).
constexpr const char* kCwReqPat = "48 8B C4 48 89 58 08 4C 89 48 20 88 50 10 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0 00 00 00 8A 51 04 48 8B F1 8B 09 41 8B F8";
constexpr const char* kCwTplPat = "48 89 5C 24 08 48 89 74 24 10 44 88 44 24 18 55 57 41 56 48 8B EC 48 83 EC 40 48 8B 05 ?? ?? ?? ?? 8B F1 40 8A FA 48 8B 98 00 0B 00 00 48 8B 4B 20 E8 ?? ?? ?? ?? 8B D0 48 8B CB E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 80 78 2A 02";
std::atomic<int> g_cwArg{0};  // floor << 8 | layout << 3 | target (target 0 field, 1-5 Commander, 6 Floor Boss; layout 0 = random)
uintptr_t g_cwReq = 0, g_cwTpl = 0;
int g_cwResolved = 0;  // 0 not tried, 1 ok, -1 failed
// SEH-guarded game code / memory access lives on the C side (tr_pages_bridge.h), compiled with -fasync-exceptions.
uintptr_t CwScan(const char* pat) { return (uintptr_t)TrPagesScan(pat); }  // exactly one match in the exe's code, else 0
bool CwResolve() {
    if (g_cwResolved) return g_cwResolved > 0;
    g_cwReq = CwScan(kCwReqPat);
    g_cwTpl = CwScan(kCwTplPat);
    const uintptr_t base = (uintptr_t)GetModuleHandleW(nullptr);
    g_cwResolved = g_cwReq && g_cwTpl ? 1 : -1;
    Log("Training menu: Carnage start: CarnageRequest %s +%llX, CarnageTemplate %s +%llX", g_cwReq ? "found" : "NOT found", (unsigned long long)(g_cwReq ? g_cwReq - base : 0),
        g_cwTpl ? "found" : "NOT found", (unsigned long long)(g_cwTpl ? g_cwTpl - base : 0));
    if (g_cwResolved < 0) Log("Training menu: Carnage start is not on this game version (pattern miss)");
    return g_cwResolved > 0;
}
int CwTemplate(uint32_t seed, int floor) { return TrPagesCarnageTemplate((uint64_t)g_cwTpl, seed, floor); }  // game thread; -1 = fault
int CwCall(uint8_t* blk, const uint32_t* params) { return TrPagesCarnageCall((uint64_t)g_cwReq, blk, params); }  // 1 = fault
uint32_t CwSeed() {  // like the Shrine floor menu: 28 bits, low 16 never 0
    static uint64_t x = 0;
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    x ^= (uint64_t)q.QuadPart + 0x9E3779B97F4A7C15ull + (x << 6) + (x >> 2);
    x ^= x >> 33; x *= 0xFF51AFD7ED558CCDull; x ^= x >> 33;
    const uint32_t hi = (uint32_t)(x >> 16) & 0xFFFF, lo = (uint32_t)(x % 0xFFFEu) + 1;
    return ((hi << 16) | lo) & 0x0FFFFFFFu;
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
    const uint64_t g = TrPagesMissionMgr();
    uint64_t mm = 0, ms = 0;
    uint8_t v = 0;
    return g && CwRd(g, &mm, 8) && mm && CwRd(mm + 8, &ms, 8) && ms && CwRd(ms + 0x58, &v, 1) ? (int)v : -1;
}
// The mission queue (3 slots; the game's own request writes the free one): found by the instruction that loads it (any build).
constexpr const char* kCwQueuePat = "48 8D 0D ?? ?? ?? ?? 45 33 C0 83 79";
constexpr size_t kCwMaxSlot = 0x68;
uintptr_t CwQueue() {
    static uintptr_t q = 0;
    static int tried = 0;
    if (!tried) {
        tried = 1;
        const uintptr_t at = CwScan(kCwQueuePat);
        int32_t disp = 0;
        if (at && CwRd(at + 3, &disp, 4)) q = at + 7 + (intptr_t)disp - 8;
        Log("Training menu: Carnage start: mission queue %s", q ? "found" : "NOT found");
    }
    return q;
}
size_t CwSlotSize() { return TrPagesDlc2() ? 0x68u : 0x58u; }
void CwRefuse(const char* why) {
    Log("Training menu: Carnage start refused: %s", why);
    ToastF(cOrange, 6000, "Carnage start: %s", why);
}
// Game thread (TrPagesGameTick), once TrPagesCarnageWhy() is clear and the menu is closed.
void ExecCarnage(int arg) {
    const int floor = arg >> 8, layout = (arg >> 3) & 31, target = arg & 7;
    if (floor < 1 || floor > 100 || target > 6) return CwRefuse("bad pick");
    // 2026-12-19: fail-closed DLC gate (an unreadable check refuses)
    if (const char* no = n3cat::CarnageDlcRefusal(floor, OwnsDlcBit(8), OwnsDlcBit(9))) return CwRefuse(no);
    if (!CwResolve()) return CwRefuse("the game's Carnage functions were not found in this game version");
    uint32_t seed = CwSeed();
    int tpl = floor <= 20 ? floor : CwTemplate(seed, floor);
    if (tpl < 0) return CwRefuse("the game's layout pick faulted; nothing started");
    if (floor > 20 && layout >= 1 && layout <= 20) {
        int tries = 1;
        while (tpl != layout && tries < 4000) {
            seed = CwSeed();
            tpl = CwTemplate(seed, floor);
            if (tpl < 0) return CwRefuse("the game's layout pick faulted; nothing started");
            ++tries;
        }
        Log("Training menu: Carnage start: Depths floor %d layout of floor %d wanted -> seed %07X after %d tries (layout %d)", floor, layout, seed, tries, tpl);
        if (tpl != layout) return CwRefuse("no seed found for that Depths layout");
    }
    const uintptr_t queue = CwQueue();
    const size_t qSz = CwSlotSize(), qBytes = 3 * qSz;
    uint8_t before[3 * kCwMaxSlot] = {}, after[3 * kCwMaxSlot] = {};
    if (!queue || !CwRd(queue, before, qBytes)) return CwRefuse("mission queue not readable");
    int freeSlot = -1;
    for (int i = 0; i < 3 && freeSlot < 0; ++i) {
        uint32_t m = 0;
        memcpy(&m, before + (size_t)i * qSz + 4, 4);
        if (m == 0 && before[(size_t)i * qSz + 8] == 0) freeSlot = i;
    }
    if (freeSlot < 0) return CwRefuse("mission queue full");
    const int reached = CwReached();
    alignas(16) uint8_t blk[16] = {};
    memcpy(blk, &seed, 4);
    blk[4] = (uint8_t)floor;
    blk[5] = target == 0 ? 1 : target == 6 ? 3 : 2;
    blk[6] = target >= 1 && target <= 5 ? (uint8_t)target : 0;
    blk[7] = 0;
    blk[8] = reached >= 0 && floor <= reached ? 1 : 0;  // as the Shrine floor menu sets it
    alignas(16) uint32_t p[8] = {0x101, 0x1000000, 0x10100, 0, 0, 0, 0, 0};
    Log("Training menu: Carnage start: CarnageRequest({seed %07X, floor %d, mode %u, slot %u, 0, reached-flag %u}, 0, 0, {101 1000000 10100 0 0 0}) - %s%s%s, "
        "layout of floor %d, your reached floor %d, queue slot %d free",
        seed, floor, blk[5], blk[6], blk[8], CwTargetName(target), target ? ": " : "", target ? CwWho(tpl, target) : "", tpl, reached, freeSlot);
    if (CwCall(blk, p)) return CwRefuse("the game's request faulted; restart the game before trying again");
    uint32_t qid = 0;
    if (CwRd(queue, after, qBytes)) memcpy(&qid, after + (size_t)freeSlot * qSz + 4, 4);
    Log("Training menu: Carnage start: queued mission 0x%04X in slot %d", qid & 0xFFFF, freeSlot);
    if (!qid) return CwRefuse("the game did not queue the mission (nothing started)");
    if (target) ToastF(cGreen, 8000, "Carnage floor %d: %s - %s%s", floor, CwTargetName(target), CwWho(tpl, target), floor > 20 && tpl > 0 ? " (Depths)" : "");
    else ToastF(cGreen, 8000, "Carnage floor %d: start of the floor%s", floor, floor > 20 ? " (Depths)" : "");
}
// The menu's pick, taken by the game-thread pump (0 = none).
std::atomic<int> g_cwPend{0};
std::atomic<ULONGLONG> g_cwPendAt{0};
void CarnageTick() {
    const int arg = g_cwPend.load();
    if (!arg) return;
    const char* why = pk::MenuOpen() ? "close the menu first" : TrPagesCarnageWhy();
    if (why) {
        if (GetTickCount64() - g_cwPendAt.load() > 8000) { g_cwPend.store(0); CwRefuse(why); }
        return;
    }
    g_cwPend.store(0);
    ExecCarnage(arg);
}
