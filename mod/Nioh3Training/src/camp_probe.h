// camp_probe.h - LOG-ONLY probe for enemy camps (TODO 5.5 / 3.19, tests T58 / T59, DESIGN 8.10 / 8.11). Changes nothing in the game.
// Reads the script placement registry (the same table PickOwnerEx walks): u32 placement id + wrapper pointer; wrapper[0] = live actor, actor+0x2B8 = char id, actor+0x110 = x y z (cm).
// Commands: `campscan [radiusM]`  one snapshot of every registered live enemy actor within radius (default 80 m): placement id, char id, distance, pos, team.
//           `campwatch <0|1> [radiusM]`  every 500 ms log placements that appear / disappear within the radius (group creation, deaths) and the live count.
// The placement ids can be matched offline against placements/placements_pos.csv (record names, camp sets). Cross-check the 0/N counter by eye.
// 2026-12-03 20:50: every line also gives the actor's SCRIPT GROUP ids (FINDINGS 27: [actor+0xF8] = group object, up to 5 u32 group ids at +0x24..+0x37, the list
// Character::IsGroupNoticePlayer / +2BE43C tests). A camp created with Character::CreateGroupEnemy should show one shared group id = the conquest group; count its members vs 0/N.
static int g_cp_watch; static float g_cp_radius = 8000.0f; static uint32_t g_cp_seen[1024]; static int g_cp_nseen; static ULONGLONG g_cp_t;
static uint32_t g_cp_grp[1024][5];   // script group ids per collected actor (0 / 0xFFFFFFFF = none, printed raw)
static void CpGroups(uint64_t live, uint32_t* g) { uint64_t o = 0; for (int k = 0; k < 5; ++k) g[k] = 0; if (Rd64(live + 0xF8, &o) && o) for (int k = 0; k < 5; ++k) g[k] = *(uint32_t*)(o + 0x24 + 4 * k); }
static const char* CpGrpStr(const uint32_t* g, char* b, int n) { int o = 0; b[0] = 0; for (int k = 0; k < 5 && o < n - 12; ++k) if (g[k] && g[k] != 0xFFFFFFFFu) o += snprintf(b + o, n - o, "%s%u", o ? "," : "", g[k]); if (!o) snprintf(b, n, "-"); return b; }
static __attribute__((noinline)) int CpCollect(uint32_t* ids, uint32_t* chr, float* dist, float* pos, int* team, int cap) {
    int n = 0; uint64_t cm = 0, c0 = 0, me = PlayerChar();
    __try {
        Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0;
        uint64_t* reg = *(uint64_t**)(c0 + 0x48); if (!reg) return 0;
        uint64_t arr = reg[0], cnt = reg[1]; float pp[4] = {0, 0, 0, 0};
        if (me) memcpy(pp, (void*)(me + 0x110), 16);
        for (uint64_t i = 0; i < cnt && n < cap; ++i) {
            uint32_t id = *(uint32_t*)(arr + i * 16); uint64_t w = *(uint64_t*)(arr + i * 16 + 8), live = 0, c = 0;
            if (id <= 1 || id >= 0x10000000 || !w) continue;
            if (!Rd64(w, &live) || !live || live == me) continue;
            if (!Rd64(live + 0x2B8, &c)) continue;
            float xyz[4]; memcpy(xyz, (void*)(live + 0x110), 16);
            const float dx = xyz[0] - pp[0], dz = xyz[2] - pp[2], d = sqrtf(dx * dx + dz * dz);
            if (d > g_cp_radius) continue;
            ids[n] = id; chr[n] = (uint32_t)c; dist[n] = d; pos[n * 3] = xyz[0]; pos[n * 3 + 1] = xyz[1]; pos[n * 3 + 2] = xyz[2]; team[n] = ActorTeam(live);
            if (n < 1024) CpGroups(live, g_cp_grp[n]); ++n;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return n; }
    return n;
}
static void CampScan(const char* why) {
    static uint32_t ids[1024], chr[1024]; static float dist[1024], pos[3072]; static int team[1024];
    const int n = CpCollect(ids, chr, dist, pos, team, 1024);
    Log("CAMP scan (%s): %d registered live actors within %.0f m", why, n, g_cp_radius / 100.0f);
    char gb[64];
    for (int i = 0; i < n; ++i) Log("  CAMP placement %u chr %u dist %.1f m pos %.0f %.0f %.0f team %d groups %s", ids[i], chr[i], dist[i] / 100.0f, pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2], team[i], CpGrpStr(g_cp_grp[i], gb, sizeof gb));
}
static void CampWatchTick(void) {
    if (!g_cp_watch) return;
    const ULONGLONG now = GetTickCount64(); if (now - g_cp_t < 500) return; g_cp_t = now;
    static uint32_t ids[1024], chr[1024]; static float dist[1024], pos[3072]; static int team[1024];
    const int n = CpCollect(ids, chr, dist, pos, team, 1024);
    int app = 0, gone = 0;
    for (int i = 0; i < n; ++i) { int f = 0; for (int k = 0; k < g_cp_nseen; ++k) if (g_cp_seen[k] == ids[i]) { f = 1; break; }
        if (!f) { ++app; char gb[64]; Log("CAMP + placement %u chr %u dist %.1f m team %d groups %s (live now %d)", ids[i], chr[i], dist[i] / 100.0f, team[i], CpGrpStr(g_cp_grp[i], gb, sizeof gb), n); } }
    for (int k = 0; k < g_cp_nseen; ++k) { int f = 0; for (int i = 0; i < n; ++i) if (ids[i] == g_cp_seen[k]) { f = 1; break; }
        if (!f) { ++gone; Log("CAMP - placement %u gone (dead or despawned) (live now %d)", g_cp_seen[k], n); } }
    if (app || gone) { g_cp_nseen = n < 1024 ? n : 1024; for (int i = 0; i < g_cp_nseen; ++i) g_cp_seen[i] = ids[i]; }
}
