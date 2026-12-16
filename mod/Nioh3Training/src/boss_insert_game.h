// TASK #153750: boss insert, game side (included by training.c after FieldArriveTick; runs in h_pump on the game thread).
// [BossInsert] Enable 0 (default) = off. Mission / Chr / X Y Z / Yaw / SettleMs set the insert; the export
// Nioh3Training_InsertAt(mission, x, y, z, yaw, chr) sets the same at run time (chr 0 or mission 0 = off).
// Decision logic: boss_insert.h (BiStep). Trigger map: universal-optimizer docs/dev/boss-insert-spawn.md sec 10.
#include "boss_insert.h"
typedef struct { uint32_t mission, chr; float x, y, z, yaw; } BiCfg;
static int g_cfg_bi = 0, g_cfg_bi_settle = 2000, g_cfg_bi_bar = -1;  // g_cfg_bi_bar: [BossInsert] HpBar (#153784)
static BiCfg g_bi_cfg, g_bi_next;            // g_bi_cfg: game thread only; g_bi_next: handed over by the export
static volatile LONG g_bi_pend;
static BiState g_bi;
static uint32_t g_bi_h, g_bi_owner; static DWORD g_bi_lastLog; static int g_bi_lastWhy = -1;
static int g_cfg_bi_gp = 0; static float g_cfg_bi_gp_r = 60.0f;  // TASK #154096: [BossInsert] GateProbe / GateProbeRadius
static int g_bi_gp_ok = -1; static uint64_t g_bi_gp_reg; static BiGp g_bi_gp;  // g_bi_gp_ok: -1 not checked, 0 bytes differ (off), 1 on
static int g_cfg_bi_rp = 0;  // TASK #154173: [BossInsert] RewardProbe
static int g_cfg_bi_cp = 0;  // TASK #155136: [BossInsert] CollProbe
static int g_cfg_bi_wr = 1;  // TASK #155338: [BossInsert] WallRelease (walls the mission switched on go off when the inserted boss dies)
static int g_bi_rp_ok = -1;  // -1 not installed yet, 0 bytes differ (off), 1 hooks on
static volatile uint64_t g_bi_rp_actor;  // inserted boss actor while its handle resolves (game thread writes, hooks compare only)
static uint64_t BiInsertActor(void) { return g_bi_h ? ActorByHandle(g_bi_h) : 0; }  // #154273: pipe 'kill ins' target (game thread)
static void BiLoadIni(const char* ini) {
    char v[64];
    g_cfg_bi = GetPrivateProfileIntA("BossInsert", "Enable", 0, ini) != 0;
    g_cfg_bi_settle = GetPrivateProfileIntA("BossInsert", "SettleMs", 2000, ini); if (g_cfg_bi_settle < 0) g_cfg_bi_settle = 0; if (g_cfg_bi_settle > 30000) g_cfg_bi_settle = 30000;
    GetPrivateProfileStringA("BossInsert", "Mission", "0", v, sizeof v, ini); g_bi_cfg.mission = (uint32_t)strtoul(v, 0, 0);
    GetPrivateProfileStringA("BossInsert", "Chr", "0", v, sizeof v, ini); g_bi_cfg.chr = (uint32_t)strtoul(v, 0, 0);
    GetPrivateProfileStringA("BossInsert", "X", "0", v, sizeof v, ini); g_bi_cfg.x = strtof(v, 0);
    GetPrivateProfileStringA("BossInsert", "Y", "0", v, sizeof v, ini); g_bi_cfg.y = strtof(v, 0);
    GetPrivateProfileStringA("BossInsert", "Z", "0", v, sizeof v, ini); g_bi_cfg.z = strtof(v, 0);
    GetPrivateProfileStringA("BossInsert", "Yaw", "0", v, sizeof v, ini); g_bi_cfg.yaw = strtof(v, 0);
    g_cfg_bi_two = GetPrivateProfileIntA("BossInsert", "TwoBars", 0, ini) != 0;  // #154174
    g_cfg_bi_bar = GetPrivateProfileIntA("BossInsert", "HpBar", -1, ini); if (g_cfg_bi_bar > 1) g_cfg_bi_bar = 1; if (g_cfg_bi_bar < -1) g_cfg_bi_bar = -1;
    g_cfg_bi_gp = GetPrivateProfileIntA("BossInsert", "GateProbe", 0, ini) != 0;
    GetPrivateProfileStringA("BossInsert", "GateProbeRadius", "60", v, sizeof v, ini); g_cfg_bi_gp_r = strtof(v, 0);
    if (!(g_cfg_bi_gp_r >= 1.0f)) g_cfg_bi_gp_r = 1.0f; if (g_cfg_bi_gp_r > 500.0f) g_cfg_bi_gp_r = 500.0f;
    g_cfg_bi_rp = GetPrivateProfileIntA("BossInsert", "RewardProbe", 0, ini) != 0;
    g_cfg_bi_cp = GetPrivateProfileIntA("BossInsert", "CollProbe", 0, ini) != 0;
    g_cfg_bi_wr = GetPrivateProfileIntA("BossInsert", "WallRelease", 1, ini) != 0;
    if (!g_cfg_bi) g_bi_cfg.mission = g_bi_cfg.chr = 0;
    Log("BOSSINSERT (#153750): [BossInsert] Enable %d, Mission 0x%X, Chr %u, at %.0f %.0f %.0f yaw %.1f, SettleMs %d, HpBar %d, GateProbe %d radius %.0f m, RewardProbe %d, CollProbe %d, WallRelease %d, TwoBars %d", g_cfg_bi, g_bi_cfg.mission, g_bi_cfg.chr, g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z, g_bi_cfg.yaw, g_cfg_bi_settle, g_cfg_bi_bar, g_cfg_bi_gp, g_cfg_bi_gp_r, g_cfg_bi_rp, g_cfg_bi_cp, g_cfg_bi_wr, g_cfg_bi_two);
}
N3T_API int Nioh3Training_InsertAt(uint32_t mission, float x, float y, float z, float yaw, uint32_t chr) {
    BiCfg c = {mission, chr, x, y, z, yaw};
    if (!mission || !chr) c.mission = c.chr = 0;
    g_bi_next = c; MemoryBarrier();
    InterlockedExchange(&g_bi_pend, 1);
    return c.chr != 0;
}
static __attribute__((noinline)) int BiMs(uint32_t* ms28, uint32_t* ms14) {
    uint64_t mm = 0, ms = 0; if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return 0;
    __try { *ms28 = *(volatile uint32_t*)(ms + 0x28); *ms14 = *(volatile uint32_t*)(ms + 0x14); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
// TASK #153784: is the Training boss bar (g_gg, training.c) showing / about to show our inserted actor?
// #153848: is cell id in the stage's loaded set (stage+0x540 entries, id = [entry] >> 4, same list StageLog/CellStarOf walk)?
// The '*' mark (entry+0xE8) is NOT a readiness signal here: a Boss Match arena cell never gets it (0x1CBC cell 662145 logged
// 'loaded(1)=[662145 ]' in 50 of 50 ARENA lines while the native and fallback fights ran in it), so the insert gate used to wait forever.
// Readiness = the engine's own area-objects predicate G8 (AreaObjPending, StageAreasObjectsReady 3B3A28), the same one ARENA hold uses.
static __attribute__((noinline)) int BiCellLoaded(uint32_t id) {
    uint64_t s = StageMgr(), n = 0; if (!id || !s || !Rd64(s + 0x560, &n)) return 0;
    __try {
        for (uint64_t i = 0; i < n && i < 256; ++i) {
            uint64_t e = ((uint64_t (*)(uint64_t, uint64_t))(B + Grva(0xD3B9C)))(s + 0x540, i);
            if (e && (*(uint32_t*)e >> 4) == id) return 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 0;
}
static int BiBarOurs(void) {
    if (g_cfg_bi_two) return g_bi_h && g_b2.handle == g_bi_h && (g_b2.shown || g_b2.pending);  // #154174: the insert's own slot
    return g_bi_h && g_gg.handle == g_bi_h && (g_gg.shown || g_gg.pending);
}
static void BiBarHide(const char* why) { if (g_cfg_bi_two) Bar2Hide(why); else FakeGaugeHide(why); }
// dead = the actor applied its death (hp+0x48 == 1) or HP 0; a shown bar whose actor left the table also counts (the #23 guard in
// h_fw hides that one too; a second hide is a no-op). A pending bar whose actor is not in the table yet is not dead (enters a few ms later).
static __attribute__((noinline)) int BiActorDead(void) {
    uint64_t a = ActorByHandle(g_bi_h), cur = 1, mx = 0; int dead = 0;
    if (!a) return g_cfg_bi_two ? g_b2.shown : g_gg.shown;
    return ActorDeadNow(a, &dead, &cur, &mx);
}
static void BiBarApply(int a) {
    int ours = BiBarOurs();
    int g = BiBarStep(a, BiBarOn(g_cfg_bi_bar, g_bi_cfg.chr && g_bi_cfg.mission), g_bi_h, ours, ours && a == BI_NONE ? BiActorDead() : 0);
    if (g == BG_SHOW) { if (g_cfg_bi_two) Bar2Request(g_bi_h, g_bi_owner); else FakeGaugeRequest(g_bi_h, g_bi_owner); Log("BOSSINSERT HP bar requested for 0x%X (owner %u, HpBar %d)", g_bi_h, g_bi_owner, g_cfg_bi_bar); }
    else if (g == BG_HIDE) { Log("BOSSINSERT HP bar hide for 0x%X (%s)", g_bi_h, a == BI_NONE ? "boss dead or gone" : a == BI_CLEAR ? "reload / title" : "given up"); BiBarHide("boss insert"); }
}
// TASK #154096: arena gate probe (log only). Pure parts and the why: boss_insert.h (BiPatMatch, BiMapFirst/Next, BiGateNear, BiGpStep).
static __attribute__((noinline)) int BiRdMem(uint64_t a, void* out, unsigned n) {
    __try { for (unsigned i = 0; i < n; ++i) ((uint8_t*)out)[i] = *(volatile uint8_t*)(uintptr_t)(a + i); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// Byte checks (v2.02 bytes, read in re/Nioh3.dump.exe). Any miss = probe off for the session. The registry global is taken from
// DoorControlCmd_Apply's own load (60C6C8 mov rcx,[rip+disp]) and its call must land on GadgetFindByHash 1325620 (map at +0x28).
static __attribute__((noinline)) int BiGpCheck(void) {
    static const struct { uint32_t rva, off, off2; const char* pat; } k[] = {
        {0x60C6BC, 0, 0, "40 53 48 83 EC 20 8B 51 08 4C 8B C9 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 74 57 48 8B 98 30 02 00 00 48 85 DB 74 4B 83 BB 94 01 00 00 05"},
        {0x1325620, 0, 0, "4C 8B 41 28 49 8B C8 49 8B 40 08 80 78 19 00 75 17 39 50 20"},
        {0x1325620, 0x46, 0x46, "49 8B 48 28 80 B9 6D 02 00 00 00"},
        {0x7D4480, 0, 0, "48 83 EC 28 8B D1 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B C8 48 83 C4 28 E9 02 00 00 00"},
        {0x7D41E0, 0, 0, "48 89 5C 24 08 57 48 83 EC 20 8B FA 48 8B D9 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 4B 18"},
        {0x7D41E0, 0x44, 0x46, "49 6B D0 6C"},
        {0x4AD949, 0xD, 0xD, "0F 28 90 20 01 00 00"},                             // #154815: GadgetFindByHash result, pos at +0x120
        {0x4ADE29, 0, 0, "0F 28 83 90 00 00 00 F3 0F 7F 87 20 01 00 00"},       // +0x120 = part+0x90
        {0x4AD7FC, 0, 0, "41 8B 5E 5C 89 9F C0 02 00 00"},                     // +0x2C0 = desc+0x5C (the map / door key)
    };
    uint8_t buf[64];
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; ++i) {
        uint32_t r = Grva(k[i].rva);
        const int ok1 = r && BiRdMem(B + r + k[i].off, buf, sizeof buf) && BiPatMatch(buf, k[i].pat);
        const int ok2 = !ok1 && r && k[i].off2 != k[i].off && BiRdMem(B + r + k[i].off2, buf, sizeof buf) && BiPatMatch(buf, k[i].pat);
        if (!ok1 && !ok2) { Log("BOSSINSERT GATEPROBE off: bytes at %X+%X differ (fail closed)", k[i].rva, k[i].off); PSkip_Off("Training", "BOSSINSERT GATEPROBE", "GateProbe");  /* #163749 */ return 0; }
    }
    uint64_t site = B + Grva(0x60C6BC); int32_t disp = 0, rel = 0;
    if (!BiRdMem(site + 0xF, &disp, 4) || !BiRdMem(site + 0x14, &rel, 4) || site + 0x18 + (int64_t)rel != B + Grva(0x1325620)) { Log("BOSSINSERT GATEPROBE off: 60C6CF does not call GadgetFindByHash (fail closed)"); PSkip_Off("Training", "BOSSINSERT GATEPROBE", "GateProbe");  /* #163749 */ return 0; }
    g_bi_gp_reg = site + 0x13 + (int64_t)disp;
    Log("BOSSINSERT GATEPROBE bytes ok, registry global RVA %llX", (unsigned long long)(g_bi_gp_reg - B));
    return 1;
}
// Returns the placement row (0 = none); *setOut = what GadgetPlacementSetForId gave (for the #154211 raw log).
static __attribute__((noinline)) uint64_t BiGpRow(uint32_t id, uint64_t* setOut) {
    uint64_t row = 0, set = 0;
    __try {
        set = ((uint64_t (*)(uint32_t))(B + Grva(0x7D4480)))(id);
        if (set) row = ((uint64_t (*)(uint64_t, uint32_t))(B + Grva(0x7D41E0)))(set, id);
    } __except (EXCEPTION_EXECUTE_HANDLER) { row = 0; }
    if (setOut) *setOut = set;
    return row;
}
// TASK #154211: raw chain for the first BI_GP_DIAG placement gadgets, read the way RecordFind 7D41E0 reads it (7D4368: res=[set],
// pr=[res+0x488], loaded=[pr+0x460], table=[pr+0x418], rows=[table+4]; index=[set+0x18]), so the log shows which link is empty.
// #154598: the id looked up is the gadget's own placement id (BiGadgetKey), not the registry map key; also logs the default set
// (what an unknown id falls back to) so a hit on the default set is visible.
#define BI_GP_DIAG 6u
static void BiGpDiag(int snap, unsigned i, uint32_t mapKey, uint64_t g, uint64_t key, uint32_t pid, uint64_t defSet) {
    uint64_t set = 0, row = BiGpRow(pid, &set), res = 0, pr = 0, tab = 0, idx = 0; uint32_t loaded = 0, cnt = 0; int32_t rt = 0;
    if (set) { BiRdMem(set, &res, 8); BiRdMem(set + 0x18, &idx, 8); }
    if (res) BiRdMem(res + 0x488, &pr, 8);
    if (pr) { BiRdMem(pr + 0x460, &loaded, 4); BiRdMem(pr + 0x418, &tab, 8); }
    if (tab) BiRdMem(tab + 4, &cnt, 4);
    if (row) BiRdMem(row + 0x08, &rt, 4);
    Log("BOSSINSERT GATEPROBE snap %d raw %u: map key %u gadget %llX key %llX (type %u class %u placement %u) | set %llX%s res %llX pr %llX loaded %u table %llX rows %u index %llX -> row %llX type %d",
        snap, i, mapKey, (unsigned long long)g, (unsigned long long)key, (unsigned)((uint32_t)key >> 4), (unsigned)(key & 0xF), pid,
        (unsigned long long)set, set && set == defSet ? " (default set)" : "", (unsigned long long)res, (unsigned long long)pr, loaded,
        (unsigned long long)tab, cnt, (unsigned long long)idx, (unsigned long long)row, rt);
}
static void BiGateProbe(int snap) {
    uint64_t reg = 0, head = 0, n = 0, defSet = 0; unsigned steps = 0, total = 0, rows = 0, nearN = 0, logged = 0, doors = 0, moved = 0;
    unsigned place = 0, miss = 0, mism = 0, diag = 0, cls[16] = {0}; int ok = 1;
    unsigned posN = 0, inR = 0, keyOk = 0, partAgree = 0; BiNear nl[BI_GP_NEAREST]; int nn = 0;  // #154815 class-2 positions
    float c[3] = {g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z};
    if (!Rd64(g_bi_gp_reg, &reg) || !reg || !Rd64(reg + 0x28, &head) || !head) { Log("BOSSINSERT GATEPROBE snap %d: gadget registry not ready", snap); return; }
    BiGpRow(0x7FFFFFF1u, &defSet);  // the set every unknown id falls back to (9FB0E4 miss -> [[mgr]])
    if (!BiMapFirst(BiRdMem, head, &n, &steps)) { Log("BOSSINSERT GATEPROBE snap %d: map read failed (fail closed)", snap); return; }
    while (n) {
        uint32_t id = 0; uint64_t g = 0, key = 0;
        ++total;
        if (BiRdMem(n + 0x20, &id, 4) && BiRdMem(n + 0x28, &g, 8) && g && BiRdMem(g, &key, 8)) {
            uint32_t type = 0, cl = 0, pid = 0, sub = 0, mode = 0xFFFFFFFF; uint8_t fl = 0, cull = 0; uint16_t dfl = 0; uint64_t door = 0, row = 0;
            float p[3] = {0}, d = 0; int32_t rt = 0; int haveRow = 0, isNear = 0, isPl = BiGadgetKey(key, &type, &cl, &pid);
            ++cls[cl];
            BiRdMem(g + 0x26D, &cull, 1);
            if (BiRdMem(g + 0x230, &door, 8) && door) { ++doors; BiRdMem(door + 0x194, &mode, 4); BiRdMem(door + 0x198, &dfl, 2); if (mode) ++moved; }
            {   float q[4] = {0}, pp[3] = {0}, dq = 0; uint32_t k2 = 0;
                if (BiRdMem(g + 0x2C0, &k2, 4) && k2 == id) ++keyOk;
                if (BiRdMem(g + 0x120, q, 16) && q[0] == q[0] && (q[0] != 0.0f || q[1] != 0.0f || q[2] != 0.0f)) {
                    float dx = q[0] - c[0], dy = q[1] - c[1], dz = q[2] - c[2];
                    ++posN; BiNearAdd(nl, &nn, BI_GP_NEAREST, dx * dx + dy * dy + dz * dz, id, g);
                    if (BiGateNear(q, c, g_cfg_bi_gp_r, &dq)) ++inR;
                    if (door && BiRdMem(door + 0x90, pp, 12) && fabsf(pp[0] - q[0]) < 1.0f && fabsf(pp[1] - q[1]) < 1.0f && fabsf(pp[2] - q[2]) < 1.0f) ++partAgree;
                }
            }
            if (isPl) {
                ++place;
                if (diag < BI_GP_DIAG) BiGpDiag(snap, ++diag, id, g, key, pid, defSet);
                row = BiGpRow(pid, 0);
                if (!row) ++miss;
                else if (!BiRdMem(row + 0x08, &rt, 4) || !BiRowMatches(type, rt)) ++mism;
                else if (BiRdMem(row + 0x0C, &fl, 1) && BiRdMem(row + 0x10, &sub, 4) && BiRdMem(row + 0x14, p, 12)) {
                    ++rows; haveRow = 1; isNear = BiGateNear(p, c, g_cfg_bi_gp_r, &d); if (isNear) ++nearN;
                }
            }
            if (isNear && logged < BI_GP_MAXLOG) {
                ++logged;
                Log("BOSSINSERT GATEPROBE snap %d: placement %u type %u (0x%X) sub %u flags 0x%02X at %.1f %.1f %.1f dist %.1f | map key %u door %d mode %d flags 0x%X loaded %d",
                    snap, pid, type, type, sub, fl, p[0], p[1], p[2], d, id, door != 0, (int)mode, dfl, cull);
            }
            (void)haveRow;
        }
        if (!BiMapNext(BiRdMem, n, &n, &steps)) { ok = 0; break; }
    }
    for (int i = 0; i < nn; ++i) {  // #154815: nearest registry gadgets; key = the id DoorControlCmd takes
        uint64_t g = nl[i].g, key = 0, door = 0; float q[3] = {0}; uint32_t mode = 0xFFFFFFFF; uint16_t dfl = 0; uint8_t cull = 0;
        BiRdMem(g, &key, 8); BiRdMem(g + 0x120, q, 12); BiRdMem(g + 0x26D, &cull, 1);
        if (BiRdMem(g + 0x230, &door, 8) && door) { BiRdMem(door + 0x194, &mode, 4); BiRdMem(door + 0x198, &dfl, 2); }
        Log("BOSSINSERT GATEPROBE snap %d near %d: door id %u type 0x%X class %u serial %u at %.0f %.0f %.0f dist %.0f | mode %d flags 0x%X loaded %u",
            snap, i + 1, nl[i].key, (unsigned)((uint32_t)key >> 4), (unsigned)(key & 0xF), (unsigned)(key >> 32), q[0], q[1], q[2], sqrtf(nl[i].d2), (int)mode, dfl, cull);
    }
    Log("BOSSINSERT GATEPROBE snap %d positions: %u of %u gadgets have +0x120, %u agree with part+0x90, %u key == +0x2C0, %u within %.0f m",
        snap, posN, total, partAgree, keyOk, inR, g_cfg_bi_gp_r);
    char hist[160]; int hl = 0; hist[0] = 0;
    for (int k = 0; k < 16; ++k) if (cls[k] && hl < (int)sizeof hist - 16) hl += snprintf(hist + hl, sizeof hist - hl, " c%d=%u", k, cls[k]);
    Log("BOSSINSERT GATEPROBE snap %d: %u gadgets, %u placement (class 6), %u rows, %u no row, %u type mismatch, %u within %.0f m of %.0f %.0f %.0f, %u with +0x230, %u mode != 0 (%u logged) | classes%s%s",
        snap, total, place, rows, miss, mism, nearN, g_cfg_bi_gp_r, c[0], c[1], c[2], doors, moved, logged, hist, ok ? "" : " - walk stopped (read fault or step cap)");
}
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
    const BiWallApplyFn apply = (BiWallApplyFn)(B + Grva(0x60A5FC));
    for (uint64_t p = b; p < e; p += 8) {
        uint64_t x = 0, holder = 0, base = 0, cnt = 0;
        if (!BiRdMem(p, &x, 8) || !x || !BiRdMem(x + 0x30, &holder, 8) || !holder) continue;
        if (!BiRdMem(holder + 0x180, &base, 8) || !BiRdMem(holder + 0x188, &cnt, 8) || !BiCpFind(BiRdMem, base, cnt, hash)) continue;
        __try { apply(holder, hash, 1); ++n; } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
    }
    return n;
}
// Another boss still alive (the native fight's bar rows / Training boss match, KbCollect) keeps its walls: run 10 #155338 had the
// native Yamagata alive next to the insert. Release waits until no other boss lives (its own kill script may drop them first).
static __attribute__((noinline)) int BiOtherBossAlive(uint64_t ins) {
    uint64_t l[KB_MAX]; const int n = KbCollect(l, KB_MAX, 0);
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
// Gate snapshots 1 and 2: the current state of every hash seen so far.
static void BiCollProbeSnap(int snap) {
    if (!g_cfg_bi_cp || g_bi_cp_ok != 1) return;  // #155915: WallRelease alone logs no snapshots
    BiCpSeenE l[BI_CP_SEEN]; int n; char tag[24];
    AcquireSRWLockExclusive(&g_bi_cp_lk); n = g_bi_cp_nseen; memcpy(l, g_bi_cp_seen, sizeof l); ReleaseSRWLockExclusive(&g_bi_cp_lk);
    if (BiCpLogOk()) Log("BOSSINSERT COLLPROBE snap %d: %d collision hashes seen", snap, n);
    snprintf(tag, sizeof tag, "snap %d", snap);
    for (int i = 0; i < n; ++i) BiCpPieces(tag, l[i].hash);
}
static void BiGateProbeTick(int a, unsigned now) {
    if (!g_cfg_bi_gp) return;
    if (g_bi_gp_ok < 0 && (a == BI_SPAWN || a == BI_KEEP)) g_bi_gp_ok = BiGpCheck();
    int snap = BiGpStep(&g_bi_gp, g_bi_gp_ok == 1, a, now);
    if (snap) { BiGateProbe(snap); BiCollProbeSnap(snap); }
}
// TASK #154173: reward probe (log only). Pure parts: boss_insert.h (BiRpTier, BiRpWatch, BiRpItems). Each detour passes the same
// arguments to the original and returns its result; it only reads (BiRdMem: a fault logs the field as 0).
typedef uint64_t (*BiRpCtxFn)(uint64_t ctx, uint64_t actor);                         // 54E728 DropCtxBuild(ctx out, actor)
typedef uint64_t (*BiRpRollFn)(uint64_t out, uint64_t vec, uint64_t ctx, float lvl);  // 9D92B0 DropRoll(out, rolled list, ctx, xmm3)
typedef uint64_t (*BiRpAmrFn)(uint64_t actor, uint64_t pos, uint64_t r8, float x3, float s5, uint64_t force);  // 6251A0 (A1AFF2 call)
typedef uint64_t (*BiRpStatFn)(uint64_t stat, uint64_t key, uint64_t amount);         // 622F3C KillAmritaStat(stat, rec+0xA4, amount)
static BiRpCtxFn o_bi_rp_ctx; static BiRpRollFn o_bi_rp_roll; static BiRpAmrFn o_bi_rp_amr; static BiRpStatFn o_bi_rp_stat;
static SRWLOCK g_bi_rp_lk = SRWLOCK_INIT; static uint64_t g_bi_rp_lastnat; static int g_bi_rp_natleft = BI_RP_NATIVE_LOGS;
static __declspec(thread) uint64_t t_bi_rp_amr;  // actor whose amrita grant runs on this thread (0 = none): 622F3C records only then
static __declspec(thread) int t_bi_rp_nstat; static __declspec(thread) int64_t t_bi_rp_amt; static __declspec(thread) uint32_t t_bi_rp_key;
static int BiRpKind(uint64_t actor, int spend) {
    if (!actor) return 0;
    uint8_t boss = 0; BiRdMem(actor + (TrIsDlc2() ? 0x8A3u : 0x893u), &boss, 1);
    AcquireSRWLockExclusive(&g_bi_rp_lk);
    int k = BiRpWatch(actor, g_bi_rp_actor, boss, &g_bi_rp_lastnat, &g_bi_rp_natleft, spend);
    ReleaseSRWLockExclusive(&g_bi_rp_lk);
    return k;
}
static const char* BiRpWho(int k) { return k == 1 ? "inserted boss" : "native boss"; }
static uint32_t BiRpU32(uint64_t a) { uint32_t v = 0; if (a) BiRdMem(a, &v, 4); return v; }
static uint64_t BiRpCtx(uint64_t ctx, uint64_t actor) {
    uint64_t r = o_bi_rp_ctx(ctx, actor);
    int k = BiRpKind(actor, 1);
    if (k) {
        uint64_t rec = 0, pl = 0; BiRdMem(ctx + 0x08, &rec, 8); BiRdMem(ctx + 0x10, &pl, 8);
        uint32_t tiers[7] = {0}; if (rec) BiRdMem(rec + 0x19C, tiers, sizeof tiers);
        uint32_t table = BiRpU32(ctx + 0x40), bonus = BiRpU32(ctx + 0xD0);
        const uint32_t ad = TrIsDlc2() ? 0x10u : 0u;
        Log("BOSSINSERT REWARDPROBE drop ctx (%s) actor %p type 0x%X rec %p: table %u (0x%X) tier %d [rec tiers %u %u %u %u %u %u %u], AB58 override %u, 2nd table %u, extra table %u lvl %u, boss bonus %u (0x%X), ctx DC %u E0 %u, placement %p id %u, side %d, rec+0xA8 0x%X",
            BiRpWho(k), (void*)actor, BiRpU32(actor + 4), (void*)rec, table, table, BiRpTier(table, tiers), tiers[0], tiers[1], tiers[2], tiers[3], tiers[4], tiers[5], tiers[6],
            BiRpU32(actor + 0xAB58u + ad), BiRpU32(ctx + 0x44), BiRpU32(ctx + 0xC8), BiRpU32(ctx + 0xCC), bonus, bonus, BiRpU32(ctx + 0xDC), BiRpU32(ctx + 0xE0),
            (void*)pl, BiRpU32(ctx + 0x18), (int)BiRpU32(actor + 0xAB84u + ad), rec ? BiRpU32(rec + 0xA8) : 0);
    }
    return r;
}
static uint64_t BiRpRoll(uint64_t out, uint64_t vec, uint64_t ctx, float lvl) {
    uint64_t r = o_bi_rp_roll(out, vec, ctx, lvl);
    uint64_t actor = 0; BiRdMem(ctx, &actor, 8);
    int k = BiRpKind(actor, 0);  // only actors whose ctx line was logged
    if (k) {
        uint64_t be[2] = {0, 0}; uint16_t ids[24]; unsigned n = 0; char buf[24 * 8 + 8]; int o = 0; buf[0] = 0;
        int ok = BiRdMem(vec, be, 16) && BiRpItems(BiRdMem, be[0], be[1], ids, 24, &n);
        for (unsigned i = 0; ok && i < n && i < 24; ++i) o += snprintf(buf + o, sizeof buf - o, "%s0x%X", i ? " " : "", ids[i]);
        Log("BOSSINSERT REWARDPROBE items (%s) actor %p: %s%u rolled [%s]%s", BiRpWho(k), (void*)actor, ok ? "" : "list unreadable, ", n, buf, n > 24 ? " ..." : "");
    }
    return r;
}
static uint64_t BiRpStat(uint64_t stat, uint64_t key, uint64_t amount) {
    if (t_bi_rp_amr) { if (!t_bi_rp_nstat++) { t_bi_rp_amt = (int64_t)amount; t_bi_rp_key = (uint32_t)key; } }
    return o_bi_rp_stat(stat, key, amount);
}
static uint64_t BiRpAmr(uint64_t actor, uint64_t pos, uint64_t r8, float x3, float s5, uint64_t force) {
    int k = t_bi_rp_amr ? 0 : BiRpKind(actor, 1);  // a nested call is not watched twice
    if (!k) return o_bi_rp_amr(actor, pos, r8, x3, s5, force);
    t_bi_rp_amr = actor; t_bi_rp_nstat = 0; t_bi_rp_amt = 0; t_bi_rp_key = 0;
    uint64_t r = o_bi_rp_amr(actor, pos, r8, x3, s5, force);
    t_bi_rp_amr = 0;
    uint64_t rec = 0; BiRdMem(actor + 0xE8, &rec, 8);
    float coef = 0; BiRdMem(actor + (TrIsDlc2() ? 0xAB6Cu : 0xAB5Cu), &coef, 4);
    Log("BOSSINSERT REWARDPROBE amrita (%s) actor %p rec %p: rec base %u per-level %u second %u, coefficient AB5C %.3f, force %d -> %s%lld (stat key rec+0xA4 0x%X, %d stat calls)",
        BiRpWho(k), (void*)actor, (void*)rec, rec ? BiRpU32(rec + 0x174) : 0, rec ? BiRpU32(rec + 0x178) : 0, rec ? BiRpU32(rec + 0x17C) : 0, coef, (int)(uint8_t)force,
        t_bi_rp_nstat ? "amount " : "no grant (friendly or zero) ", (long long)t_bi_rp_amt, t_bi_rp_key, t_bi_rp_nstat);
    return r;
}
// Byte checks (v2.02 bytes, re/Nioh3.dump.exe), fail closed: any miss = no hook at all. Entries = the copied prologues (no
// rip-relative bytes in the copied part); field sites prove the offsets the log reads (ctx+0x40 <- rec+0x19C, ctx+0xD0 = 0xB60,
// rolled list stride 0xE8, stat key rec+0xA4); the call sites prove EnemyDropItems 54C9E4 builds the ctx with 54E728 and the roll /
// stat calls the hooks pair with.
static __attribute__((noinline)) int BiRpInstall(void) {
    static const struct { uint32_t rva, off; const char* pat; uint32_t off2; const char* pat2; } rp[] = {
        {0x54E728, 0, "48 89 5C 24 18 48 89 74 24 20 55 57 41 54 41 56 41 57 48 8D 6C 24 B0",
                   0, "48 89 5C 24 18 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 B0"},
        {0x54E728, 0x89, "8B 88 9C 01 00 00 89 4F 40", 0x92, "8B 90 9C 01 00 00 89 57 40"},
        {0x54E728, 0x717, "C7 87 D0 00 00 00 60 0B 00 00", 0x78E, "C7 87 D0 00 00 00 60 0B 00 00"},
        {0x9D92B0, 0, "48 8B C4 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 ?? ?? FF FF", 0, 0},
        {0x625954, 0x2DE, "E8 ?? ?? ?? ?? 48 8B 5D 90", 0x370, "E8 ?? ?? ?? ?? 48 8B 5D A0"},
        {0x625954, 0x78D, "48 81 C3 E8 00 00 00", 0x844, "48 81 C3 E8 00 00 00"},
        {0x6251A0, 0, "48 8B C4 48 89 58 08 48 89 70 10 48 89 78 20 44 88 40 18", 0, 0},
        {0x6251A0, 0x3E4, "41 8B 84 24 A4 00 00 00", 0, 0},
        {0x6251A0, 0x40E, "E8 ?? ?? ?? ?? 48 8B CF", 0, 0},
        {0x622F3C, 0, "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 49 8B F8 8B DA", 0, 0},
    };
    uint8_t buf[32];
    for (unsigned i = 0; i < sizeof rp / sizeof rp[0]; ++i) {
        uint32_t r = Grva(rp[i].rva);
        const int ok1 = r && BiRdMem(B + r + rp[i].off, buf, sizeof buf) && BiPatMatch(buf, rp[i].pat);
        const int ok2 = !ok1 && r && rp[i].pat2 && BiRdMem(B + r + rp[i].off2, buf, sizeof buf) && BiPatMatch(buf, rp[i].pat2);
        if (!ok1 && !ok2) { Log("BOSSINSERT REWARDPROBE off: bytes at %X+%X differ (fail closed)", rp[i].rva, rp[i].off); PSkip_Off("Training", "BOSSINSERT REWARDPROBE", "RewardProbe");  /* #163749 */ return 0; }
    }
    static const struct { uint32_t from, off, off2, to; } rpc[] = {{0x54C9E4, 0x2D, 0x2D, 0x54E728}, {0x625954, 0x2DE, 0x370, 0x9D92B0}, {0x6251A0, 0x40E, 0x40E, 0x622F3C}};
    for (unsigned i = 0; i < sizeof rpc / sizeof rpc[0]; ++i) {
        uint32_t rf = Grva(rpc[i].from), rt = Grva(rpc[i].to); int32_t rel = 0;
        uint64_t s1 = B + rf + rpc[i].off, s2 = B + rf + rpc[i].off2;
        const int ok1 = rf && rt && BiRdMem(s1 + 1, &rel, 4) && s1 + 5 + (int64_t)rel == B + rt;
        const int ok2 = !ok1 && rf && rt && rpc[i].off2 != rpc[i].off && BiRdMem(s2 + 1, &rel, 4) && s2 + 5 + (int64_t)rel == B + rt;
        if (!ok1 && !ok2) { Log("BOSSINSERT REWARDPROBE off: %X+%X does not call %X (fail closed)", rpc[i].from, rpc[i].off, rpc[i].to); PSkip_Off("Training", "BOSSINSERT REWARDPROBE", "RewardProbe");  /* #163749 */ return 0; }
    }
    HOOK_SET(o_bi_rp_stat, Grva(0x622F3C), 15, BiRpStat);  // inner hooks first: an outer detour never runs before its pair is in
    HOOK_SET(o_bi_rp_roll, Grva(0x9D92B0), 13, BiRpRoll);
    HOOK_SET(o_bi_rp_ctx, Grva(0x54E728), 14, BiRpCtx);
    HOOK_SET(o_bi_rp_amr, Grva(0x6251A0), 15, BiRpAmr);
    Log("BOSSINSERT REWARDPROBE on: hooks 54E728 drop ctx, 9D92B0 item roll, 6251A0 amrita, 622F3C amrita stat (log only; %d native boss kills logged as baseline)", BI_RP_NATIVE_LOGS);
    return 1;
}
static void BiRewardProbeTick(int a) {
    if (!g_cfg_bi_rp) return;
    g_bi_rp_actor = g_bi_h ? ActorByHandle(g_bi_h) : 0;  // 0 once the handle is gone: a reused actor address is never taken for ours
    if (g_bi_rp_ok < 0 && (a == BI_SPAWN || a == BI_KEEP)) g_bi_rp_ok = BiRpInstall();
}
static void BossInsertTick(void) {
    BiCollProbeTick();  // TASK #155136: hooks go in at the first tick (walls may switch before the insert)
    if (InterlockedExchange(&g_bi_pend, 0)) {
        MemoryBarrier(); if (BiBarOurs()) BiBarHide("boss insert re-armed");  // #153784: the old target's bar goes with it
        g_bi_cfg = g_bi_next;
        uint32_t e = g_bi.epoch + 1; memset(&g_bi, 0, sizeof g_bi); g_bi.epoch = e; g_bi_lastWhy = -1;  // a new target fires at the next ready point
        Log("BOSSINSERT armed by API: mission 0x%X chr %u at %.0f %.0f %.0f yaw %.1f", g_bi_cfg.mission, g_bi_cfg.chr, g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z, g_bi_cfg.yaw);
    }
    if (!g_bi_cfg.chr || !g_bi_cfg.mission) return;
    BiIn in; memset(&in, 0, sizeof in);
    uint32_t cell = 0; int loaded = 0, blocking = 0, pending = 0;
    uint64_t gm = 0; in.gameMain = GrRd64(Grva(0x4759910), &gm) && gm;
    const uint8_t* gs = in.gameMain ? GameState() : 0;
    if (gs) { in.gs2 = gs[2]; in.gs3 = gs[3]; in.gs4 = gs[4]; } else in.gameMain = 0;
    in.seq = SeqState(); in.stage = StageState(); in.player = PlayerChar() != 0;
    in.msOk = BiMs(&in.ms28, &in.ms14);
    in.now = GetTickCount();
    if (in.msOk && in.ms14) BiWallMission(in.ms14);  // TASK #155338
    if (in.gameMain && in.msOk && in.ms28 == g_bi_cfg.mission && !in.gs2) {
        uint64_t e = ResEntry(g_bi_cfg.chr); in.resReady = e && *(uint8_t*)(e + 0x2c8);
        cell = MainCellId(); loaded = BiCellLoaded(cell);
        int aoOk = AreaObjPending(&blocking, &pending);
        in.cellOk = cell && loaded && aoOk && blocking == 0;  // #153848: no '*' (collision mark) test, see BiCellLoaded
        in.prevAlive = g_bi_h && ActorByHandle(g_bi_h) != 0;
    }
    int a = BiStep(&g_bi, &in, g_bi_cfg.mission, (unsigned)g_cfg_bi_settle);
    if (a != BI_SPAWN) { BiGateProbeTick(a, in.now); BiRewardProbeTick(a); }  // TASK #154096 / #154173 (SPAWN: after CreateDynamic below)
    if (a == BI_NONE) {
        BiWallReleaseTick();  // TASK #155338
        BiBarApply(BI_NONE);
        if (g_bi.why != BI_W_DONE && g_bi.why != BI_W_MISSION && (g_bi.why != g_bi_lastWhy || in.now - g_bi_lastLog >= 1000)) {
            g_bi_lastLog = in.now; g_bi_lastWhy = g_bi.why;
            Log("BOSSINSERT wait (%s): mission 0x%X start %u epoch %u gs %d/%d/%d seq %u stage %d player %d | cell %u loaded %d star %d blocking %d placeable loads %d", BiWhy(g_bi.why), in.ms28, in.ms14, g_bi.epoch, in.gs2, in.gs3, in.gs4, in.seq, in.stage, in.player,
                cell, loaded, cell ? CellStarOf(cell) : 0, blocking, pending);
            if (g_bi.why == BI_W_CELL && blocking) AreaObjDetail("BOSSINSERT cell wait");
        }
        return;
    }
    g_bi_lastWhy = -1;
    switch (a) {
    case BI_LOAD:
        ((void (*)(uint32_t, uint32_t, uint32_t))(B + Grva(0x3F9E58)))(g_bi_cfg.chr, 2, 0); PoolAdd(g_bi_cfg.chr);
        Log("BOSSINSERT chr %u: resources requested (Load::Character)", g_bi_cfg.chr);
        break;
    case BI_GIVEUP:
        Log("BOSSINSERT chr %u: resources not ready after %u ms, not inserted this load", g_bi_cfg.chr, BI_LOAD_TIMEOUT_MS);
        break;
    case BI_CLEAR:
        Log("BOSSINSERT clear: actor 0x%X left to the engine's reload (epoch %u, mission 0x%X start %u, GameMain %d)", g_bi_h, g_bi.epoch, in.ms28, in.ms14, in.gameMain);
        break;  // g_bi_h stays: BI_KEEP at the next ready point if the reload kept it
    case BI_KEEP:
        Log("BOSSINSERT keep: actor 0x%X survived the reload, no second insert (epoch %u)", g_bi_h, g_bi.epoch);
        break;
    case BI_SPAWN: {
        __attribute__((aligned(16))) float p[4] = {g_bi_cfg.x, g_bi_cfg.y, g_bi_cfg.z, 1.0f};
        float pp[4] = {0}; int hp = PlayerPos(pp);
        uint32_t owner = PickOwnerEx(1);  // #153920: an owner of our own, never one a Training fight / summon actor already holds
        uint32_t r = CreateBoss(g_bi_cfg.chr, p, g_bi_cfg.yaw, owner, "BOSSINSERT");
        BiSpawned(&g_bi, r); g_bi_h = r; g_bi_owner = owner; g_owner_resv = r && owner > 1 ? owner : 0;
        Log("BOSSINSERT mission 0x%X start %u epoch %u: CreateDynamic(%u owner %u) at %.0f %.0f %.0f yaw %.1f -> 0x%X%s; player %.0f %.0f %.0f", in.ms28, in.ms14, g_bi.epoch, g_bi_cfg.chr, owner, p[0], p[1], p[2], g_bi_cfg.yaw, r, r ? "" : " (refused)", hp ? pp[0] : 0.0f, hp ? pp[1] : 0.0f, hp ? pp[2] : 0.0f);
        BiGateProbeTick(a, in.now);  // TASK #154096: snapshot 1 right after the insert
        BiRewardProbeTick(a);        // TASK #154173: hooks go in once the boss exists
        break; }
    }
    BiBarApply(a);  // #153784: SPAWN / KEEP show the bar, CLEAR / GIVEUP hide ours
}
