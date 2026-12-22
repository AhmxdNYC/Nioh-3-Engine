// Wall release after an inserted boss dies (part of boss_insert_game.h, rewrite M8).
#pragma once
// TASK #155338: an inserted boss has no kill script, so the arena walls its mission switched on (Stage::EnableCollision, e.g. the R1CBC
// arena wall 0x272771F9 at load, run 10 #155338) stay on after it dies. When it dies, every wall hash whose last switch since this
// mission start was 'enable' goes off through the game's own disable apply: 60A59C walks the loaded stages and calls
// 60A5FC(holder [e+0x30], hash, 1) for each; this does the same walk and call (byte-checked in BiCpInstall). Game thread only.
typedef void (*BiWallApplyFn)(uint64_t holder, uint32_t hash, uint8_t flag);
static uint32_t g_bi_wall_ms14; static uint32_t g_bi_wall_done;  // mission start the list belongs to / epoch already released
static void BiWallMission(uint32_t ms14) {
    if (ms14 == g_bi_wall_ms14) return;
    AcquireSRWLockExclusive(&g_bi_cp_lk);
    // keep switches made during this load (they arrive before ms14 is readable); drop older missions' ones
    if (g_bi_wall_ms14) g_bi_nwall = 0;
    ReleaseSRWLockExclusive(&g_bi_cp_lk);
    g_bi_wall_ms14 = ms14;
}
static __attribute__((noinline)) int BiWallOff(uint32_t hash) {
    uint64_t g = 0, b = 0, e = 0; int n = 0;
    if (!g_bi_cp_stages || !BiRdMem(g_bi_cp_stages, &g, 8) || !g || !BiRdMem(g + 0x19D8, &b, 8) || !BiRdMem(g + 0x19E0, &e, 8) || e < b || e - b > 64 * 8) return -1;
    const BiWallApplyFn apply = (BiWallApplyFn)GrFn(0x60A5FC);
    for (uint64_t p = b; p < e; p += 8) {
        uint64_t x = 0, holder = 0, base = 0, cnt = 0;
        if (!BiRdMem(p, &x, 8) || !x || !BiRdMem(x + 0x30, &holder, 8) || !holder) continue;
        if (!BiRdMem(holder + 0x180, &base, 8) || !BiRdMem(holder + 0x188, &cnt, 8) || !BiCpFind(BiRdMem, base, cnt, hash)) continue;
        __try { apply(holder, hash, 1); ++n; } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
    }
    return n;
}
// Another boss still alive (the native boss HUD rows, KbCollectHud) keeps its walls: run 10 #155338 had the
// native Yamagata alive next to the insert. Release waits until no other boss lives (its own kill script may drop them first).
static __attribute__((noinline)) int BiOtherBossAlive(uint64_t ins) {
    uint64_t l[KB_MAX]; const int n = KbCollectHud(l, KB_MAX, 0);  // the native boss HUD rows (common/boss_hud_read.h)
    for (int i = 0; i < n; ++i) { uint64_t cur = 1, mx = 0; int dead = 0; if (l[i] && l[i] != ins && !ActorDeadNow(l[i], &dead, &cur, &mx)) return 1; }
    return 0;
}
static void BiWallReleaseTick(void) {
    if (!g_cfg_bi_wr || g_bi_cp_ok != 1 || !g_bi_h || g_bi_wall_done == g_bi.epoch || !BiActorDead()) return;
    static uint32_t waitLogged;
    if (BiOtherBossAlive(ActorByHandle(g_bi_h))) {
        if (waitLogged != g_bi.epoch) { waitLogged = g_bi.epoch; Log("BOSSINSERT WALLRELEASE inserted boss 0x%X dead: another boss is alive, its walls stay until it dies", g_bi_h); }
        return;
    }
    g_bi_wall_done = g_bi.epoch;
    BiCpSeenE l[BI_CP_SEEN]; int n;
    AcquireSRWLockExclusive(&g_bi_cp_lk); n = g_bi_nwall; memcpy(l, g_bi_wall, sizeof l); ReleaseSRWLockExclusive(&g_bi_cp_lk);
    int on = 0;
    for (int i = 0; i < n; ++i) {
        if (l[i].kind != 1) continue;
        ++on;
        // TASK #156432: only the walls the mission's own boss fight switches on (arena_scan.h AsArenaWall, from the mission script)
        const int aw = AsArenaWall(g_bi_cfg.mission, l[i].hash);
        if (aw != 1) {
            Log("BOSSINSERT WALLRELEASE inserted boss 0x%X dead: wall 0x%08X kept (%s mission 0x%X)", g_bi_h, l[i].hash,
                aw == 0 ? "not switched on by the boss fight of" : "no arena wall known from the game data for", g_bi_cfg.mission);
            continue;
        }
        const int r = BiWallOff(l[i].hash);
        Log("BOSSINSERT WALLRELEASE inserted boss 0x%X dead: wall 0x%08X %s", g_bi_h, l[i].hash,
            r > 0 ? "switched off" : r == 0 ? "not in a loaded stage" : r == -1 ? "stage list unreadable" : "disable faulted");
    }
    if (!on) Log("BOSSINSERT WALLRELEASE inserted boss 0x%X dead: no wall switched on since mission start (%d switches)", g_bi_h, n);
}
