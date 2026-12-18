// Collision-wall / arena-box probe, log only (part of boss_insert_game.h, rewrite M8).
#pragma once
// TASK #155136: collision-wall / arena-box probe (log only, [BossInsert] CollProbe 1, default 0). Run 9 (#155125): no door gadget
// changes mode during the native R1CBC fight, so the wall kinds left (universal-optimizer docs/dev/boss-insert-arena.md s.9) are
// Stage::EnableCollision / DisableCollision (invisible stage pieces) and Mission::SetEnableBox. Hooks (each passes its args to the
// original and returns its result; logging only reads, BiRdMem):
//   2385730 enable maker (out, const u32* nameHash)   - called by Stage::EnableCollision 23AFB00 after 60C348(name, 0, 1)
//   60BC30  disable maker (out, const u32* nameHash)  - Stage::DisableCollision 60BAE4
//   A13880  SetEnableBox worker body (mgr, u32 box, u8 enable): A13878 starts 'test edx,edx; je ret', so the hook sits after that
//           jump (rcx/edx/r8b and rsp are still the entry ones); box record = 137C1C(1363D4(box), box), as A13878 itself does.
// Per piece: the apply (enable 1C0B120 / disable 60A59C) walks the stage list [45B9E58]+0x19D8..0x19E0, holder = [e+0x30], piece =
// D8D90 lower_bound on holder+0x180 (count +0x188), then 60A62A writes piece+0x10F = 1 (disabled) / 0 (enabled). The probe does the
// same walk read-only and logs the piece, its +0x10F state and float triples within 200 m of the insert point (position candidates
// with the 12 floats before / 7 after = transform rows), so a clamp box or a moved wall can be built from the same data.
// Installed at the first tick with CollProbe 1 (the native fight may switch walls before the insert fires); the hashes seen so far are
// re-read at gate snapshots 1 and 2 (needs GateProbe 1 for the snapshot schedule).
#define BI_CP_MAXLOG 300
static int g_bi_cp_ok = -1;
static uint64_t g_bi_cp_stages;  // address of the stage-list global (from 60A59C's own load)
static volatile LONG g_bi_cp_logs;
static SRWLOCK g_bi_cp_lk = SRWLOCK_INIT; static BiCpSeenE g_bi_cp_seen[BI_CP_SEEN]; static int g_bi_cp_nseen;
typedef uint64_t (*BiCpMkFn)(uint64_t out, uint64_t hashPtr);
typedef uint64_t (*BiCpBoxFn)(uint64_t mgr, uint64_t box, uint64_t enable);
static BiCpMkFn o_bi_cp_en, o_bi_cp_dis; static BiCpBoxFn o_bi_cp_box;
static int BiCpLogOk(void) { return InterlockedIncrement(&g_bi_cp_logs) <= BI_CP_MAXLOG; }
// Logs every loaded stage piece with this hash (one name can exist in several loaded stages).
static __attribute__((noinline)) void BiCpPieces(const char* tag, uint32_t hash) {
    uint64_t g = 0, b = 0, e = 0; int found = 0;
    if (!g_bi_cp_stages || !BiRdMem(g_bi_cp_stages, &g, 8) || !g || !BiRdMem(g + 0x19D8, &b, 8) || !BiRdMem(g + 0x19E0, &e, 8) || e < b || e - b > 64 * 8) {
        if (BiCpLogOk()) Log("BOSSINSERT COLLPROBE %s hash 0x%08X: stage list unreadable", tag, hash);
        return;
    }
    const float c[3] = {g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z};
    for (uint64_t p = b; p < e; p += 8) {
        uint64_t x = 0, holder = 0, r9 = 0, base = 0, cnt = 0, r60 = 0; uint32_t cls = 0;
        if (!BiRdMem(p, &x, 8) || !x || !BiRdMem(x + 0x30, &holder, 8) || !holder) continue;
        if (!BiRdMem(holder, &r9, 8) || !r9 || !BiRdMem(r9, &cls, 4) || (cls & 0xF) != 1 || !BiRdMem(r9 + 0x60, &r60, 8) || !r60) continue;
        if (!BiRdMem(holder + 0x180, &base, 8) || !BiRdMem(holder + 0x188, &cnt, 8)) continue;
        uint64_t inst = BiCpFind(BiRdMem, base, cnt, hash);
        if (!inst) continue;
        ++found;
        static __declspec(thread) uint8_t buf[0x400];
        uint8_t st = 0xFF; uint32_t f8 = 0; unsigned offs[3]; int n = 0;
        BiRdMem(inst + 0x10F, &st, 1); BiRdMem(inst + 0xF8, &f8, 4);
        if (BiRdMem(inst, buf, sizeof buf)) n = BiCpPosScan(buf, sizeof buf, c, 20000.0f, offs, 3);
        else if (BiRdMem(inst, buf, 0x200)) n = BiCpPosScan(buf, 0x200, c, 20000.0f, offs, 3);  // piece near a page end
        if (!BiCpLogOk()) return;
        Log("BOSSINSERT COLLPROBE %s hash 0x%08X: stage %u of %u, holder %p piece %p (%llu rows), +0x10F %u (%s), +0xF8 0x%X, %d position candidates",
            tag, hash, (unsigned)((p - b) / 8), (unsigned)((e - b) / 8), (void*)holder, (void*)inst, (unsigned long long)cnt, st,
            st == 0 ? "enabled" : st == 1 ? "disabled" : "?", f8, n);
        for (int i = 0; i < n; ++i) {
            float m[19] = {0}, d[3]; unsigned o = offs[i], s = o >= 0x30 ? o - 0x30 : 0;
            BiRdMem(inst + s, m, sizeof m); memcpy(d, buf + o, 12);
            const float dx = d[0] - c[0], dy = d[1] - c[1], dz = d[2] - c[2];
            if (!BiCpLogOk()) return;
            Log("BOSSINSERT COLLPROBE %s hash 0x%08X: +0x%X = %.1f %.1f %.1f (%.0f cm from insert) | from +0x%X: %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.1f %.1f %.1f %.4f | %.4f %.4f %.4f",
                tag, hash, o, d[0], d[1], d[2], sqrtf(dx * dx + dy * dy + dz * dz), s,
                m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15], m[16], m[17], m[18]);
        }
    }
    if (!found && BiCpLogOk()) Log("BOSSINSERT COLLPROBE %s hash 0x%08X: no loaded stage has this piece (%u stages)", tag, hash, (unsigned)((e - b) / 8));
}
static BiCpSeenE g_bi_wall[BI_CP_SEEN]; static int g_bi_nwall;  // TASK #155338: wall switches since this mission start (g_bi_cp_lk)
static __attribute__((noinline)) void BiCpMade(int kind, uint64_t hashPtr, uint64_t ret) {
    const char* what = kind == 1 ? "enable" : "disable"; uint32_t h = 0;
    if (!BiCpHashArg(BiRdMem, hashPtr, &h)) { if (g_cfg_bi_cp && BiCpLogOk()) Log("BOSSINSERT COLLPROBE %s: hash pointer %p unreadable", what, (void*)hashPtr); return; }
    AcquireSRWLockExclusive(&g_bi_cp_lk);
    BiCpSeenAdd(g_bi_cp_seen, &g_bi_cp_nseen, h, kind);
    if (!BiCpSeenAdd(g_bi_wall, &g_bi_nwall, h, kind) && g_bi_nwall >= BI_CP_SEEN) BiWallFull(g_bi_wall, &g_bi_nwall, h, kind);
    ReleaseSRWLockExclusive(&g_bi_cp_lk);
    if (!g_cfg_bi_cp) return;  // WallRelease alone: record only, no probe log
    if (BiCpLogOk()) Log("BOSSINSERT COLLPROBE %s collision hash 0x%08X at tick %lu, thread %lu, caller RVA %llX (queued; applied on the next gadget command pass)",
        what, h, GetTickCount(), GetCurrentThreadId(), (unsigned long long)(ret - B));
    BiCpPieces(what, h);
}
static uint64_t BiCpEn(uint64_t out, uint64_t hp) { uint64_t r = o_bi_cp_en(out, hp); BiCpMade(1, hp, (uint64_t)__builtin_return_address(0)); return r; }
static uint64_t BiCpDis(uint64_t out, uint64_t hp) { uint64_t r = o_bi_cp_dis(out, hp); BiCpMade(2, hp, (uint64_t)__builtin_return_address(0)); return r; }
static uint64_t BiCpBox(uint64_t mgr, uint64_t box, uint64_t en) {
    uint64_t r = o_bi_cp_box(mgr, box, en);
    if (!g_cfg_bi_cp) return r;  // #155915: probe log only (hook is installed only with CollProbe=1; WallRelease does not use it)
    uint64_t ret = (uint64_t)__builtin_return_address(0), set = 0, rec = 0; float f[9] = {0};
    __try {
        set = ((uint64_t (*)(uint32_t))(B + Grva(0x1363D4)))((uint32_t)box);
        if (set) rec = ((uint64_t (*)(uint64_t, uint32_t))(B + Grva(0x137C1C)))(set, (uint32_t)box);
    } __except (EXCEPTION_EXECUTE_HANDLER) { rec = 0; }
    const int ok = BiCpBoxRec(BiRdMem, rec, f);
    if (BiCpLogOk()) Log("BOSSINSERT COLLPROBE box %u %s at tick %lu, caller RVA %llX: set %p record %p%s centre %.1f %.1f %.1f rot %.1f %.1f %.1f size %.1f %.1f %.1f",
        (uint32_t)box, (uint8_t)en ? "enable" : "disable", GetTickCount(), (unsigned long long)(ret - B), (void*)set, (void*)rec, ok ? "" : " (unreadable)",
        f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8]);
    return r;
}
// Byte checks (v2.02 bytes, re/Nioh3.dump.exe), fail closed: any miss = no hook at all. Copied prologues have no rip-relative bytes.
static __attribute__((noinline)) int BiCpInstall(void) {
    static const struct { uint32_t rva, off; const char* pat; uint32_t off2; const char* pat2; } k[] = {
        {0x2385730, 0, "40 53 48 83 EC 30 48 8B D9 4C 8B C2 48 8D 4C 24 20 E8", 0, "48 89 5C 24 08 57 48 83 EC 20 48 8B FA 48 8B D9 E8"},  // enable maker: copy 17 (v2.02) or 16 (DLC2)
        {0x60BC30, 0, "48 89 5C 24 08 57 48 83 EC 20 48 8B FA 48 8B D9 E8", 0, 0},                     // disable maker, copy 16
        {0x60BC30, 0x33, "8B 17 48 8D 0D ?? ?? ?? ?? 49 89 08 41 89 50 08", 0, 0},                     // hash = [rdx] (u32)
        {0xA13878, 0, "85 D2 0F 84 8E 00 00 00 48 89 5C 24 08 48 89 7C 24 18 89 54 24 10 55 48 8B EC 48 83 EC 30 48 8B D9 41 8A F8 8B CA E8", 0, 0},  // hook at +8, copy 18
        {0xA13878, 0x2B, "8B 55 18 48 8B C8 E8", 0, 0},                                                 // 137C1C(set, box)
        {0xA13878, 0x6E, "40 88 79 20", 0, 0},                                                          // enable byte stored
        {0x23AFB00, 0x4C, "33 D2 48 8B C8 44 8D 42 01 E8", 0x51, "33 D2 44 8D 42 01 E8"},               // 60C348(name, 0, 1)
        {0x60A59C, 0xF, "48 8B 1D ?? ?? ?? ?? 48 8B F1 48 85 DB 74 30 48 8B BB E0 19 00 00 48 8B 9B D8 19 00 00", 0, 0},
        {0x60A59C, 0x34, "48 8B 48 30 48 85 C9 74 0B 8B 56 08 41 B0 01 E8", 0, 0},                      // disable: holder [e+0x30], flag 1
        {0x1C0B120, 0x31, "48 8B 48 30 48 85 C9 74 0B 8B 56 08 45 33 C0 E8", 0, 0},                     // enable: flag 0
        {0x60A5FC, 0, "48 83 EC 28 4C 8B 09 45 8A D8 4D 85 C9 74 1A 41 8B 01 24 0F 3C 01 75 11 49 83 79 60 00 74 0A E8",
                      0, "40 53 48 83 EC 20 4C 8B 09 41 8A D8 4D 85 C9 74 1A 41 8B 01 24 0F 3C 01 75 11 49 83 79 60 00 74 0A E8"},
        {0x60A62A, 0, "83 88 F8 00 00 00 FF 44 88 98 0F 01 00 00", 0, "83 88 F8 00 00 00 FF 88 98 0F 01 00 00"},  // piece+0x10F = flag
        {0xD8D90, 0, "4C 8B 89 88 01 00 00 4C 8B 81 80 01 00 00", 0, "4C 8B 81 88 01 00 00 44 8B DA 48 8B 81 80 01 00 00"},  // table +0x180 / count +0x188
        {0xD8D90, 0x3F, "41 3B 10 72 1C 49 8B 40 08 C3", 0x53, "44 3B 18 72 04 4C 8B 48 08 49 8B C1 C3"},  // row = {u32 hash, .., u64 piece}
        {0x138214, 0x54, "F3 0F 10 43 1C", 0, 0},                                                       // box rotation at +0x1C
    };
    uint8_t buf[48]; int enLen = 17;
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; ++i) {
        uint32_t r = Grva(k[i].rva);
        const int ok1 = r && BiRdMem(B + r + k[i].off, buf, sizeof buf) && BiPatMatch(buf, k[i].pat);
        const int ok2 = !ok1 && r && k[i].pat2 && BiRdMem(B + r + k[i].off2, buf, sizeof buf) && BiPatMatch(buf, k[i].pat2);
        if (!ok1 && !ok2) { Log("BOSSINSERT COLLPROBE/WALLRELEASE off: bytes at %X+%X differ (fail closed)", k[i].rva, k[i].off); PSkip_Off("Training", "BOSSINSERT COLLPROBE/WALLRELEASE", g_cfg_bi_cp ? "CollProbe" : "WallRelease");  /* #163749 */ return 0; }
        if (i == 0 && ok2) enLen = 16;
    }
    static const struct { uint32_t from, off, off2, to; } kc[] = {
        {0x23AFB00, 0x76, 0x7F, 0x2385730}, {0xA13878, 0x26, 0x26, 0x1363D4}, {0xA13878, 0x31, 0x31, 0x137C1C},
        {0x60A59C, 0x43, 0x43, 0x60A5FC}, {0x1C0B120, 0x40, 0x40, 0x60A5FC}, {0x60A5FC, 0x1F, 0x21, 0xD8D90}};
    for (unsigned i = 0; i < sizeof kc / sizeof kc[0]; ++i) {
        uint32_t rf = Grva(kc[i].from), rt = Grva(kc[i].to); int32_t rel = 0;
        uint64_t s1 = B + rf + kc[i].off, s2 = B + rf + kc[i].off2;
        const int ok1 = rf && rt && BiRdMem(s1 + 1, &rel, 4) && s1 + 5 + (int64_t)rel == B + rt;
        const int ok2 = !ok1 && rf && rt && kc[i].off2 != kc[i].off && BiRdMem(s2 + 1, &rel, 4) && s2 + 5 + (int64_t)rel == B + rt;
        if (!ok1 && !ok2) { Log("BOSSINSERT COLLPROBE off: %X+%X does not call %X (fail closed)", kc[i].from, kc[i].off, kc[i].to); PSkip_Off("Training", "BOSSINSERT COLLPROBE/WALLRELEASE", g_cfg_bi_cp ? "CollProbe" : "WallRelease");  /* #163749 */ return 0; }
    }
    uint64_t site = B + Grva(0x60A59C) + 0xF; int32_t disp = 0;
    if (!BiRdMem(site + 3, &disp, 4)) { Log("BOSSINSERT COLLPROBE off: stage list global unreadable"); return 0; }
    g_bi_cp_stages = site + 7 + (int64_t)disp;
    HOOK_SET(o_bi_cp_en, Grva(0x2385730), enLen, BiCpEn);
    HOOK_SET(o_bi_cp_dis, Grva(0x60BC30), 16, BiCpDis);
    if (g_cfg_bi_cp) {
        HOOK_SET(o_bi_cp_box, Grva(0xA13878) + 8, 18, BiCpBox);
        Log("BOSSINSERT COLLPROBE on: hooks 2385730 enable collision, 60BC30 disable collision, A13880 SetEnableBox (log only), stage list global RVA %llX", (unsigned long long)(g_bi_cp_stages - B));
    } else {
        Log("BOSSINSERT WALLRELEASE on: hooks 2385730 enable collision, 60BC30 disable collision (record only, no probe log), stage list global RVA %llX", (unsigned long long)(g_bi_cp_stages - B));
    }
    return 1;
}
static void BiCollProbeTick(void) {
    if ((g_cfg_bi_cp || (g_cfg_bi && g_cfg_bi_wr)) && g_bi_cp_ok < 0) g_bi_cp_ok = BiCpInstall();
}
