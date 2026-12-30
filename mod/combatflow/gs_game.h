// gs_game.h - Guardian Spirit attacks in the running game: which one plays, whether its last hit is over (gs_calc.h), the speed of the
// player and of the called spirit (Combat tool, speed_add), and the early end (the game's own action change to the attack's own way out).
// Reads are guarded; places are found by byte pattern (AoFindOffsets, Grva / GrFn). Included by combatflow.c, runs on the game thread.
#ifndef N3_GS_GAME_H
#define N3_GS_GAME_H
#include "../common/move_names/an_read.h"
#include "../common/move_names/an_name_calc.h"
#include "../shared/abi/combat_abi.h"
#include "gs_calc.h"

static AoOffs g_gs_offs;
static volatile LONG g_gs_offsState;   // 0 idle, 1 ready, -1 not found
static volatile LONG g_gs_cfgOverall = 100;
static volatile LONG g_gs_cfgWindup = 100;
static volatile LONG g_gs_cfgAfterMode = GS_AFTER_OFF;
static volatile LONG g_gs_cfgAfterSpeed = 250;
static volatile LONG g_gs_cfgSummon = 1;

// Lock-free speed state read by N3CombatApi::speed_add callback on any game thread.
static volatile LONG g_gs_speedGate;   // 1 while Guardian Spirit speed control may act
static volatile LONG g_gs_playerPct = 100;
static volatile LONG g_gs_spiritPct = 100;
static volatile uint64_t g_gs_spiritActor;
static int g_gs_combatHandle;          // >0 once speed_add registered, -1 if unavailable
static volatile LONG g_gs_combatState; // 0 waiting, 1 ready, -1 no Combat tool / no SPEED cap

// Cached parsed action file descriptors (player Guardian Spirit table + optional summoned spirit actor table).
static GsFile g_gs_plFile;
static GsFile g_gs_spFile;

// Cast tracking (game thread only).
static uint32_t g_gs_castWord;
static uint32_t g_gs_castAct;
static int g_gs_castPrevHit;
static int g_gs_castEnded;
static int g_gs_castSpedLogged;
static float g_gs_castFrame;
static int g_gs_wasOther;              // a companion or another skill came in between: a new friend is not surely the spirit
static uint64_t g_gs_me;
static DWORD g_gs_castStartMs;
static uint64_t g_gs_wasFriendly[64];
static int g_gs_wasFriendlyN = -1;

// Diagnostic status for the Combat Flow menu page (read on menu thread).
static volatile LONG g_gs_lastWord, g_gs_lastDid;  // the last attack; 1 = the rest was faster, 2 = ended
static char g_gs_lastSkill[64];                     // game thread, for the log

// Stale summoned Guardian Spirit actor watchdog (pattern-resolved across 2.02 / 3.00 / 3.01, zero hardcoded RVAs).
// COND 0x0321 checks IsActive(ctrl) (ctrl+0xEE0 type-2 GS actors). If an interrupted/cancelled GS skill leaves a
// type-2 GS actor orphaned in ctrl+0xEE0 permanently, all RT+X / RT+Y Guardian Spirit skills lock out until cleared
// via DespawnSlot(ctrl, 0x15 / 0x16).
typedef uint8_t (*GsActiveFn)(uint64_t ctrl);
typedef void (*GsDespawnFn)(uint64_t ctrl, uint32_t slot);
static GsActiveFn g_gs_isActiveFn;
static GsDespawnFn g_gs_despawnFn;
static DWORD g_gs_stuckSinceMs;

#define GS_PAT_ACTIVE       "48 8B 91 ?? ?? 00 00 48 8B 02 48 3B C2 74 2A 48 8B 48 10 48 8B 49 20 48 85 C9 74 15 F6 01 0F 75 10 48 8B 89 ?? ?? 00 00 83 B9 ?? ?? 00 00 02 74 05"
#define GS_PAT_DESPAWN_BODY "48 8B 40 20 48 85 C0 74 ?? 48 8B 91 ?? ?? 00 00 48 8B 1A 48 3B DA"

static void GsFindCleaners(void) {
    const uint8_t* const act = CnOne(GS_PAT_ACTIVE);
    const uint8_t* const body = CnOne(GS_PAT_DESPAWN_BODY);
    const uint8_t* despawn = 0;
    if (body) {
        static const uint8_t kPro[15] = {0x48,0x89,0x5C,0x24,0x08, 0x48,0x89,0x74,0x24,0x10, 0x57, 0x48,0x83,0xEC,0x20};
        for (size_t back = 16; back <= 0x40; ++back) {
            if (memcmp(body - back, kPro, sizeof kPro) == 0) { despawn = body - back; break; }
        }
    }
    g_gs_isActiveFn = (GsActiveFn)(uintptr_t)act;
    g_gs_despawnFn = (GsDespawnFn)(uintptr_t)despawn;
    Log("GUARDIAN SPIRIT: stale-actor guard %s (active +%llX, despawn +%llX)",
        (act && despawn) ? "ready" : "unavailable",
        act ? (unsigned long long)((uintptr_t)act - B) : 0ull,
        despawn ? (unsigned long long)((uintptr_t)despawn - B) : 0ull);
}

static __attribute__((noinline)) int GsCallIsActive(uint64_t ctrl) {
    if (!ctrl || !g_gs_isActiveFn) return 0;
    __try { return g_gs_isActiveFn(ctrl) ? 1 : 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

static __attribute__((noinline)) int GsCallDespawnSlots(uint64_t ctrl) {
    if (!ctrl || !g_gs_despawnFn) return 0;
    __try {
        g_gs_despawnFn(ctrl, 0x15u);
        g_gs_despawnFn(ctrl, 0x16u);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}

static void GsWatchdogTick(uint64_t ctrl, DWORD now, int inSpiritSkill) {
    if (!ctrl || !g_gs_isActiveFn || !g_gs_despawnFn || inSpiritSkill) { g_gs_stuckSinceMs = 0; return; }
    if (!GsCallIsActive(ctrl)) { g_gs_stuckSinceMs = 0; return; }
    if (!g_gs_stuckSinceMs) { g_gs_stuckSinceMs = now ? now : 1; return; }
    const DWORD stuckMs = now - g_gs_stuckSinceMs;
    if (stuckMs < 8000u) return;
    const int ok = GsCallDespawnSlots(ctrl);
    const int after = GsCallIsActive(ctrl);
    Log("GUARDIAN SPIRIT: cleared stale summoned spirit actor (stuck %lu ms outside GS skill, call=%d, activeAfter=%d)",
        (unsigned long)stuckMs, ok, after);
    g_gs_stuckSinceMs = after ? (now ? now : 1) : 0;
}

static GsCfg GsCfgNow(void) {
    GsCfg c;
    c.overallSpeed = (int)g_gs_cfgOverall;
    c.windupSpeed = (int)g_gs_cfgWindup;
    c.afterMode = (int)g_gs_cfgAfterMode;
    c.afterSpeed = (int)g_gs_cfgAfterSpeed;
    c.includeSummon = (int)g_gs_cfgSummon;
    return GsSanitize(c);
}

static __attribute__((noinline)) int GsCopy(void* dst, uint64_t src, size_t n) {
    if (!src || src < 0x10000ull) return 0;
    __try { memcpy(dst, (const void*)(uintptr_t)src, n); return 1; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int GsRd64(uint64_t a, uint64_t* out) { return GsCopy(out, a, 8); }
static __attribute__((noinline)) int GsRd32(uint64_t a, uint32_t* out) { return GsCopy(out, a, 4); }
static __attribute__((noinline)) int GsRd16(uint64_t a, uint16_t* out) { return GsCopy(out, a, 2); }

static float GsReadHitFrame(uint64_t chr, uint64_t ctrl) {
    float af = 0.f;
    if (!GsCopy(&af, ctrl + 0x78, 4) || !(af == af) || af < 0.f) af = 0.f;
    uint64_t mo = 0;
    if (GsRd64(chr + 0x40, &mo) && mo) {
        static const uint32_t kSlot[3][2] = {{0x10D7u, 0x1060u}, {0x1183u, 0x10F0u}, {0xBC0u, 0xB38u}};
        for (int i = 0; i < 3; ++i) {
            uint8_t on = 0; float cf = 0.f;
            if (GsCopy(&on, mo + kSlot[i][0], 1) && on && GsCopy(&cf, mo + kSlot[i][1], 4) && cf == cf && cf >= 0.f)
                return cf;
        }
    }
    return af;
}

// Parse one loaded LFM action file descriptor X = [P+0x30] into out (cached by X). Runs once per descriptor.
static int GsLoadFile(uint64_t P, GsFile* out) {
    uint64_t X = 0, A = 0, RP = 0; uint16_t n = 0;
    if (!GsRd64(P + 0x30, &X) || !X) return 0;
    if (!GsRd64(X + 0x88, &A) || !A || !GsRd64(X + 0x90, &RP) || !RP || !GsRd16(X + 0x98, &n) || !n || n > 2048) return 0;
    uint64_t rowMid = 0;
    GsRd64(RP + 8ull * (uint64_t)(n / 2), &rowMid);
    const uint64_t check[4] = {A, RP, n, rowMid};
    if (out->descPtr == X && !memcmp(out->check, check, sizeof check)) return out->n > 0;

    uint64_t r0 = 0, rp0 = 0, rp1 = 0, stride = 0;
    if (!GsRd64(RP, &rp0) || !GsRd64(A + 0x20, &r0) || r0 != rp0) return 0;
    if (n == 1) stride = 0xF0;
    else if (GsRd64(RP + 8, &rp1)) {
        for (uint64_t sd = 8; sd <= 0x800 && !stride; sd += 8) {
            uint64_t r1 = 0;
            if (GsRd64(A + sd + 0x20, &r1) && r1 == rp1) stride = sd;
        }
    }
    if (!stride) return 0;

    // Optional spawned-object table (sub-table 7: 336B rows at X+0x1A0/+0x1A8) for fast visual-only spawn filtering.
    uint64_t a7 = 0; uint16_t c7 = 0;
    const int have7 = GsRd64(X + 0x1A0, &a7) && a7 && GsRd16(X + 0x1A8, &c7) && c7 && c7 <= 4096;

    out->descPtr = 0;
    out->n = 0;
    if (n > GS_MAX_ACTS) {  // not read by halves: an action left out could be the one that still hits
        out->descPtr = X; memcpy(out->check, check, sizeof check);
        Log("GUARDIAN SPIRIT: action file with %d actions is too long, only the overall speed applies", (int)n);
        return 0;
    }
    const int lim = n;
    static uint8_t hbBuf[64 * 192];
    static uint16_t kOf[GS_MAX_ACTS];
    for (int k = 0; k < lim; ++k) {
        uint64_t rpk = 0, rk = 0, h = 0;
        uint16_t fc[2] = {0, 0};
        uint8_t row[0x150];
        const uint64_t o = A + (uint64_t)k * stride;
        if (!GsRd64(RP + 8ull * (uint64_t)k, &rpk) || !GsRd64(o + 0x20, &rk) || rk != rpk || !GsCopy(row, rpk, sizeof row))
            continue;
        const uint16_t id = GsU16(row, 0x0C), nxt = GsU16(row, 0xE0);
        uint32_t sk = 0xFFFFFFFFu;
        if (g_gs_offs.skill + 4 <= sizeof row) memcpy(&sk, row + g_gs_offs.skill, 4);

        uint16_t evId[16], evFr[16]; uint8_t evHit[16];
        for (int e = 0; e < 16; ++e) {
            evId[e] = GsU16(row, 0x40 + 6 * e);
            evFr[e] = GsU16(row, 0x42 + 6 * e);
            evHit[e] = 1;
            if (have7 && evId[e] >= 20000u && evId[e] != 0xFFFFu) {
                const uint32_t idx = (uint32_t)(evId[e] - 20000u);
                if (idx < c7) {
                    uint64_t ob = 0; uint8_t b[0x120];
                    if (GsRd64(a7 + 8ull * idx, &ob) && GsCopy(b, ob, sizeof b)) {
                        // Conservative check: if byte +0x14 <= 2, no own hitbox slot (+0x15 == 0xFF), no components (+0x110..+0x11B == 0xFFFF),
                        // and no child objects (+0x100..+0x107 == 0/0xFFFF), this spawn is purely visual/sound.
                        int any = b[0x14] > 2 || b[0x15] != 0xFF;
                        for (int c = 0; c < 6 && !any; ++c) if (GsU16(b, 0x110 + 2 * c) != 0xFFFFu) any = 1;
                        for (int c = 0; c < 4 && !any; ++c) { const uint16_t ch = GsU16(b, 0x100 + 2 * c); if (ch && ch != 0xFFFFu) any = 1; }
                        evHit[e] = any ? 1 : 0;
                    }
                }
            }
        }
        int nhb = 0;
        if (GsRd64(o + 0x40, &h) && h && GsCopy(fc, o + 0x48, 4)) {
            const int cnt = fc[1] > 64 ? 64 : (int)fc[1];
            for (int i = 0; i < cnt; ++i) {
                uint64_t q = 0;
                if (GsRd64(h + 8ull * (uint64_t)(fc[0] + i), &q) && GsCopy(hbBuf + (size_t)nhb * 192u, q, 192))
                    ++nhb;
            }
        }
        kOf[out->n] = (uint16_t)k;
        GsActInfo* const ai = &out->acts[out->n++];
        GsSummarizeAct(ai, id, nxt, sk, GsU16(row, 0x20), hbBuf, nhb, evId, evFr, evHit, 16);
        if (nhb != fc[1]) ai->untimedUnknown = 1;  // a hitbox could not be read
    }
    // the follow-up lists: pointer array o+0x50, first o+0x58, count o+0x5A, records of 0x80 bytes
    for (int i = 0; i < out->n; ++i) {
        const uint64_t o = A + (uint64_t)kOf[i] * stride;
        uint64_t base = 0, rk = 0; uint16_t fc[2] = {0, 0}; uint8_t row[0x150], rec[0x80];
        GsActInfo* const ai = &out->acts[i];
        if (!GsCopy(fc, o + 0x58, 4) || (fc[1] && (!GsRd64(o + 0x50, &base) || !base || fc[1] > 1024)) || !GsRd64(o + 0x20, &rk) || !GsCopy(row, rk, sizeof row)) {
            ai->untimedUnknown = 1;
            continue;
        }
        for (int j = 0; j < fc[1]; ++j) {
            uint64_t q = 0;
            if (GsRd64(base + 8ull * (uint64_t)(fc[0] + j), &q) && GsCopy(rec, q, sizeof rec)) GsTakeFollow(out, ai, rec, row);
            else ai->untimedUnknown = 1;
        }
    }
    if (out->n > 0) {
        out->descPtr = X;
        memcpy(out->check, check, sizeof check);
        Log("GUARDIAN SPIRIT: loaded action file %llX (%d actions)", (unsigned long long)X, out->n);
        return 1;
    }
    return 0;
}

// Live hitboxes of `actor` in the game's collider pool: object +0 shape (category mask +0x10: 0x3FFFC0 = bodies that get hit), +8 owner,
// +0xB0 attack data. A body can carry data at +0xB0 too, so the shape decides. Things sent out belong to themselves and fly on.
// Not readable = 1: then nothing is cut short. Only called past the last hit of the data.
static __attribute__((noinline)) int GsOpenColliders(uint64_t actor) {
    uint64_t pool = 0;
    const uint32_t rva = Grva(0x45C6F38);
    if (!actor || !rva || !GrRd64(rva, &pool) || !pool) return 1;
    int open = 0;
    __try {
        for (int i = 0; i < 0xFA0; ++i) {
            const uint64_t obj = *(const volatile uint64_t*)(uintptr_t)(pool + 0x20 + (uint64_t)i * 8u);
            if (!obj || *(const volatile uint64_t*)(uintptr_t)(obj + 8) != actor) continue;
            if (!*(const volatile uint64_t*)(uintptr_t)(obj + 0xB0)) continue;
            const uint64_t shape = *(const volatile uint64_t*)(uintptr_t)obj;
            if (shape > 0x10000ull && (*(const volatile uint32_t*)(uintptr_t)(shape + 0x10) & 0x3FFFC0u)) continue;
            ++open;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }
    return open;
}

static int GsActorTeam(uint64_t actor) {
    uint64_t c = 0; int32_t t = -1;
    if (GsRd64(actor + 0xB0, &c) && c > 0x10000ull && GsCopy(&t, c + 0x10, 4)) return t;
    return -1;
}

static void GsSnapshotFriendly(uint64_t me) {
    uint64_t all[512];
    const int n = Actors(all, 512), team = GsActorTeam(me);
    int k = 0;
    g_gs_wasFriendlyN = -1;
    if (n <= 0 || team < 0) return;
    for (int i = 0; i < n; ++i)
        if (all[i] && all[i] != me && GsActorTeam(all[i]) == team) { if (k == 64) return; g_gs_wasFriendly[k++] = all[i]; }
    g_gs_wasFriendlyN = k;
}

static uint64_t GsFindNewSpiritActor(uint64_t me) {
    if (g_gs_wasFriendlyN < 0) return 0;
    uint64_t all[512];
    const int n = Actors(all, 512), team = GsActorTeam(me);
    if (n <= 0 || team < 0) return 0;
    for (int i = 0; i < n; ++i) {
        const uint64_t a = all[i];
        if (!a || a == me || GsActorTeam(a) != team) continue;
        int existed = 0;
        for (int j = 0; j < g_gs_wasFriendlyN; ++j) if (g_gs_wasFriendly[j] == a) { existed = 1; break; }
        if (!existed) return a;
    }
    return 0;
}

// ComputeMotionSpeed callback registered with N3CombatApi::speed_add. Runs on any game thread, must be ultra-fast.
static int GsSpeedCb(void* ctx, uint64_t actor, int isPlayer) {
    (void)ctx;
    if (!g_gs_speedGate || !MtModOn()) return 100;
    if (isPlayer) return (int)g_gs_playerPct;
    if (actor && actor == g_gs_spiritActor) return (int)g_gs_spiritPct;
    return 100;
}

static void GsEnsureCombatHook(const char* owner) {
    if (g_gs_combatHandle != 0) return;
    const N3CombatApi* cb = (const N3CombatApi*)MtSvc(N3_COMBAT_SVC, 1);
    if (!cb || !cb->hooks_want || !cb->speed_add) return;
    const uint32_t caps = cb->hooks_want(N3CB_CAP_SPEED, owner);
    if (caps & N3CB_CAP_PENDING) return;  // game still unpacking, try next tick
    if (!(caps & N3CB_CAP_SPEED)) {
        g_gs_combatHandle = -1;
        InterlockedExchange(&g_gs_combatState, -1);
        Log("GUARDIAN SPIRIT: Combat tool has no ComputeMotionSpeed hook on this game version (speed sliders off)");
        return;
    }
    const int h = cb->speed_add(30, GsSpeedCb, 0, &g_gs_speedGate, owner);
    g_gs_combatHandle = h > 0 ? h : -1;
    InterlockedExchange(&g_gs_combatState, h > 0 ? 1 : -1);
    Log("GUARDIAN SPIRIT: Combat speed hook %s (handle %d)", h > 0 ? "ready" : "refused", h);
}

static void GsClearCast(void) {
    g_gs_castWord = 0;
    g_gs_castAct = 0;
    g_gs_castPrevHit = 0;
    g_gs_castEnded = 0;
    g_gs_castSpedLogged = 0;
    g_gs_castFrame = 0.f;
    InterlockedExchange(&g_gs_playerPct, 100);
}

static void GsDropSpirit(void) {
    g_gs_spiritActor = 0;
    InterlockedExchange(&g_gs_spiritPct, 100);
}

// Everything back to the game: mod off, all at the default, no player, another player.
static void GsReset(void) {
    InterlockedExchange(&g_gs_speedGate, 0);
    GsClearCast();
    GsDropSpirit();
    g_gs_wasFriendlyN = -1;
    g_gs_plFile.descPtr = g_gs_spFile.descPtr = 0;
    g_gs_stuckSinceMs = 0;
}

static int GsStillThere(uint64_t a) {
    uint64_t all[512];
    const int n = Actors(all, 512);
    for (int i = 0; i < n; ++i) if (all[i] == a) return 1;
    return 0;
}

static void GsTickSummonedSpirit(uint64_t me, const GsCfg* cfg, DWORD now) {
    if (!cfg->includeSummon || now - g_gs_castStartMs > 8000) { if (g_gs_spiritActor) GsDropSpirit(); return; }
    uint64_t sp = g_gs_spiritActor;
    if (!sp && g_gs_wasFriendlyN >= 0 && !g_gs_wasOther && now - g_gs_castStartMs <= 2000) {
        sp = GsFindNewSpiritActor(me);
        if (sp) {
            Log("GUARDIAN SPIRIT: the called spirit is %llX", (unsigned long long)sp);
            g_gs_spiritActor = sp;
        }
    }
    if (!sp) return;
    const uint64_t ctrl = GsStillThere(sp) && GsActorTeam(sp) == GsActorTeam(me) ? ActorCtrl((uintptr_t)sp) : 0;
    uint64_t P = 0; uint32_t actId = 0;
    if (!ctrl || !GsRd64(ctrl + g_gs_offs.act, &P) || !P || !GsRd32(P, &actId)) { GsDropSpirit(); g_gs_wasFriendlyN = -1; return; }
    int spPct = cfg->overallSpeed;
    if (GsLoadFile(P, &g_gs_spFile)) {
        const float fr = GsReadHitFrame(sp, ctrl);
        const GsActInfo* a = GsFindAct(&g_gs_spFile, (uint16_t)actId);
        const int open = a && fr >= (float)GsActLastFrame(a) ? GsOpenColliders(sp) : 0;
        const GsEval ev = GsEvalAction(&g_gs_spFile, (uint16_t)actId, fr, open, 0, 0);
        spPct = GsSpeedPct(cfg, &ev);
    }
    InterlockedExchange(&g_gs_spiritPct, spPct);
}

static void GsTick(uint64_t me, DWORD now, const char* owner) {
    const GsCfg cfg = GsCfgNow();
    if (me != g_gs_me) { GsReset(); g_gs_me = me; }
    if (!GsAnyActive(&cfg) || g_gs_offsState != 1 || !me) {
        if (g_gs_speedGate) GsReset();
        if (me && g_gs_offsState == 1) {
            const uint64_t ctrl = ActorCtrl((uintptr_t)me);
            uint64_t P = 0, row = 0; uint32_t word = 0xFFFFFFFFu;
            const int inGs = ctrl && GsRd64(ctrl + g_gs_offs.act, &P) && P &&
                             GsRd64(P + g_gs_offs.row, &row) && row &&
                             GsRd32(row + g_gs_offs.skill, &word) && GsIsSpiritWord(word);
            GsWatchdogTick(ctrl, now, inGs);
        }
        return;
    }
    GsEnsureCombatHook(owner);
    InterlockedExchange(&g_gs_speedGate, 1);

    const uint64_t ctrl = ActorCtrl((uintptr_t)me);
    uint64_t P = 0, row = 0; uint32_t actId = 0, word = 0xFFFFFFFFu;
    if (!ctrl || !GsRd64(ctrl + g_gs_offs.act, &P) || !P || !GsRd32(P, &actId) ||
        !GsRd64(P + g_gs_offs.row, &row) || !row || !GsRd32(row + g_gs_offs.skill, &word) ||
        !GsIsSpiritWord(word)) {
        if (word <= 0xFFFFu) g_gs_wasOther = 1;  // another skill: what comes now may be its yokai
        GsClearCast();
        GsTickSummonedSpirit(me, &cfg, now);
        GsWatchdogTick(ctrl, now, 0);
        return;
    }
    g_gs_stuckSinceMs = 0;
    const int have = GsLoadFile(P, &g_gs_plFile);
    const float fr = GsReadHitFrame(me, ctrl);

    // A new use: another attack, or the same one from its start again (an action nothing leads to, or the same action begun anew)
    const int again = word == g_gs_castWord && have && actId != g_gs_castAct && !GsLeadsTo(&g_gs_plFile, (uint16_t)g_gs_castAct, (uint16_t)actId);
    const int restart = word == g_gs_castWord && have && actId == g_gs_castAct && fr + 5.f < g_gs_castFrame &&
                        !GsLeadsTo(&g_gs_plFile, (uint16_t)actId, (uint16_t)actId);
    if (word != g_gs_castWord || again || restart) {
        GsClearCast();
        GsDropSpirit();
        g_gs_castWord = word;
        g_gs_castAct = actId;
        g_gs_castStartMs = now;
        g_gs_wasOther = 0;
        GsSnapshotFriendly(me);
        const AoSkillName* sn = AoSkill(word);
        InterlockedExchange(&g_gs_lastWord, (LONG)word);
        InterlockedExchange(&g_gs_lastDid, 0);
        snprintf(g_gs_lastSkill, sizeof g_gs_lastSkill, "%s", sn ? sn->name : "Guardian Spirit attack");
    } else if (actId != g_gs_castAct) {
        if (have && GsActHasAnyHit(GsFindAct(&g_gs_plFile, (uint16_t)g_gs_castAct))) g_gs_castPrevHit = 1;
        g_gs_castAct = actId;
    }
    g_gs_castFrame = fr;

    if (!have) {
        InterlockedExchange(&g_gs_playerPct, cfg.overallSpeed);
        GsTickSummonedSpirit(me, &cfg, now);
        return;
    }
    const int lf = GsActLastFrame(GsFindAct(&g_gs_plFile, (uint16_t)actId));
    const int open = lf <= 0 || fr >= (float)lf ? GsOpenColliders(me) : 0;  // the pool is only looked through past the last hit
    const GsEval ev = GsEvalAction(&g_gs_plFile, (uint16_t)actId, fr, lf <= 0 && !g_gs_castPrevHit ? 0 : open, cfg.includeSummon, g_gs_castPrevHit);
    const int pct = GsSpeedPct(&cfg, &ev);
    InterlockedExchange(&g_gs_playerPct, pct);

    if (ev.state == GS_ST_PAST_HIT) {
        if (cfg.afterMode == GS_AFTER_END && ev.canEnd && !g_gs_castEnded && GrFn(0x66C4A8)) {
            g_gs_castEnded = 1;
            InterlockedExchange(&g_gs_lastDid, 2);
            __try { DrForceNative(ctrl, ev.exitAct); }
            __except (EXCEPTION_EXECUTE_HANDLER) { Log("GUARDIAN SPIRIT: the game's action change failed (%u)", (unsigned)ev.exitAct); }
            Log("GUARDIAN SPIRIT: %s, action %u frame %.0f: last hit over at %d, ended", g_gs_lastSkill, actId, fr, ev.lastFrame);
        } else if (cfg.afterMode == GS_AFTER_SPEED && !g_gs_castSpedLogged) {
            g_gs_castSpedLogged = 1;
            InterlockedExchange(&g_gs_lastDid, 1);
            Log("GUARDIAN SPIRIT: %s, action %u frame %.0f: last hit over at %d, now %d%%", g_gs_lastSkill, actId, fr, ev.lastFrame, pct);
        }
    }
    GsTickSummonedSpirit(me, &cfg, now);
}

#endif  // N3_GS_GAME_H
