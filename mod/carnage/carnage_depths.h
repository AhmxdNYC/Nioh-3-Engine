// carnage_depths.h - 'Depths: all floor bosses' (Nioh3Carnage.dll), the game side: with the row ON the Floor Boss of a Depths floor
// (21-100) is any of 50 bosses instead of the game's 14. Original feature: Zack7214 (public v2.0.28). Rules and the pool: depths_calc.h.
// The game fills the Floor Boss in one function, BossInfo(seed, template floor, r8, floor kind, out), called from two places (the run build
// and the gate / name helper). Both calls go through a stub to DepthsBoss<0/1>: the game's function first, then the swap. Only the boss
// changes: arena, floor, level, rewards, save and progress stay the game's. BossInfo and the callers are found by their bytes on any
// version; not exactly one BossInfo with two callers = nothing is patched and the row says so. Row OFF (the default) = nothing is
// patched; turned OFF later, or the mod switched off, the calls pass straight through.
// Included by carnage.cpp inside namespace carnage, after carnage_read.h and before carnage_game.h.
constexpr const char* kDepthsInfoPat =
    "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 56 48 83 EC 30 83 48 EC FF 45 33 F6 48 8B 74 24 60 40 8A FA 44 89 70 E8 "
    "F2 0F 10 40 E8 44 89 70 F0 41 8B C6 F2 0F 11 06 89 46 08 E8 ?? ?? ?? ?? 48 8B 2D ?? ?? ?? ?? 40 8A D7 88 46 08 48 8B 9D 00 0B 00 00 "
    "48 8B 4B 20 E8 ?? ?? ?? ?? 8B D0 48 8B CB E8 ?? ?? ?? ?? 48 85 C0 74 28 0F B7 50 24 48 8B 8D 10 0B 00 00 E8";
constexpr uint32_t kDepthsDbAt = 0x44;     // in BossInfo: mov rbp,[rip+X] = the game's data root
constexpr uint32_t kDepthsTableOff = 0xB10;  // data root -> the spawn table object (BossInfo's own read, in the pattern)
using DepthsInfoFn = uint64_t (*)(uint32_t, uint64_t, uint64_t, uint64_t, uint8_t*);

std::atomic<int> g_dpOn{0};                // [Carnage] DepthsAllBosses
std::atomic<int> g_dpState{0};             // 0 not tried, 1 being installed, 2 in, -1 not available
std::atomic<bool> g_dpDlc{false}, g_dpSolo{false};  // DepthsTick: both DLCs confirmed / the game says offline. Unknown = the game's own boss
std::atomic<uintptr_t> g_dpPrev[2] = {};
std::atomic<uintptr_t> g_dpRoot{0};
std::atomic<uint32_t> g_dpLogged{0xFFFFFFFFu};
char g_dpWhy[128] = "";

bool DepthsLive(uint32_t kind) { return carn::SwapOk(kind, g_dpOn.load() == 1, MtModOn() != 0, g_dpDlc.load(), g_dpSolo.load()); }
// spawn table: [root + 0xB10] -> [obj] -> {u32, u32 count, rows of 0x1C}
bool DepthsTable(const uint8_t** rows, uint32_t* n) {
    uint64_t db = 0, obj = 0, data = 0;
    const uintptr_t g = g_dpRoot.load();
    if (!g || !CwRd(g, &db, 8) || !db || !CwRd(db + kDepthsTableOff, &obj, 8) || !obj || !CwRd(obj, &data, 8) || !data || !CwRd(data + 4, n, 4) || !*n || *n > 4096) return false;
    *rows = (const uint8_t*)(data + 8);
    return true;
}
struct DepthsSwap { carn::PoolPick pick; uint32_t was, now; uint16_t key; };
// 1 = done (out == nullptr: only looked up), 0 = no pool, -1 = the table is not readable. No C++ objects with destructors: SEH frame.
__attribute__((noinline)) int DepthsPick(uint32_t seed, uint8_t* out, DepthsSwap* s) {
    const uint8_t* rows = nullptr;
    uint32_t n = 0;
    if (!DepthsTable(&rows, &n)) return -1;
    __try {
        if (out) memcpy(&s->was, out, 4);
        s->pick = carn::PickBoss(rows, n, seed);
        if (s->pick.row < 0) return 0;
        const uint8_t* r = rows + (size_t)s->pick.row * carn::kSpawnRow;
        s->now = carn::RowChar(r);
        s->key = carn::RowKey(r);
        if (out) carn::FillBoss(out, r);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
const char* DepthsName(uint16_t key) { const char* n = carn::BossOf(key); return n ? n : "a boss of the wide pool"; }
// The Floor Boss a Depths start with this seed gets, for the toast; nullptr = the game's own.
const char* DepthsPredict(uint32_t seed) {
    DepthsSwap s = {};
    return DepthsLive(2) && g_dpState.load() == 2 && DepthsPick(seed, nullptr, &s) == 1 ? DepthsName(s.key) : nullptr;
}
template <int Site> uint64_t DepthsBoss(uint32_t seed, uint64_t tpl, uint64_t r8, uint64_t kind, uint8_t* out) {
    const uint64_t r = ((DepthsInfoFn)g_dpPrev[Site].load())(seed, tpl, r8, kind, out);
    if (!out || !DepthsLive((uint32_t)kind)) return r;
    DepthsSwap s = {};
    const int ok = DepthsPick(seed, out, &s);
    if (g_dpLogged.exchange(seed) != seed || ok != 1)  // one line per floor: the game asks more than once
        Log("Carnage: Depths floor (seed %07X, layout of floor %d): %s", seed, (int)(uint8_t)tpl,
            ok == 1 ? DepthsName(s.key) : ok ? "the spawn table is not readable, the game's own Floor Boss stays" : "no boss pool, the game's own Floor Boss stays");
    if (ok == 1 && s.was != s.now) { static std::atomic<int> k{0}; if (k.fetch_add(1) < 40) Log("Carnage:   character %X -> %X, pool %d rows / %d bosses", s.was, s.now, s.pick.rows, s.pick.bosses); }
    return r;
}
int DepthsFail(const char* why) {
    snprintf(g_dpWhy, sizeof g_dpWhy, "%s", why);
    Log("Carnage: Depths all floor bosses is not available: %s (nothing patched)", why);
    PSkip_Off("Carnage", "Depths all floor bosses", "DepthsAllBosses");
    g_dpState.store(-1);
    return 0;
}
__attribute__((noinline)) int DepthsCallers(uintptr_t fn, uintptr_t* out, int cap) {
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + ((const IMAGE_DOS_HEADER*)B)->e_lfanew);
    const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt);
    int k = 0;
    __try {
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i)
            if (sh[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)
                k = carn::CallersOf((const uint8_t*)(B + sh[i].VirtualAddress), sh[i].Misc.VirtualSize, B + sh[i].VirtualAddress, fn, out, cap, k);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    return k;
}
// Once, off the game thread (the worker at start when the row is saved ON, else the menu when it goes ON). 1 = in.
int DepthsInstall(const Nioh3CoreApi* core) {
    if (!g_grReady.load()) return 0;
    int none = 0;
    if (!g_dpState.compare_exchange_strong(none, 1)) return g_dpState.load() == 2;
    const uintptr_t fn = CwScan(kDepthsInfoPat);
    if (!fn) return DepthsFail("the game's Floor Boss code was not found in this game version");
    int32_t disp = 0;
    if (!CwRd(fn + kDepthsDbAt + 3, &disp, 4)) return DepthsFail("the game's Floor Boss code is not readable");
    g_dpRoot.store(fn + kDepthsDbAt + 7 + (intptr_t)disp);
    uintptr_t at[2] = {};
    if (const int n = DepthsCallers(fn, at, 2); n != 2) {
        char b[96];
        snprintf(b, sizeof b, "the game asks for its Floor Boss from %d places, not 2", n);
        return DepthsFail(b);
    }
    const uint64_t det[2] = {(uint64_t)&DepthsBoss<0>, (uint64_t)&DepthsBoss<1>};
    if (core && core->hook_claim)
        for (const uintptr_t a : at) if (!core->hook_claim(a, 5, "Carnage")) return DepthsFail("another mod owns this place in the game");
    uint8_t* const page = HcNearPage((const uint8_t*)at[0], 0x1000);
    if (!page) return DepthsFail("no free memory near the game's code");
    int ok = 0;
    for (int i = 0; i < 2; ++i) {
        uint8_t* const s = page + i * 16;
        s[0] = 0x48; s[1] = 0xB8; memcpy(s + 2, &det[i], 8); s[10] = 0xFF; s[11] = 0xE0;  // mov rax,detour | jmp rax
        FlushInstructionCache(GetCurrentProcess(), s, 12);
        ok += HcChainCall((uint8_t*)at[i], (uintptr_t)s, [](void* c, uintptr_t prev) { ((std::atomic<uintptr_t>*)c)->store(prev); }, &g_dpPrev[i], nullptr) == HC_OK;
    }
    Log("Carnage: Depths all floor bosses: BossInfo +%llX, called at +%llX and +%llX, %d of 2 redirected", (unsigned long long)(fn - B), (unsigned long long)(at[0] - B),
        (unsigned long long)(at[1] - B), ok);
    if (!ok) return DepthsFail("the game's code could not be changed");
    g_dpState.store(2);  // one of the two alone still gives the same boss: the pick depends on the seed only
    return 1;
}
// Game thread, every frame; works once a second. Online is only believed while the game has its play-mode object: a loading screen
// without one keeps the last answer, so the run and the Floor Boss of one floor always agree.
void DepthsTick() {
    static ULONGLONG next = 0;
    const ULONGLONG t = GetTickCount64();
    if (g_dpOn.load() != 1 || !g_grReady.load() || t < next) return;
    next = t + 1000;
    g_dpDlc.store(OwnsDlcBit(8) == 1 && OwnsDlcBit(9) == 1);
    const int online = N3OnlineRead();
    uint64_t pm = 0;
    if (online < 0) g_dpSolo.store(false);
    else if (CwRd(g_n3_pm, &pm, 8) && pm) g_dpSolo.store(online == 0);
}
