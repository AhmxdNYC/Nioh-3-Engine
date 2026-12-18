// Arena gate probe, log only (part of boss_insert_game.h, rewrite M8).
#pragma once
// TASK #154096: arena gate probe (log only). Pure parts and the why: boss_insert.h (BiPatMatch, BiMapFirst/Next, BiGateNear, BiGpStep).
// The reader the pure boss_insert.h walkers take (BiMapFirst, BiCpFind, ...): GameRead with their signature.
static int BiRdMem(uint64_t a, void* out, unsigned n) { return GameRead(a, out, n); }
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
