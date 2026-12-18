// Reward probe, log only (part of boss_insert_game.h, rewrite M8).
#pragma once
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
