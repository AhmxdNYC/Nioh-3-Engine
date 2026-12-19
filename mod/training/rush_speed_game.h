// rush_speed_game.h - Boss Rush modifiers, Training side (game glue; pure timer: rush_speed.h; ABI: ../shared/rush_abi.h).
// Included once from training_debug.h right after practice_stats_game.h (needs BvActor / g_bv_live, PstSpdHookInstall,
// HpDmgHookInstall, EaRecoveryLive). Hooks it rides on, all existing ones:
//   speed  : PstSpdDetour (ComputeMotionSpeed 134E68) asks RushBossSpeedPct() for the boss slots; 0 = off (the Boss Match 100 % gate).
//   damage : PstDmgScale (HP damage 329890) asks RushDmgOn() / RushDmgPct(): the player's hits on a rush boss x 100 / health %,
//            a rush boss's hits on the player x damage %.
//   cancel : the existing [BossAI] AttackRecoveryPct decide-frame hook (EnemyAI), set live with EaRecoveryLive while a rush runs and
//            back to the ini value after. Only when that hook is in (AttackRecoveryPct != 100, or RushMoveCancel = 1 = default); else stock.
// Boss Rematch sends the rush boss's config (Nioh3Training_RushSet) at the run start, per boss and every second; it lapses after
// N3RUSH_LEASE_MS without a refresh. RushTick (game thread, PstTick 20 Hz) runs the event timer. Not live (no rush, no live boss slot,
// loading) = stock: speed 100, damage 100, timer reset, decide frame back to the ini value. The event timer runs on N3RushClock: it holds
// while the game is paused (mod menu pause, F9 freeze, the game's own pause / time scale 0), so events neither start nor run out then.
#include "rush_speed.h"
static SRWLOCK g_rush_lock = SRWLOCK_INIT;
static N3RushCfg g_rush_in;
static volatile LONG64 g_rush_lease;  // GetTickCount64 of the last accepted RushSet (0 = off)
static N3RushState g_rush_st;          // game thread only
static N3RushClock g_rush_clk;         // the event clock: stands still while the game is paused (game thread only)
static int g_rush_paused;              // last pause state (log once per change)
static int g_rush_rec_on;              // decide-frame pct set live by the rush (0 = the ini value; game thread)
static volatile LONG g_rush_live, g_rush_pct = 100, g_rush_kind, g_rush_toBoss = 100, g_rush_byBoss = 100, g_rush_logs;
// 2.0.16-test10: per boss, every rush-scaled hit (the PRACTICE damage lines stop after 30): [0] player hits on the boss, [1] boss hits on the player
static volatile LONG64 g_rush_tally_raw[2], g_rush_tally_out[2]; static volatile LONG g_rush_tally_n[2];
static void RushTallyNote(int who, int raw, int out) {
    InterlockedExchangeAdd64(&g_rush_tally_raw[who], raw); InterlockedExchangeAdd64(&g_rush_tally_out[who], out); InterlockedIncrement(&g_rush_tally_n[who]);
}
static void RushTallyLog(const char* why) {
    if (!g_rush_tally_n[0] && !g_rush_tally_n[1]) return;
    for (int w = 0; w < 2; ++w) {
        const LONG n = InterlockedExchange(&g_rush_tally_n[w], 0); const LONG64 raw = InterlockedExchange64(&g_rush_tally_raw[w], 0), out = InterlockedExchange64(&g_rush_tally_out[w], 0);
        Log("BOSS RUSH damage (%s): %s %ld hits, raw %lld -> applied %lld (x%d.%02d overall)", why, w ? "boss on the player" : "player on the boss", (long)n,
            (long long)raw, (long long)out, raw ? (int)(out * 100 / raw) / 100 : 1, raw ? (int)(out * 100 / raw) % 100 : 0);
    }
}

static int RushBossSpeedPct(void) { return g_rush_live ? N3RushClampSpeed((int)g_rush_pct) : 0; }
static int RushDmgOn(void) { return g_rush_live != 0; }  // 2.0.16-test8: whenever a rush boss is live (the rush owns its hits, even at 100 %)
static int RushVictimBoss(uint64_t hp) {
    if (!hp) return 0;
    for (int s = 0; s < N3T_SLOTS; ++s) { const uint64_t a = BvActor(s); uint64_t st = 0; if (a && Rd64(a + 0x3A0, &st) && st && st + 0x38 == hp) return 1; }
    return 0;
}
// pct = the hit's multiplier so far (Practice / soul core); soul-core hits are left alone
static int RushDmgPct(int pct, int atkPlayer, int vicPlayer, int atkSoul, uint64_t atk, uint64_t hp) {
    if (atkSoul) return pct;
    const int toBoss = (int)g_rush_toBoss, byBoss = (int)g_rush_byBoss;
    if (atkPlayer && !vicPlayer && RushVictimBoss(hp)) { g_rush_hit_who = 1; return N3RushHitPct(pct, 1, toBoss); }  // rush_speed.h: no stacking with Practice %
    if (vicPlayer && !atkPlayer && PstIsBossActor(atk)) { g_rush_hit_who = 2; return N3RushHitPct(pct, 1, byBoss); }
    return pct;
}
N3T_API int Nioh3Training_RushSet(const N3RushCfg* c) {
    N3RushCfg k; int ok = 0;
    memset(&k, 0, sizeof k);
    if (c) { __try { if (c->size >= (int)sizeof k) { memcpy(&k, c, sizeof k); ok = 1; } } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } }
    if (!ok || !N3RushSanitize(&k)) {
        if (InterlockedExchange64(&g_rush_lease, 0)) Log("BOSS RUSH modifiers: off (%s)", !c ? "run ended" : !ok ? "bad config size" : k.on ? "bad config" : "run ended");
        return 0;
    }
    AcquireSRWLockExclusive(&g_rush_lock);
    const int changed = memcmp(&g_rush_in, &k, sizeof k) != 0;
    g_rush_in = k;
    ReleaseSRWLockExclusive(&g_rush_lock);
    InterlockedExchange64(&g_rush_lease, (LONG64)GetTickCount64());
    if (changed) RushTallyLog("next boss's modifiers");  // between bosses the modifiers stay live (test8: no 'stock' line), the new config marks the boss change
    if (changed) Log("BOSS RUSH modifiers: base %d %%, chance %d %% (+%d %% under %d %% HP), weights fast %d @%d %% / slow %d @%d %% / overdrive %d @%d %% %d-%d ms / tempo %d %d %%>%d %%, health %d %%, boss damage %d %%, decide frame %d %% (cancel chance %d %%, cooldown %d ms)",
                     k.basePct, k.chancePct, k.enrageAddPct, k.enrageHpPct, k.fastW, k.fastPct, k.slowW, k.slowPct, k.odW, k.odPct, k.odMinMs, k.odMaxMs, k.tempoW, k.tempoSlowPct, k.tempoFastPct, k.hpPct, k.dmgPct, k.recoveryPct, k.cancelChancePct, k.cancelCdMs);
    return 1;
}
// Live state for Boss Rematch's overlay: the boss speed % now and the event (N3R_*); returns 1 while the rush modifiers are live.
N3T_API int Nioh3Training_RushInfo(int* pct, int* kind) {
    const int live = g_rush_live != 0;
    if (pct) *pct = live ? (int)g_rush_pct : 100;
    if (kind) *kind = live ? (int)g_rush_kind : 0;
    return live;
}
// ---- 2.0.16-test11 boss health = base-game max HP x the tier (rush_speed.h N3RushHpTarget) ----
// Home HP: [BossHomeHp] '<chr>_j<journey>' in Nioh3Training_learned.ini, learned when a boss is fought in its own mission (its row's
// world), seeded with the one measured value (Yamagata, journey 1: 13515, log 19:52:09 / 21:15:10).
static const struct { uint32_t chr; int jr; uint64_t hp; } kRushHomeSeed[] = {{307259, 1, 13515}};
static uint64_t RushHomeHp(uint32_t chr, int jr) {
    char fp[MAX_PATH], key[32], v[32]; TrFilePath(fp, "Nioh3Training_learned.ini"); snprintf(key, sizeof key, "%u_j%d", chr, jr);
    GetPrivateProfileStringA("BossHomeHp", key, "", v, sizeof v, fp);
    if (v[0]) return strtoull(v, 0, 10);
    for (size_t i = 0; i < sizeof kRushHomeSeed / sizeof kRushHomeSeed[0]; ++i) if (kRushHomeSeed[i].chr == chr && kRushHomeSeed[i].jr == jr) return kRushHomeSeed[i].hp;
    return 0;
}
static void RushHomeLearnTick(void) {  // outside a rush: a Training / Boss Match boss in its own mission = its base-game max HP
    static uint64_t s_act;
    if (!g_tr.active || g_rf.session) { s_act = 0; return; }
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!g_bv_live[s].live || !g_bv_live[s].hm || g_bv_live[s].chr != g_tr.chr) continue;
        const uint64_t a = BvActor(s); if (!a || a == s_act) return;
        const ArenaRow* r = FindRowChr(g_bv_live[s].chr);
        if (!N3RushHomeLearnOk(g_rf.session != 0, r ? r->world : 0, CurWorld(), g_bv_live[s].hc, g_bv_live[s].hm)) return;
        s_act = a;
        uint32_t mis = 0, mode = 0; uint8_t jr = 0; if (!MsRead(&mis, &jr, &mode)) return;
        const uint64_t was = RushHomeHp(g_bv_live[s].chr, jr);
        if (was == g_bv_live[s].hm) return;
        char fp[MAX_PATH], key[32], v[32]; TrFilePath(fp, "Nioh3Training_learned.ini"); snprintf(key, sizeof key, "%u_j%u", g_bv_live[s].chr, (unsigned)jr);
        snprintf(v, sizeof v, "%llu", (unsigned long long)g_bv_live[s].hm); WritePrivateProfileStringA("BossHomeHp", key, v, fp);
        Log("BOSS HOME HP learned: chr %u journey %u max HP %llu in its own mission (%s, world 0x%02X; was %llu): Boss Rush uses it as the base-game HP",
            g_bv_live[s].chr, (unsigned)jr, (unsigned long long)g_bv_live[s].hm, r ? r->id : "?", CurWorld(), (unsigned long long)was);
        return;
    }
}
// ---- Boss Rush real level (user 2026-12-19 'find a real hp fix ... not recalculation'): the boss fights at its OWN mission's level ----
// RE 2026-12-19 on the DLC2 30002 dump (D:\uo-scratch\re-level, D:\uo-scratch\re-reallevel; every pattern unique on 30002 and day1,
// tests/rush_reallevel_patterns_test.py): an enemy's level is one field, u32 [status+0x34] (status = [actor+0x3A0]); HP (HpFromLevel 0x684298
// = LevelCurve 0x31428C(level, rec+0x18) + rec+0x14, x a level-free factor), Ki, attack and defence all derive from it. CreateDynamic leaves
// the spawn request's level (req+0x124) at 0, so the spawn queue (0x8A2EB0 / 0x8A3183) takes the CURRENT mission's level by position
// (Yamagata 13515 HP at home, 39165 in REA75). Now, on a fresh rush boss, the game's own re-level sequence (0xA9FFC3: [st+0x34] = level,
// StatusCtx ctor 0x6F8930, StatusRecompute 0x258568, ctx dtor 0x6F887C, HP fill 0x6F85E0, Ki fill 0x6F81D0, Ki regen 0x2575EC) runs with
// the boss's own mission level (MissionLevel 0x72CB08(missionId, rec+0x15C, pos), the call Character::CreateDirect makes).
// test13 already did this (without the Ki regen step) and it WORKED: Yoritomo 45692 -> 51712 at level 77 -> 91, held through every hit for
// 5 minutes (HB 03:21:58.888 .. 03:26:54.904). Its log said 517120 only because of a format bug ('%llu%s%llu%s' printed the unknown
// learned HP '0' right after 51712), which test14 took for an 11x blow-up. rush_reallevel_calc.h decides (2.0.19: the record level
// is not always the home level, see there): a boss in its own arena is never re-levelled; a level that LOWERS the HP is applied; one that
// RAISES it only when a learned home HP confirms the prediction within 10 %; the prediction must be within 0.1x .. 10x of the arena's HP
// and the result within 10 % of it. Anything missing, faulting, not reading back or off the curve: the arena level is put back and test14's compensation runs.
#include "rush_reallevel_calc.h"
static struct { int tried, ok, wtried, wok; uintptr_t lvl, curve, ctor, recomp, dtor, hp, ki, kiRegen; } g_rl;
static uintptr_t RlFind(const char* name, const char* pat, const char* without) {
    GrPat p; const uint8_t* hit = 0; const int n = GrParse(pat, &p) ? GrScan(&p, &hit) : -1;
    if (n != 1) { Log("BOSS RUSH own level: pattern %s %s: %s", name, n == 0 ? "missing" : n < 0 ? "unreadable" : "not unique", without); return 0; }
    return (uintptr_t)hit;
}
static int RlInit(void) {  // read only: the own mission's level and the level curve
    if (g_rl.tried) return g_rl.ok;
    g_rl.tried = 1;
    g_rl.lvl = RlFind("MissionLevel", "48 83 EC 48 48 8B 05 ?? ?? ?? ?? 4C 8B 48 08 41 8A 41 10", "learned base-game HP only");
    g_rl.curve = RlFind("LevelCurve", "40 53 48 83 EC 20 44 0F B7 C1 48 8B 0D ?? ?? ?? ?? 8B DA BA 02 00 00 00", "learned base-game HP only");
    g_rl.ok = g_rl.lvl && g_rl.curve;
    if (g_rl.ok) Log("BOSS RUSH own level: MissionLevel +%llX, LevelCurve +%llX (by pattern)", (unsigned long long)(g_rl.lvl - B), (unsigned long long)(g_rl.curve - B));
    return g_rl.ok;
}
static int RlInitWrite(void) {  // the game's re-level sequence (0xA9FFD4 .. 0xAA0018)
    if (g_rl.wtried) return g_rl.wok;
    g_rl.wtried = 1;
    const char* w = "real level off, compensation only";
    g_rl.ctor = RlFind("StatusCtxCtor", "40 53 48 83 EC 20 33 C0 48 8B D9 89 01 48 89 41 08", w);
    g_rl.recomp = RlFind("StatusRecompute", "48 89 5C 24 08 57 48 83 EC 50 8B 41 24 48 8B FA", w);
    g_rl.dtor = RlFind("StatusCtxDtor", "40 53 48 83 EC 20 48 8B D9 48 83 C1 48 E8 ?? ?? ?? ?? 48 8B 53 40", w);
    g_rl.hp = RlFind("HpFillToMax", "48 83 EC 28 48 8B 51 18 48 85 D2 74 05 E8 ?? ?? ?? ??", w);
    g_rl.ki = RlFind("KiFillToMax", "F3 0F 10 49 18 F3 0F 10 41 14 0F 2F C1 72 03 32 C0", w);
    g_rl.kiRegen = RlFind("KiRegenRate", "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B F9 BA AF 22 00 00", w);
    g_rl.wok = g_rl.ctor && g_rl.recomp && g_rl.dtor && g_rl.hp && g_rl.ki && g_rl.kiRegen;
    if (g_rl.wok) Log("BOSS RUSH real level: StatusRecompute +%llX, HP fill +%llX, Ki fill +%llX, Ki regen +%llX (by pattern)", (unsigned long long)(g_rl.recomp - B),
                      (unsigned long long)(g_rl.hp - B), (unsigned long long)(g_rl.ki - B), (unsigned long long)(g_rl.kiRegen - B));
    return g_rl.wok;
}
static __attribute__((noinline)) uint16_t RlMissionLevel(uint32_t mission, uint8_t key, const float* pos) {
    uint16_t v = 0;
    __try { v = ((uint16_t (*)(uint32_t, uint8_t, const float*))g_rl.lvl)(mission, key, pos); } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0; }
    return v;
}
static __attribute__((noinline)) uint64_t RlCurve(uint32_t lvl) {  // T(level) x const x 1000 (the scale cancels in the ratio)
    int64_t v = 0;
    __try { v = ((int64_t (*)(uint32_t, uint32_t))g_rl.curve)(lvl & 0xFFFF, 1000); } __except (EXCEPTION_EXECUTE_HANDLER) { v = 0; }
    return v > 0 ? (uint64_t)v : 0;
}
// the game's re-level, step for step as at 0xA9FFD4: the level, a zeroed 0x88 status context, StatusRecompute, HP / Ki fill, Ki regen
// (that last call takes the Ki block, rcx = st+0x98, still in rcx after the Ki fill in the game). 1 = ran, 0 = faulted.
static __attribute__((noinline)) int RlApply(uint64_t st, uint32_t lvl) {
    __attribute__((aligned(16))) uint8_t buf[0x90];
    __try {
        memset(buf, 0, sizeof buf);
        *(volatile uint32_t*)(st + 0x34) = lvl;
        const uint64_t ctx = ((uint64_t (*)(void*))g_rl.ctor)(buf);
        ((void (*)(uint64_t, uint64_t))g_rl.recomp)(st, ctx);
        ((void (*)(void*))g_rl.dtor)(buf);
        ((void (*)(uint64_t))g_rl.hp)(st + 0x38);
        ((void (*)(uint64_t))g_rl.ki)(st + 0x98);
        ((void (*)(uint64_t))g_rl.kiRegen)(st + 0x98);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
typedef struct { uint64_t st, mx, cur; uint32_t lvl; float ki; } RlStat;
static int RlRead(uint64_t a, RlStat* o) {  // [st+0x34] level, [st+0x50] max HP, [st+0x58] HP, [st+0xB0] max Ki (Ki block st+0x98, +0x18)
    memset(o, 0, sizeof *o);
    return Rd64(a + 0x3A0, &o->st) && o->st && TrRdBytes(&o->lvl, o->st + 0x34, 4) && Rd64(o->st + 0x50, &o->mx) && Rd64(o->st + 0x58, &o->cur) &&
           TrRdBytes(&o->ki, o->st + 0xB0, 4);
}
static int RushCurveVerified(void) {  // -1 never checked, 0 missed, 1 matched
    char fp[MAX_PATH]; TrFilePath(fp, "Nioh3Training_learned.ini");
    return (int)GetPrivateProfileIntA("BossHomeHp", "CurveVerified", -1, fp);
}
static void RushCurveVerifiedSet(int v) {
    char fp[MAX_PATH]; TrFilePath(fp, "Nioh3Training_learned.ini");
    WritePrivateProfileStringA("BossHomeHp", "CurveVerified", v ? "1" : "0", fp);
}
// the predicted base-game max HP for the compensation (0 = none); levels and curve values out for the plan and the log
static uint64_t RushCurveBase(uint64_t a, uint32_t chr, uint64_t spawn, int* arenaL, int* ownL, uint64_t* cA, uint64_t* cO, char* why, int nwhy) {
    uint64_t st = 0; uint32_t cur = 0;
    *arenaL = *ownL = 0; *cA = *cO = 0; why[0] = 0;
    if (!Rd64(a + 0x3A0, &st) || !st || !TrRdBytes(&cur, st + 0x34, 4)) { snprintf(why, nwhy, "status unreadable"); return 0; }
    *arenaL = (int)cur;
    const ArenaRow* r = FindRowChr(chr);
    if (!r || !r->mission) { snprintf(why, nwhy, "no own mission row for chr %u", chr); return 0; }
    const uint64_t rec = TrMissionRec(r->mission);
    uint16_t typ = 0, jl[4] = {0, 0, 0, 0}; uint8_t key = 0;
    if (!rec || !TrRdBytes(&typ, rec + 0x15A, 2) || !TrRdBytes(&key, rec + 0x15C, 1) || !TrRdBytes(jl, rec + 0x176, 8)) { snprintf(why, nwhy, "mission 0x%X record not found", r->mission); return 0; }
    if (!RlInit()) { snprintf(why, nwhy, "patterns missing"); return 0; }
    __attribute__((aligned(16))) float pos[4] = {r->b[0], r->b[1], r->b[2], 1.0f};
    const uint16_t lvl = RlMissionLevel(r->mission, key, pos);
    *ownL = lvl;
    *cA = cur && cur < 0x10000 ? RlCurve(cur) : 0; *cO = lvl ? RlCurve(lvl) : 0;
    const uint64_t b = N3RushBaseFromCurve(spawn, *cO, *cA);
    Log("BOSS RUSH own level: chr %u, own mission %s 0x%X (type %u, key %u, record levels j1-j4 %u/%u/%u/%u): own level %u, this arena %u; curve %llu / %llu; max HP %llu here -> predicted base-game %llu%s",
        chr, r->id, r->mission, (unsigned)typ, (unsigned)key, jl[0], jl[1], jl[2], jl[3], (unsigned)lvl, cur, (unsigned long long)*cO, (unsigned long long)*cA,
        (unsigned long long)spawn, (unsigned long long)b, b ? "" : " (none: outside 0.1x .. 1.0x of this arena's HP, or a curve value missing)");
    if (!b) snprintf(why, nwhy, "own level %u vs arena %u: no lower base-game HP", (unsigned)lvl, cur);
    return b;
}
// Real level on a fresh boss. N3RL_GO = kept (*realMax, *realKi); else why (N3RL_*, or RL_PATTERNS / RL_FAULT) with the arena level back.
enum { RL_PATTERNS = 100, RL_FAULT = 101 };
static int RushRealLevel(char slot, uint32_t chr, uint64_t a, uint32_t arenaL, uint32_t ownL, uint64_t pred, uint64_t arenaMax, uint64_t* realMax, float* realKi, uint64_t* backMax) {
    RlStat s0, s1, s2;
    *realMax = 0; *realKi = 0; *backMax = arenaMax;
    if (!RlInitWrite()) return RL_PATTERNS;
    if (!RlRead(a, &s0) || s0.lvl != arenaL || s0.mx != arenaMax) return N3RL_READBACK;  // changed since the plan: leave it alone
    const int ran = RlApply(s0.st, ownL);
    const int rd = RlRead(a, &s1);
    const int why = !ran ? RL_FAULT : !rd ? N3RL_READBACK : N3RlCheck(ownL, s1.lvl, pred, arenaMax, s1.mx, s1.cur, N3RlPlanRaises(pred, arenaMax));
    if (why == N3RL_GO) {
        *realMax = s1.mx; *realKi = s1.ki;
        Log("BOSS RUSH real level: slot %c chr %u level %u -> %u (its own mission), max HP %llu -> %llu (curve prediction %llu), max Ki %.0f -> %.0f; base-game stats, the player's hits x1.00",
            slot, chr, arenaL, ownL, (unsigned long long)arenaMax, (unsigned long long)s1.mx, (unsigned long long)pred, (double)s0.ki, (double)s1.ki);
        return N3RL_GO;
    }
    const int back = RlApply(s0.st, arenaL) && RlRead(a, &s2);
    if (back) *backMax = s2.mx;
    Log("BOSS RUSH real level NOT kept: slot %c chr %u level %u -> %u gave level %u, HP %llu / %llu (curve prediction %llu): %s; arena level put back: %s (level %u, max HP %llu, was %llu)",
        slot, chr, arenaL, ownL, s1.lvl, (unsigned long long)s1.cur, (unsigned long long)s1.mx, (unsigned long long)pred,
        why == RL_FAULT ? "the re-level faulted" : N3RlWhyName(why), back ? "ok" : "FAILED", back ? s2.lvl : 0u, (unsigned long long)(back ? s2.mx : 0), (unsigned long long)arenaMax);
    return why;
}
// the boss stands in its own arena: this world is its row's world and its position is within 40 m of the row's boss position
static __attribute__((noinline)) int RushAtHome(uint64_t a, uint32_t chr, float* dist) {
    const ArenaRow* r = FindRowChr(chr); float p[4] = {0, 0, 0, 0};
    *dist = -1.0f;
    if (!r || !TrRdBytes(p, a + 0x110, 16)) return 0;
    const float dx = p[0] - r->b[0], dy = p[1] - r->b[1], dz = p[2] - r->b[2];
    *dist = sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f;
    return N3RlAtHome(CurWorld(), r->world, dx, dy, dz);
}
static struct { uint64_t act, spawn, home, base, realMax; uint32_t chr; int pct, comp, lvlFrom, lvlTo, real, checks, hitLogged, watchDone; DWORD at; const char* src; } g_rhp;
static void RushHpTick(const N3RushCfg* c, DWORD now) {  // rush live: each new boss -> its own level (else its base-game HP -> the compensation)
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!g_bv_live[s].live || !g_bv_live[s].hm) continue;
        const uint64_t a = BvActor(s); if (!a) continue;
        if (a != g_rhp.act || g_bv_live[s].chr != g_rhp.chr) {  // a new boss (test8: the next boss can reuse the actor address)
            if (g_bv_live[s].hc != g_bv_live[s].hm) continue;  // only a fresh boss
            uint32_t mis = 0, mode = 0; uint8_t jr = 0; const int msOk = MsRead(&mis, &jr, &mode);
            const uint64_t home = msOk ? RushHomeHp(g_bv_live[s].chr, jr) : 0;
            uint64_t spawn = g_bv_live[s].hm;
            int aL = 0, oL = 0; uint64_t cA = 0, cO = 0; char why[160];
            const uint64_t pred = RushCurveBase(a, g_bv_live[s].chr, spawn, &aL, &oL, &cA, &cO, why, (int)sizeof why);
            float homeDist = -1.0f; const int atHome = RushAtHome(a, g_bv_live[s].chr, &homeDist);
            int ver = RushCurveVerified();
            if (home && pred && aL != oL && !atHome) {  // the mapping check: prediction vs the HP learned in the boss's own mission
                const int ok = N3RushCurveMatches(pred, home);
                Log("BOSS RUSH level curve check: chr %u predicted %llu vs learned %llu in its own mission: %s", g_bv_live[s].chr, (unsigned long long)pred,
                    (unsigned long long)home, ok ? "MATCH (within 10 %): CurveVerified=1, used for bosses with no learned HP" : "MISMATCH: CurveVerified=0, the prediction is not used");
                if (ok != ver) RushCurveVerifiedSet(ok);
                ver = ok;
            }
            uint64_t rlPred = 0, realMax = 0, backMax = spawn; float realKi = 0;
            int rl = N3RlPlan((uint32_t)aL, (uint32_t)oL, cA, cO, spawn, atHome, home, &rlPred);
            if (rl == N3RL_GO) rl = RushRealLevel((char)('A' + s), g_bv_live[s].chr, a, (uint32_t)aL, (uint32_t)oL, rlPred, spawn, &realMax, &realKi, &backMax);
            else if (oL || atHome) Log("BOSS RUSH real level skipped: slot %c chr %u own record level %d, this arena %d (curve %llu / %llu, prediction %llu vs %llu here, learned home %llu, %.1f m from its own arena, world 0x%02X): %s",
                             'A' + s, g_bv_live[s].chr, oL, aL, (unsigned long long)cO, (unsigned long long)cA, (unsigned long long)rlPred, (unsigned long long)spawn,
                             (unsigned long long)home, (double)homeDist, CurWorld() & 0xFF, N3RlWhyName(rl));
            memset(&g_rhp, 0, sizeof g_rhp);
            g_rhp.act = a; g_rhp.chr = g_bv_live[s].chr; g_rhp.home = home; g_rhp.pct = c->hpPct; g_rhp.lvlFrom = aL; g_rhp.lvlTo = oL; g_rhp.at = now;
            if (rl == N3RL_GO) {  // real stats: nothing to compensate (the tier never cuts the player)
                g_rhp.real = 1; g_rhp.realMax = realMax; g_rhp.spawn = realMax; g_rhp.base = realMax; g_rhp.src = "real level";
                g_rhp.comp = N3RushArenaCompPct(realMax, realMax, c->hpPct);
                if (home) Log("BOSS RUSH real level vs learned: chr %u max HP %llu at level %d, learned %llu in its own mission: %s", g_bv_live[s].chr,
                              (unsigned long long)realMax, oL, (unsigned long long)home, N3RlMatchesHome(realMax, home) ? "MATCH (within 10 %)" : "MISMATCH");
                Log("BOSS RUSH boss spawned: slot %c chr %u at its own level %d: max HP %llu, max Ki %.0f (journey %u), health %d %%, player damage x1.00",
                    'A' + s, g_bv_live[s].chr, oL, (unsigned long long)realMax, (double)realKi, (unsigned)jr, c->hpPct);
                return;
            }
            spawn = backMax;  // the arena level (put back when a re-level was tried)
            const uint64_t base = atHome ? spawn : home ? home : ver == 1 ? pred : 0;  // at home: the game's stats are the home stats
            g_rhp.spawn = spawn; g_rhp.base = base; g_rhp.watchDone = 1;
            g_rhp.src = atHome ? "in its own arena" : home ? "learned in its own mission" : base ? "level curve (verified)" : pred ? "level curve NOT verified yet: unused" : "not known";
            g_rhp.comp = N3RushArenaCompPct(spawn, base, c->hpPct);
            Log("BOSS RUSH boss spawned: slot %c chr %u max HP %llu here (level %d), base-game %llu (%s%s%s, journey %u), health %d %% -> arena level compensation x%d.%02d%s",
                'A' + s, g_bv_live[s].chr, (unsigned long long)spawn, aL, (unsigned long long)base, g_rhp.src, why[0] ? "; " : "", why, (unsigned)jr, c->hpPct,
                g_rhp.comp / 100, g_rhp.comp % 100, g_rhp.comp > 100 ? "" : " (none: the player's hits x1.00)");
            if (g_rhp.comp > 100) Log("BOSS RUSH arena level compensation: the boss takes x%d.%02d damage (effective HP %llu = base-game %llu x %d %%); the player is never cut",
                                      g_rhp.comp / 100, g_rhp.comp % 100, (unsigned long long)(spawn * 100 / (uint64_t)g_rhp.comp), (unsigned long long)base, c->hpPct);
            return;
        }
        if (a == g_rhp.act && g_rhp.real && !g_rhp.watchDone) {  // the hold watch: +1 s, +5 s and the first hit, read from the status itself
            RlStat k;
            if (RlRead(a, &k) && k.mx) {
                if (!N3RlHolds(g_rhp.realMax, k.mx)) {  // the game rebuilt another max: back to the compensation against the real HP
                    g_rhp.real = 0; g_rhp.watchDone = 1; g_rhp.spawn = k.mx; g_rhp.base = g_rhp.realMax; g_rhp.src = "real level reverted";
                    g_rhp.comp = N3RushArenaCompPct(k.mx, g_rhp.realMax, g_rhp.pct);
                    Log("BOSS RUSH real level REVERTED +%lu ms: chr %u level %u, HP %llu / %llu (real %llu): arena level compensation x%d.%02d from now on",
                        now - g_rhp.at, g_rhp.chr, k.lvl, (unsigned long long)k.cur, (unsigned long long)k.mx, (unsigned long long)g_rhp.realMax, g_rhp.comp / 100, g_rhp.comp % 100);
                } else {
                    if (!g_rhp.hitLogged && k.cur < k.mx) {
                        g_rhp.hitLogged = 1;
                        Log("BOSS RUSH real level holds after the first hit +%lu ms: chr %u level %u, HP %llu / %llu", now - g_rhp.at, g_rhp.chr, k.lvl,
                            (unsigned long long)k.cur, (unsigned long long)k.mx);
                    }
                    if (g_rhp.checks < 2 && now - g_rhp.at >= (g_rhp.checks ? 5000u : 1000u)) {
                        ++g_rhp.checks;
                        Log("BOSS RUSH real level holds +%lu ms: chr %u level %u, HP %llu / %llu", now - g_rhp.at, g_rhp.chr, k.lvl, (unsigned long long)k.cur, (unsigned long long)k.mx);
                    }
                    if (g_rhp.hitLogged && g_rhp.checks >= 2) g_rhp.watchDone = 1;
                }
            }
        }
        if (a == g_rhp.act && c->hpPct != g_rhp.pct) {  // health % changed mid-fight: the compensation follows (real level: stays x1.00)
            const int was = g_rhp.comp;
            g_rhp.pct = c->hpPct;
            g_rhp.comp = N3RushArenaCompPct(g_rhp.spawn, g_rhp.base, c->hpPct);
            Log("BOSS RUSH health %d %% mid-fight: slot %c chr %u, arena level compensation x%d.%02d -> x%d.%02d", c->hpPct, 'A' + s, g_rhp.chr,
                was / 100, was % 100, g_rhp.comp / 100, g_rhp.comp % 100);
        }
        return;
    }
}
// [BossAI] RushKiBarColors (read at game start, default 1): the boss Ki bar shows the speed event while a Boss Rush fight is live
// (rush_kicolor_calc.h: amber faster, blue slower, pulsing crimson overdrive, stock at normal speed). Painted by the gold Ki bar's vertex
// tint (training_gold_ki.h KiFillTint; hooks HookGoldKi 1D220C1 + HookGoldQuad 1CD7CD, both found by rvas.json pattern on any build,
// bytes checked before patching), installed at the first coloured event. A hook not found = no colours, one RUSHKI line.
static int g_cfg_rushki = 1;
static char g_rk_ini[MAX_PATH];
// test12 (user 02:47): Boss Rush page row 'Ki bar colours' (Boss Rematch): on = -1 asks, 0 / 1 sets now (no restart) and saves
// [BossAI] RushKiBarColors. The next RushKiTick paints or restores (stock) at once. Returns the value now.
N3T_API int Nioh3Training_RushKiColors(int on) {
    if (on == 0 || on == 1) {
        g_cfg_rushki = on;
        if (g_rk_ini[0]) WritePrivateProfileStringA("BossAI", "RushKiBarColors", on ? "1" : "0", g_rk_ini);
        Log("RUSHKI: RushKiBarColors %d (menu, saved)", on);
    }
    return g_cfg_rushki;
}
static int g_rk_last = -1, g_rk_hookTried;
static volatile LONG g_rk_logs;
static void RushKiTick(int rushLive, int kind, int tempoFast, int pct) {
    uint64_t pc = 0, pm = 0; int pok = 0, why = 0;
    if (g_cfg_rushki && rushLive) pok = PlayerHp(&pc, &pm);
    const int vis = N3RkWant(g_cfg_rushki, rushLive, pok, pc, kind, tempoFast, &why);
    if (vis && !g_rk_hookTried) {
        g_rk_hookTried = 1;
        if (!g_gold_hooked) { HookGoldKi(); HookGoldQuad(); g_gold_hooked = 1; }
        if (KiTintReady()) Log("RUSHKI: boss Ki bar colours on (orange faster, blue slower, crimson overdrive, violet tempo shift, steady; RushKiBarColors 1)");
        else Log("RUSHKI: boss Ki bar colours skipped: %s%s%s not found / bytes differ on this game build (see the GOLDKI lines), the bar stays stock",
                 g_gk_site_ok ? "" : "Ki row call site 1D220C1 ", g_gk_quad_ok ? "" : "UiQuadBuild 1CD7CD ", Grva(0x1CEA08) ? "" : "element widget getter 1CEA08");
    }
    const int paint = vis && KiTintReady() ? vis : N3RK_STOCK;
    InterlockedExchange(&g_rk_at, (LONG)(GetTickCount() | 1u));
    InterlockedExchange(&g_rk_vis, paint);
    InterlockedExchange(&g_rk_live, g_cfg_rushki && rushLive);  // test11: the rush owns the boss Ki bar colour (GoldKiBar's learner stands down)
    if (paint != g_rk_last) {
        if ((g_rk_last > 0 || paint) && InterlockedIncrement(&g_rk_logs) <= 400) {
            if (paint) Log("RUSHKI: boss Ki bar %s -> %s (event %s, boss speed %d %%)", N3RkName(g_rk_last > 0 ? g_rk_last : 0), N3RkName(paint), N3RushKindName(kind), pct);
            else Log("RUSHKI: boss Ki bar %s -> stock (%s)", N3RkName(g_rk_last), vis ? "hook not in" : N3RkWhyName(why));
        }
        g_rk_last = paint;
    }
}
// The game is paused: our mod menu's pause, the F9 freeze, the game's own pause bytes, or time scale 0.
static int RushGamePaused(void) {
    if (g_menu_frozen || g_dbg_frozen) return 1;
    const uint8_t* gs = GameState();
    if (gs && (gs[3] | gs[4])) return 1;
    const float ts = DbgTimeScale();
    return ts >= 0.0f && ts < 0.01f;
}
static void RushTick(int live) {
    const ULONGLONG real = GetTickCount64();
    const int paused = RushGamePaused();
    const ULONGLONG now = N3RushClockStep(&g_rush_clk, real, paused);  // event time (holds while paused)
    N3RushCfg c;
    AcquireSRWLockShared(&g_rush_lock); c = g_rush_in; ReleaseSRWLockShared(&g_rush_lock);
    const LONG64 lease = g_rush_lease;
    const int on = lease && c.on && real - (ULONGLONG)lease < N3RUSH_LEASE_MS;
    {   // move cancelling while the run is on (between bosses too; bosses only); want 0 = back to the ini value (AttackRecoveryPct)
        const int want = on && c.recoveryPct != 100 ? c.recoveryPct : 0;
        static int s_rec_warned;
        if (want != g_rush_rec_on && (EaRecoveryLive(want) || !want)) g_rush_rec_on = want;
        // the lockout on top: each attack rolls cancelChancePct, then cancelCdMs of stock after a cancel (off = 100 / 0, also after the run)
        const int gc = want ? c.cancelChancePct : 100, gd = want ? c.cancelCdMs : 0;
        static int s_gc = 100, s_gd = 0;
        if ((gc != s_gc || gd != s_gd) && EaRecoveryGate(gc, gd)) { s_gc = gc; s_gd = gd; }
        else if (want && want != g_rush_rec_on && !s_rec_warned) {
            s_rec_warned = 1;
            Log("BOSS RUSH move cancelling %d %%: not applied ([BossAI] AttackRecoveryPct hook not installed: set AttackRecoveryPct != 100 or RushMoveCancel = 1)", want);
        }
    }
    if (!on || !live) {
        RushHomeLearnTick();  // test11: base-game HP of a boss fought in its own mission
        g_rhp.act = 0;
        if (g_rush_live) {
            Log("BOSS RUSH modifiers: stock (%s)", !on ? "run over" : "no live boss");
            EaRecoveryGateReport(!on ? "run over" : "fight over");  // cancel counts per boss for this fight, then cleared
            RushTallyLog(!on ? "run over" : "fight over");
        }
        InterlockedExchange(&g_rush_live, 0); InterlockedExchange(&g_rush_pct, 100); InterlockedExchange(&g_rush_kind, 0);
        InterlockedExchange(&g_rush_toBoss, 100); InterlockedExchange(&g_rush_byBoss, 100);
        N3RushReset(&g_rush_st, c.seed ^ (uint32_t)now);
        RushKiTick(0, N3R_NONE, 0, 100);  // the boss Ki bar back to stock at once
        return;
    }
    if (paused != g_rush_paused) { g_rush_paused = paused; Log("BOSS RUSH speed: %s (game %s)", paused ? "held" : "running", paused ? "paused" : "resumed"); }
    if (paused) RushKiTick(1, N3RushShownKind(&g_rush_st, now), now >= g_rush_st.tempoAt, (int)g_rush_pct);  // the Ki bar colour holds with the event
    if (paused) return;  // the event and its speed stay as they are; the clock above does not move
    int hp = -1;  // lowest live boss HP % (enrage); unknown = no enrage
    for (int s = 0; s < N3T_SLOTS; ++s)
        if (g_bv_live[s].live && g_bv_live[s].hm) { const int p = (int)(g_bv_live[s].hc * 100 / g_bv_live[s].hm); if (hp < 0 || p < hp) hp = p; }
    const int was = g_rush_st.kind;
    const int pct = N3RushStep(&c, &g_rush_st, now, hp);
    const int shown = N3RushShownKind(&g_rush_st, now);  // ramp: the colour switches at the start of a ramp (in and out)
    InterlockedExchange(&g_rush_pct, pct); InterlockedExchange(&g_rush_kind, shown);
    RushKiTick(1, shown, now >= g_rush_st.tempoAt, pct);  // the boss Ki bar's colour follows the event (rush_kicolor_calc.h)
    RushHpTick(&c, (DWORD)real);  // test11: real max HP (base-game x tier)
    InterlockedExchange(&g_rush_toBoss, g_rhp.act && g_rhp.comp > 100 ? g_rhp.comp : 100); InterlockedExchange(&g_rush_byBoss, c.dmgPct);  // user 02:24: the player's hits never cut; test13: x comp on an arena-levelled boss
    if (!g_rush_live) { for (int w = 0; w < 2; ++w) { g_rush_tally_n[w] = 0; g_rush_tally_raw[w] = 0; g_rush_tally_out[w] = 0; }
        InterlockedExchange(&g_rush_live, 1); Log("BOSS RUSH modifiers: live (boss HP %d %%)", hp);
        Log("BOSS RUSH player damage multiplier x%d.%02d (1.00 = untouched; above 1.00 only as arena level compensation, never a cut; Practice DamageDealtPct untouched); boss damage %d %% (%s)",
            (int)g_rush_toBoss / 100, (int)g_rush_toBoss % 100, c.dmgPct, c.dmgPct != 100 || g_hpdmg_hooked ? "hit hook on, player hits tallied every 30 s" : "no hit hook, nothing changes a hit");
    }
    if (!N3RushSpeedStock(&c)) PstSpdHookInstall();
    if ((c.dmgPct != 100 || g_rhp.comp > 100) && !g_hpdmg_hooked) HpDmgHookInstall("Boss Rush damage / arena level compensation");
    static ULONGLONG s_tallyAt; if (!s_tallyAt || s_tallyAt > now + 30000) s_tallyAt = now + 30000;  // first tick / clock restarted
    if (now >= s_tallyAt) { s_tallyAt = now + 30000; RushTallyLog("last 30 s"); }  // test13: raw vs applied while the fight runs, not only at its end
    if (g_rush_st.kind != was && InterlockedIncrement(&g_rush_logs) <= 200)
        Log("BOSS RUSH speed: %s -> %s, boss speed %d %% now, target %d %%, ramp %d ms in / %d ms out inside a %llu ms phase (boss HP %d %%)", N3RushKindName(was),
            N3RushKindName(g_rush_st.kind), pct, g_rush_st.kind ? g_rush_st.target : N3RushScaled(&c, 100), g_rush_st.kind ? g_rush_st.rampMs : 0, g_rush_st.kind ? g_rush_st.rampMs : 0,
            g_rush_st.kind ? (unsigned long long)(g_rush_st.until - g_rush_st.start) : 0ull, hp);
}
