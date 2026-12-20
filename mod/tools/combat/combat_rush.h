// combat_rush.h - Boss Rush modifiers, game glue (moved here from training/rush_speed_game.h; pure timer rush_speed.h, real level
// rush_reallevel_calc.h, colours rush_kicolor_calc.h; config abi/combat_abi.h N3RushCfg). Included once by combat.c, after the hooks.
//   speed  : combat_speed.h asks CbRushSpeedFor(actor) for the rush bosses; 0 = off.
//   damage : combat_hits.h asks CbRushHitPcts / CbRushVictim / CbRushActor: the player's hits on a rush boss x the arena level
//            compensation (never a cut), a rush boss's hits on the player x damage % (no stacking with the users' %).
//   health : a fresh rush boss fights at its OWN mission's level (the game's re-level sequence), else the arena compensation.
//   cancel : this tool's own decide-frame hook (combat_decide.h, moved from Enemy AI), set live while a rush runs and back to the users'
//            base after (decide_install: Enemy AI's [BossAI] AttackRecoveryPct, else 100 = stock). Works with Enemy AI off.
//   Ki bar : the boss Ki bar shows the speed event (combat_kibar.h paints it).
// The rush bosses: every boss on the native boss HUD (KbCollectHud) plus the users' target lists (Training: its boss slots).
// Boss Rush sends the config (mods_set) at the run start, per boss and every second; it lapses after N3RUSH_LEASE_MS without a refresh.
// CbRushTick (game thread, Core tick, 20 Hz) runs the event timer. Not live (no config, no live rush boss, loading) = stock. The event
// clock (N3RushClock) holds while the game is paused (Training's menu pause / F9 freeze via Fight Context "training.frozen", the game's
// own pause bytes, time scale 0).
#include "rush_reallevel_calc.h"
#include "../../common/arena_tsv.h"

// ---- the rush bosses (refreshed at 20 Hz on the game thread; the hooks read them without a lock) ----
#define CB_TG_MAX 16
typedef struct { uint64_t a, hp, K; uint32_t chr; uint64_t hc, hm; } CbTarget;
static CbTarget g_tg[CB_TG_MAX]; static volatile LONG g_ntg;
static void CbTargetsRefresh(void) {
    uint64_t act[CB_TG_MAX]; uint32_t chr[CB_TG_MAX]; int n = 0;
    {   uint64_t hud[4]; const int k = KbCollectHud(hud, 4, 0);
        for (int i = 0; i < k && n < CB_TG_MAX; ++i) { act[n] = hud[i]; chr[n] = 0; ++n; }
    }
    int o[N3CB_MAX]; const int nu = N3CbOrder(&g_cb, N3CB_KIND_TARGETS, 0, o, N3CB_MAX);
    for (int u = 0; u < nu && n < CB_TG_MAX; ++u) {
        const N3CbUser* us = &g_cb.u[o[u]]; uint64_t a2[CB_TG_MAX]; uint32_t c2[CB_TG_MAX]; int k = 0;
        memset(c2, 0, sizeof c2);
        __try { k = ((N3CbTargetsFn)us->fn)(us->ctx, a2, c2, CB_TG_MAX); } __except (EXCEPTION_EXECUTE_HANDLER) { k = 0; }
        for (int i = 0; i < k && i < CB_TG_MAX && n < CB_TG_MAX; ++i) {
            int dup = -1; for (int j = 0; j < n; ++j) if (act[j] == a2[i]) dup = j;
            if (dup >= 0) { if (!chr[dup]) chr[dup] = c2[i]; continue; }
            if (a2[i]) { act[n] = a2[i]; chr[n] = c2[i]; ++n; }
        }
    }
    CbTarget t[CB_TG_MAX]; int m = 0;
    const uint64_t me = PlayerChar();
    for (int i = 0; i < n; ++i) {
        uint64_t st = 0, hc = 0, hm = 0;
        if (!act[i] || act[i] == me || !Rd64(act[i] + 0x3A0, &st) || !st || !ActorHp(act[i], &hc, &hm) || !hm) continue;
        t[m].a = act[i]; t[m].hp = st + 0x38; t[m].K = st + 0x98; t[m].hc = hc; t[m].hm = hm;
        t[m].chr = chr[i] ? chr[i] : NativeSlotActorChr(act[i]); ++m;
    }
    for (int i = 0; i < m; ++i) g_tg[i] = t[i];
    InterlockedExchange(&g_ntg, m);
}

// ---- the config and the live values ----
static SRWLOCK g_rush_lock = SRWLOCK_INIT;
static N3RushCfg g_rush_in;
static char g_rush_owner[24];
static volatile LONG64 g_rush_lease;  // GetTickCount64 of the last accepted config (0 = off)
static volatile LONG g_rush_acq;       // the run holds a Core reference (Combat.rush) so the hooks stay live
static N3RushState g_rush_st;          // game thread only
static N3RushClock g_rush_clk;         // the event clock: stands still while the game is paused (game thread only)
static int g_rush_paused;              // last pause state (log once per change)
static int g_rush_rec_on;              // decide-frame pct set live by the rush (0 = the ini value; game thread)
static volatile LONG g_rush_live, g_rush_pct = 100, g_rush_kind, g_rush_toBoss = 100, g_rush_byBoss = 100, g_rush_logs;
// 2.0.16-test10: per boss, every rush-scaled hit: [0] player hits on the boss, [1] boss hits on the player
static volatile LONG64 g_rush_tally_raw[2], g_rush_tally_out[2]; static volatile LONG g_rush_tally_n[2];
static void CbRushTally(int who, int raw, int out) {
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
static int CbRushVictim(uint64_t hp) {
    if (!hp) return 0;
    const int n = (int)g_ntg; for (int i = 0; i < n; ++i) if (g_tg[i].hp == hp) return 1;
    return 0;
}
static int CbRushActor(uint64_t a) {
    if (!a) return 0;
    const int n = (int)g_ntg; for (int i = 0; i < n; ++i) if (g_tg[i].a == a) return 1;
    return 0;
}
static int CbRushHitPcts(int* toBoss, int* byBoss) {  // 2.0.16-test8: whenever a rush boss is live the rush owns its hits, even at 100 %
    if (!g_rush_live) return 0;
    *toBoss = (int)g_rush_toBoss; *byBoss = (int)g_rush_byBoss;
    return 1;
}
static int CbRushSpeedFor(uint64_t a) { return g_rush_live && CbRushActor(a) ? N3RushClampSpeed((int)g_rush_pct) : 0; }

static int CbModsSet(const char* owner, const N3RushCfg* c) {
    N3RushCfg k; int ok = 0;
    const char* who = owner && owner[0] ? owner : "?";
    memset(&k, 0, sizeof k);
    if (c) { __try { if (c->size >= (int)sizeof k) { memcpy(&k, c, sizeof k); ok = 1; } } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } }
    const uint64_t now = GetTickCount64();
    AcquireSRWLockExclusive(&g_rush_lock);
    const int may = N3CbOwnerMay(g_rush_owner, (uint64_t)g_rush_lease, now, who);
    ReleaseSRWLockExclusive(&g_rush_lock);
    if (!may) {
        static volatile LONG n; if (InterlockedIncrement(&n) <= 20) Log("BOSS RUSH modifiers from %s refused: %s holds a live run", who, g_rush_owner);
        return 0;
    }
    if (!ok || !N3RushSanitize(&k)) {
        if (InterlockedExchange64(&g_rush_lease, 0)) Log("BOSS RUSH modifiers: off (%s, %s)", who, !c ? "run ended" : !ok ? "bad config size" : k.on ? "bad config" : "run ended");
        return 0;
    }
    if (!InterlockedExchange(&g_rush_acq, 1) && NIOH3_CORE_HAS_V4(g_core) && g_core->svc_acquire) g_core->svc_acquire(N3_COMBAT_SVC, "Combat.rush");  // the run keeps the hooks live
    AcquireSRWLockExclusive(&g_rush_lock);
    const int changed = memcmp(&g_rush_in, &k, sizeof k) != 0 || strcmp(g_rush_owner, who);
    g_rush_in = k;
    snprintf(g_rush_owner, sizeof g_rush_owner, "%s", who);
    ReleaseSRWLockExclusive(&g_rush_lock);
    InterlockedExchange64(&g_rush_lease, (LONG64)now);
    if (changed) RushTallyLog("next boss's modifiers");  // between bosses the modifiers stay live (test8: no 'stock' line), the new config marks the boss change
    if (changed) Log("BOSS RUSH modifiers (%s): base %d %%, chance %d %% (+%d %% under %d %% HP), weights fast %d @%d %% / slow %d @%d %% / overdrive %d @%d %% %d-%d ms / tempo %d %d %%>%d %%, health %d %%, boss damage %d %%, decide frame %d %% (cancel chance %d %%, cooldown %d ms)",
                     who, k.basePct, k.chancePct, k.enrageAddPct, k.enrageHpPct, k.fastW, k.fastPct, k.slowW, k.slowPct, k.odW, k.odPct, k.odMinMs, k.odMaxMs, k.tempoW, k.tempoSlowPct, k.tempoFastPct, k.hpPct, k.dmgPct, k.recoveryPct, k.cancelChancePct, k.cancelCdMs);
    return 1;
}
// Live state for the Boss Rush HUD: the boss speed % now and the event (N3R_*); 1 while the rush modifiers are live.
static int CbModsInfo(int* pct, int* kind) {
    const int live = g_rush_live != 0;
    if (pct) *pct = live ? (int)g_rush_pct : 100;
    if (kind) *kind = live ? (int)g_rush_kind : 0;
    return live;
}

// ---- move cancelling: this tool's own decide-frame hook (combat_decide.h; moved from Enemy AI, works with Enemy AI off) ----
static volatile LONG g_dc_base = 100, g_dc_pending;  // the users' AttackRecoveryPct (decide_install); a rush puts it back after
// 1 = the hook is in, or its five sites match this game version (it goes in when a run asks); 0 = the sites differ / code not checked yet
static int CbDecideState(void) {
    if (g_ea_state) return g_ea_state == 1;
    return g_cb_ready && EaSitesMatch();
}
// arm the decide-frame hook at stock (100 % = the game's own frame) once: at the first rush config, or when Boss Rush publishes
// ctx "rush.move_cancel" = 1 (armed early, never patched mid-fight when avoidable)
static void CbEaArm(const char* why) {
    static volatile LONG s_armed;
    if (!g_cb_ready || InterlockedExchange(&s_armed, 1)) return;
    Log("Boss Rush move cancelling: decide-frame hook %s (%s)", EaArmStock() ? "in (stock until a rush sets it)" : "not in (sites do not match this build, see AGGREA; stock)", why);
}
static int CbEaLive(int pct) { return EaSetLive(pct > 0 ? pct : (int)g_dc_base); }  // 0 = back to the users' base (AttackRecoveryPct, 100 = stock)
// API: a user's base % and scope (Enemy AI's [BossAI] AttackRecoveryPct / AttackCooldownScope). Before the game code is ready: kept.
static int CbDecideInstall(int pct, int scopeAll, const char* owner) {
    InterlockedExchange(&g_dc_scope, scopeAll ? 1 : 0);
    InterlockedExchange(&g_dc_base, EaClampPct(pct));
    Log("COMBAT decide frame: base %d %%, scope %s (%s)", (int)g_dc_base, scopeAll ? "all AI characters" : "bosses only", owner ? owner : "?");
    if (!g_cb_ready) { InterlockedExchange(&g_dc_pending, 1); return 0; }
    if (g_ea_state == 1 && !g_rush_rec_on) EaSetLive((int)g_dc_base);  // already in (armed for Boss Rush): the base goes live, no repatch
    return g_ea_state == 1 ? 1 : EaInstall((int)g_dc_base);
}
static int CbDecideBosses(const char* owner, const N3CbBoss* l, int n) { return DcPublish(owner, l, n); }
static long CbDecideStateRaw(void) { return g_ea_state; }

// ---- boss health: base-game max HP (home) and the boss's own level ----
// Home HP: [BossHomeHp] '<chr>_j<journey>' in Nioh3Combat_learned.ini (this tool's folder), else the one measured seed (Yamagata,
// journey 1: 13515, log 19:52:09 / 21:15:10). A tool never reads a mod's files (audit #26): what Training learned before
// (Mods\Training\Nioh3Training_learned.ini, or the game-folder copy) is copied into the tool's own file once ([Combat] LearnedMigrated).
static const struct { uint32_t chr; int jr; uint64_t hp; } kRushHomeSeed[] = {{307259, 1, 13515}};
static void CbLearnedMigrate(const char* own) {
    static volatile LONG once;
    if (InterlockedExchange(&once, 1)) return;
    if (GetPrivateProfileIntA("Combat", "LearnedMigrated", 0, own) == 1) return;
    char root[MAX_PATH], old[MAX_PATH]; DWORD n = GetModuleFileNameA(0, root, sizeof root);
    if (n && n < sizeof root) {
        { char* sl = strrchr(root, '\\'); if (sl) *sl = 0; }
        snprintf(old, sizeof old, "%s\\Mods\\Training\\Nioh3Training_learned.ini", root);
        if (GetFileAttributesA(old) == INVALID_FILE_ATTRIBUTES) snprintf(old, sizeof old, "%s\\Nioh3Training_learned.ini", root);
        static char sec[32768];
        const DWORD len = GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES ? GetPrivateProfileSectionA("BossHomeHp", sec, sizeof sec, old) : 0;
        int copied = 0;
        for (const char* e = sec; len && *e; e += strlen(e) + 1) {
            const char* eq = strchr(e, '=');
            if (!eq || eq == e || (size_t)(eq - e) >= 64) continue;
            char k[64], v[64]; memcpy(k, e, (size_t)(eq - e)); k[eq - e] = 0;
            GetPrivateProfileStringA("BossHomeHp", k, "", v, sizeof v, own);
            if (v[0]) continue;  // the tool's own value wins
            WritePrivateProfileStringA("BossHomeHp", k, eq + 1, own); ++copied;
        }
        if (copied) Log("COMBAT learned: %d [BossHomeHp] values copied once from %s", copied, old);
    }
    WritePrivateProfileStringA("Combat", "LearnedMigrated", "1", own);
}
static void CbLearnedPath(char out[MAX_PATH]) {
    snprintf(out, MAX_PATH, "%s\\Nioh3Combat_learned.ini", g_dir);
    CbLearnedMigrate(out);
}
static uint64_t RushHomeHp(uint32_t chr, int jr) {
    char fp[MAX_PATH], key[32], v[32]; snprintf(key, sizeof key, "%u_j%d", chr, jr);
    CbLearnedPath(fp); v[0] = 0;
    GetPrivateProfileStringA("BossHomeHp", key, "", v, sizeof v, fp);
    if (v[0]) return strtoull(v, 0, 10);
    for (size_t i = 0; i < sizeof kRushHomeSeed / sizeof kRushHomeSeed[0]; ++i) if (kRushHomeSeed[i].chr == chr && kRushHomeSeed[i].jr == jr) return kRushHomeSeed[i].hp;
    return 0;
}
// the boss catalogue rows: the tool's own Nioh3Combat_bosses.tsv (Mods\Tools\Combat, staged from the same generated source as
// Training's Nioh3Training_arenas.tsv; read with the shared parser common/arena_tsv.h). A tool never reads a mod's files (audit #26).
typedef struct { uint32_t mission, chr; uint8_t world; float b[3]; char id[16]; } CbRow;
static CbRow* g_rows; static int g_nrows, g_rows_tried;
static void CbRowsLoad(void) {
    if (g_rows_tried) return;
    g_rows_tried = 1;
    char fp[MAX_PATH]; snprintf(fp, sizeof fp, "%s\\Nioh3Combat_bosses.tsv", g_dir);
    FILE* f = fopen(fp, "rb");
    if (!f) { Log("BOSS RUSH boss catalogue: Nioh3Combat_bosses.tsv not found next to the tool: no own level / base-game HP, health %% applies as compensation only when learned"); return; }
    static CbRow rows[2048]; char line[2048]; N3ArenaTsvRow r;
    while (fgets(line, sizeof line, f) && g_nrows < 2048) {
        if (!N3ArenaTsvParse(line, &r) || !r.chr || !r.kind || !strcmp(r.kind, "summon")) continue;
        CbRow* o = &rows[g_nrows++];
        o->mission = r.mission; o->chr = r.chr; o->world = r.world; o->b[0] = r.b[0]; o->b[1] = r.b[1]; o->b[2] = r.b[2];
        snprintf(o->id, sizeof o->id, "%s", r.id ? r.id : "");
    }
    fclose(f);
    g_rows = rows;
    Log("BOSS RUSH boss catalogue: %d rows from %s", g_nrows, fp);
}
static const CbRow* FindRowChr(uint32_t chr) {  // the boss's own mission row first, else its S<chr> row
    CbRowsLoad();
    const CbRow* s = 0;
    for (int i = 0; chr && i < g_nrows; ++i) if (g_rows[i].chr == chr) { if (g_rows[i].id[0] != 'S') return &g_rows[i]; if (!s) s = &g_rows[i]; }
    return s;
}
static void RushHomeLearnTick(void) {  // outside a rush: a boss in its own mission, first seen at full HP = its base-game max HP
    static uint64_t s_act;
    const int n = (int)g_ntg;
    if (!n) { s_act = 0; return; }
    for (int i = 0; i < n; ++i) {
        const CbTarget* t = &g_tg[i];
        if (!t->hm || !t->chr || t->a == s_act) continue;
        const CbRow* r = FindRowChr(t->chr);
        if (!N3RushHomeLearnOk(0, r ? r->world : 0, CurWorld(), t->hc, t->hm)) continue;
        s_act = t->a;
        uint32_t mis = 0, mode = 0; uint8_t jr = 0; if (!MsRead(&mis, &jr, &mode)) return;
        const uint64_t was = RushHomeHp(t->chr, jr);
        if (was == t->hm) return;
        char fp[MAX_PATH], key[32], v[32]; CbLearnedPath(fp); snprintf(key, sizeof key, "%u_j%u", t->chr, (unsigned)jr);
        snprintf(v, sizeof v, "%llu", (unsigned long long)t->hm); WritePrivateProfileStringA("BossHomeHp", key, v, fp);
        Log("BOSS HOME HP learned: chr %u journey %u max HP %llu in its own mission (%s, world 0x%02X; was %llu): Boss Rush uses it as the base-game HP",
            t->chr, (unsigned)jr, (unsigned long long)t->hm, r ? r->id : "?", CurWorld(), (unsigned long long)was);
        return;
    }
}
// ---- Boss Rush real level (user 2026-12-19 'find a real hp fix ... not recalculation'): the boss fights at its OWN mission's level ----
// RE 2026-12-19 on the DLC2 30002 dump (every pattern unique on 30002 and day1, tests/rush_reallevel_patterns_test.py): an enemy's level is
// one field, u32 [status+0x34]; HP (HpFromLevel 0x684298 = LevelCurve 0x31428C(level, rec+0x18) + rec+0x14, x a level-free factor), Ki,
// attack and defence all derive from it. CreateDynamic leaves the spawn request's level at 0, so the spawn queue takes the CURRENT
// mission's level by position. On a fresh rush boss the game's own re-level sequence (0xA9FFC3: [st+0x34] = level, StatusCtx ctor 0x6F8930,
// StatusRecompute 0x258568, ctx dtor 0x6F887C, HP fill 0x6F85E0, Ki fill 0x6F81D0, Ki regen 0x2575EC) runs with the boss's own mission
// level (MissionLevel 0x72CB08(missionId, rec+0x15C, pos)). rush_reallevel_calc.h decides; anything missing, faulting, not reading back
// or off the curve: the arena level is put back and the compensation runs.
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
    if (g_rl.wok) { InterlockedOr(&g_cb_caps, N3CB_CAP_RELEVEL);
        Log("BOSS RUSH real level: StatusRecompute +%llX, HP fill +%llX, Ki fill +%llX, Ki regen +%llX (by pattern)", (unsigned long long)(g_rl.recomp - B),
            (unsigned long long)(g_rl.hp - B), (unsigned long long)(g_rl.ki - B), (unsigned long long)(g_rl.kiRegen - B)); }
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
// the game's re-level, step for step as at 0xA9FFD4. 1 = ran, 0 = faulted.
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
static int RlRead(uint64_t a, RlStat* o) {  // [st+0x34] level, [st+0x50] max HP, [st+0x58] HP, [st+0xB0] max Ki
    memset(o, 0, sizeof *o);
    return Rd64(a + 0x3A0, &o->st) && o->st && N3DlRd(&o->lvl, o->st + 0x34, 4) && Rd64(o->st + 0x50, &o->mx) && Rd64(o->st + 0x58, &o->cur) &&
           N3DlRd(&o->ki, o->st + 0xB0, 4);
}
static int RushCurveVerified(void) {  // -1 never checked, 0 missed, 1 matched (this tool's file; Training's old value copied in once)
    char fp[MAX_PATH]; CbLearnedPath(fp);
    return (int)GetPrivateProfileIntA("BossHomeHp", "CurveVerified", -1, fp);
}
static void RushCurveVerifiedSet(int v) {
    char fp[MAX_PATH]; CbLearnedPath(fp);
    WritePrivateProfileStringA("BossHomeHp", "CurveVerified", v ? "1" : "0", fp);
}
// the predicted base-game max HP for the compensation (0 = none); levels and curve values out for the plan and the log
static uint64_t RushCurveBase(uint64_t a, uint32_t chr, uint64_t spawn, int* arenaL, int* ownL, uint64_t* cA, uint64_t* cO, char* why, int nwhy) {
    uint64_t st = 0; uint32_t cur = 0;
    *arenaL = *ownL = 0; *cA = *cO = 0; why[0] = 0;
    if (!Rd64(a + 0x3A0, &st) || !st || !N3DlRd(&cur, st + 0x34, 4)) { snprintf(why, nwhy, "status unreadable"); return 0; }
    *arenaL = (int)cur;
    const CbRow* r = FindRowChr(chr);
    if (!r || !r->mission) { snprintf(why, nwhy, "no own mission row for chr %u", chr); return 0; }
    const uint32_t gd = Grva(0x45B9E30);  // DataMgr root; 0 = not found on this build: no record, no re-level
    const uint64_t rec = gd ? N3MissionRec(B + gd, r->mission) : 0;
    uint16_t typ = 0, jl[4] = {0, 0, 0, 0}; uint8_t key = 0;
    if (!rec || !N3DlRd(&typ, rec + 0x15A, 2) || !N3DlRd(&key, rec + 0x15C, 1) || !N3DlRd(jl, rec + 0x176, 8)) { snprintf(why, nwhy, "mission 0x%X record not found", r->mission); return 0; }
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
    const CbRow* r = FindRowChr(chr); float p[4] = {0, 0, 0, 0};
    *dist = -1.0f;
    if (!r || !N3DlRd(p, a + 0x110, 16)) return 0;
    const float dx = p[0] - r->b[0], dy = p[1] - r->b[1], dz = p[2] - r->b[2];
    *dist = sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f;
    return N3RlAtHome(CurWorld(), r->world, dx, dy, dz);
}
static struct { uint64_t act, spawn, home, base, realMax; uint32_t chr; int pct, comp, lvlFrom, lvlTo, real, checks, hitLogged, watchDone; DWORD at; const char* src; } g_rhp;
static void RushHpTick(const N3RushCfg* c, DWORD now) {  // rush live: each new boss -> its own level (else its base-game HP -> the compensation)
    const int nt = (int)g_ntg;
    for (int s = 0; s < nt; ++s) {
        const CbTarget* t = &g_tg[s];
        if (!t->hm || !t->chr) continue;
        const uint64_t a = t->a;
        if (a != g_rhp.act || t->chr != g_rhp.chr) {  // a new boss (test8: the next boss can reuse the actor address)
            if (t->hc != t->hm) continue;  // only a fresh boss
            uint32_t mis = 0, mode = 0; uint8_t jr = 0; const int msOk = MsRead(&mis, &jr, &mode);
            const uint64_t home = msOk ? RushHomeHp(t->chr, jr) : 0;
            uint64_t spawn = t->hm;
            int aL = 0, oL = 0; uint64_t cA = 0, cO = 0; char why[160];
            const uint64_t pred = RushCurveBase(a, t->chr, spawn, &aL, &oL, &cA, &cO, why, (int)sizeof why);
            float homeDist = -1.0f; const int atHome = RushAtHome(a, t->chr, &homeDist);
            int ver = RushCurveVerified();
            if (home && pred && aL != oL && !atHome) {  // the mapping check: prediction vs the HP learned in the boss's own mission
                const int ok = N3RushCurveMatches(pred, home);
                Log("BOSS RUSH level curve check: chr %u predicted %llu vs learned %llu in its own mission: %s", t->chr, (unsigned long long)pred,
                    (unsigned long long)home, ok ? "MATCH (within 10 %): CurveVerified=1, used for bosses with no learned HP" : "MISMATCH: CurveVerified=0, the prediction is not used");
                if (ok != ver) RushCurveVerifiedSet(ok);
                ver = ok;
            }
            uint64_t rlPred = 0, realMax = 0, backMax = spawn; float realKi = 0;
            int rl = N3RlPlan((uint32_t)aL, (uint32_t)oL, cA, cO, spawn, atHome, home, &rlPred);
            if (rl == N3RL_GO) rl = RushRealLevel((char)('A' + s), t->chr, a, (uint32_t)aL, (uint32_t)oL, rlPred, spawn, &realMax, &realKi, &backMax);
            else if (oL || atHome) Log("BOSS RUSH real level skipped: slot %c chr %u own record level %d, this arena %d (curve %llu / %llu, prediction %llu vs %llu here, learned home %llu, %.1f m from its own arena, world 0x%02X): %s",
                             'A' + s, t->chr, oL, aL, (unsigned long long)cO, (unsigned long long)cA, (unsigned long long)rlPred, (unsigned long long)spawn,
                             (unsigned long long)home, (double)homeDist, CurWorld() & 0xFF, N3RlWhyName(rl));
            memset(&g_rhp, 0, sizeof g_rhp);
            g_rhp.act = a; g_rhp.chr = t->chr; g_rhp.home = home; g_rhp.pct = c->hpPct; g_rhp.lvlFrom = aL; g_rhp.lvlTo = oL; g_rhp.at = now;
            if (rl == N3RL_GO) {  // real stats: nothing to compensate (the tier never cuts the player)
                g_rhp.real = 1; g_rhp.realMax = realMax; g_rhp.spawn = realMax; g_rhp.base = realMax; g_rhp.src = "real level";
                g_rhp.comp = N3RushArenaCompPct(realMax, realMax, c->hpPct);
                if (home) Log("BOSS RUSH real level vs learned: chr %u max HP %llu at level %d, learned %llu in its own mission: %s", t->chr,
                              (unsigned long long)realMax, oL, (unsigned long long)home, N3RlMatchesHome(realMax, home) ? "MATCH (within 10 %)" : "MISMATCH");
                Log("BOSS RUSH boss spawned: slot %c chr %u at its own level %d: max HP %llu, max Ki %.0f (journey %u), health %d %%, player damage x1.00",
                    'A' + s, t->chr, oL, (unsigned long long)realMax, (double)realKi, (unsigned)jr, c->hpPct);
                return;
            }
            spawn = backMax;  // the arena level (put back when a re-level was tried)
            const uint64_t base = atHome ? spawn : home ? home : ver == 1 ? pred : 0;  // at home: the game's stats are the home stats
            g_rhp.spawn = spawn; g_rhp.base = base; g_rhp.watchDone = 1;
            g_rhp.src = atHome ? "in its own arena" : home ? "learned in its own mission" : base ? "level curve (verified)" : pred ? "level curve NOT verified yet: unused" : "not known";
            g_rhp.comp = N3RushArenaCompPct(spawn, base, c->hpPct);
            Log("BOSS RUSH boss spawned: slot %c chr %u max HP %llu here (level %d), base-game %llu (%s%s%s, journey %u), health %d %% -> arena level compensation x%d.%02d%s",
                'A' + s, t->chr, (unsigned long long)spawn, aL, (unsigned long long)base, g_rhp.src, why[0] ? "; " : "", why, (unsigned)jr, c->hpPct,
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
// ---- the boss Ki bar colour (combat_kibar.h paints it). Boss Rush's own setting (kibar_tint), default on. ----
static volatile LONG g_cfg_rushki = 1;
static int CbKibarTint(const char* owner, int on) {
    if (on == 0 || on == 1) {
        const LONG was = InterlockedExchange(&g_cfg_rushki, on);
        if (was != on) Log("RUSHKI: boss Ki bar colours %s (%s)", on ? "ON" : "OFF", owner ? owner : "?");
    }
    return (int)g_cfg_rushki;
}
static int g_rk_last = -1, g_rk_hookTried;
static volatile LONG g_rk_logs;
static void RushKiTick(int rushLive, int kind, int tempoFast, int pct) {
    uint64_t pc = 0, pm = 0; int pok = 0, why = 0;
    if (g_cfg_rushki && rushLive) { const uint64_t me = PlayerChar(); pok = me && ActorHp(me, &pc, &pm); }
    const int vis = N3RkWant((int)g_cfg_rushki, rushLive, pok, pc, kind, tempoFast, &why);
    if (vis && !g_rk_hookTried) {
        g_rk_hookTried = 1;
        if (CbKibarInstall("Boss Rush Ki bar colours")) Log("RUSHKI: boss Ki bar colours on (orange faster, blue slower, crimson overdrive, violet tempo shift, steady)");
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
// The game is paused: Training's menu pause / F9 freeze (Fight Context), the game's own pause bytes, or time scale 0.
static int RushGamePaused(void) {
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_get && g_core->ctx_get("training.frozen", 0)) return 1;
    const uint8_t* gs = GameState();
    if (gs && (gs[3] | gs[4])) return 1;
    const float ts = DbgTimeScale();
    return ts >= 0.0f && ts < 0.01f;
}
static DWORD g_rush_t;
static void RushTick(int live) {
    const ULONGLONG real = GetTickCount64();
    const int paused = RushGamePaused();
    const ULONGLONG now = N3RushClockStep(&g_rush_clk, real, paused);  // event time (holds while paused)
    N3RushCfg c;
    AcquireSRWLockShared(&g_rush_lock); c = g_rush_in; ReleaseSRWLockShared(&g_rush_lock);
    const LONG64 lease = g_rush_lease;
    const int on = N3CbLeaseLive((uint64_t)lease, c.on, real);
    {   // move cancelling while the run is on (between bosses too; bosses only); want 0 = back to the users' base (AttackRecoveryPct)
        const int want = on && c.recoveryPct != 100 ? c.recoveryPct : 0;
        static int s_rec_warned;
        if (want) CbEaArm("a run asks for move cancelling");
        if (want != g_rush_rec_on && (CbEaLive(want) || !want)) g_rush_rec_on = want;
        // the lockout on top: each attack rolls cancelChancePct, then cancelCdMs of stock after a cancel (off = 100 / 0, also after the run)
        const int gc = want ? c.cancelChancePct : 100, gd = want ? c.cancelCdMs : 0;
        static int s_gc = 100, s_gd = 0;
        if ((gc != s_gc || gd != s_gd) && g_ea_state == 1 && EaSetGate(gc, gd)) { s_gc = gc; s_gd = gd; }
        else if (want && want != g_rush_rec_on && !s_rec_warned) {
            s_rec_warned = 1;
            Log("BOSS RUSH move cancelling %d %%: not applied (the decide-frame hook is not in: its sites do not match this build, see AGGREA)", want);
        }
    }
    if (!on || !live) {
        if (!on) RushHomeLearnTick();  // test11: base-game HP of a boss fought in its own mission
        g_rhp.act = 0;
        if (g_rush_live) {
            Log("BOSS RUSH modifiers: stock (%s)", !on ? "run over" : "no live boss");
            if (g_ea_state == 1) EaGateReport(!on ? "run over" : "fight over");  // cancel counts per boss for this fight, then cleared
            RushTallyLog(!on ? "run over" : "fight over");
        }
        if (!on && InterlockedExchange(&g_rush_acq, 0) && NIOH3_CORE_HAS_V4(g_core) && g_core->svc_release) g_core->svc_release(N3_COMBAT_SVC, "Combat.rush");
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
    { const int n = (int)g_ntg; for (int s = 0; s < n; ++s) if (g_tg[s].hm) { const int p = (int)(g_tg[s].hc * 100 / g_tg[s].hm); if (hp < 0 || p < hp) hp = p; } }
    const int was = g_rush_st.kind;
    const int pct = N3RushStep(&c, &g_rush_st, now, hp);
    const int shown = N3RushShownKind(&g_rush_st, now);  // ramp: the colour switches at the start of a ramp (in and out)
    InterlockedExchange(&g_rush_pct, pct); InterlockedExchange(&g_rush_kind, shown);
    RushKiTick(1, shown, now >= g_rush_st.tempoAt, pct);
    RushHpTick(&c, (DWORD)real);  // test11: real max HP (base-game x tier)
    InterlockedExchange(&g_rush_toBoss, g_rhp.act && g_rhp.comp > 100 ? g_rhp.comp : 100); InterlockedExchange(&g_rush_byBoss, c.dmgPct);  // user 02:24: the player's hits never cut
    if (!g_rush_live) { for (int w = 0; w < 2; ++w) { g_rush_tally_n[w] = 0; g_rush_tally_raw[w] = 0; g_rush_tally_out[w] = 0; }
        InterlockedExchange(&g_rush_live, 1); Log("BOSS RUSH modifiers: live (boss HP %d %%, %ld rush boss(es), owner %s)", hp, g_ntg, g_rush_owner);
        Log("BOSS RUSH player damage multiplier x%d.%02d (1.00 = untouched; above 1.00 only as arena level compensation, never a cut; Practice DamageDealtPct untouched); boss damage %d %% (%s)",
            (int)g_rush_toBoss / 100, (int)g_rush_toBoss % 100, c.dmgPct, c.dmgPct != 100 || g_cb_hp_state == 1 ? "hit hook on, player hits tallied every 30 s" : "no hit hook, nothing changes a hit");
    }
    if (!N3RushSpeedStock(&c)) CbSpdInstall("Boss Rush speed events");
    if ((c.dmgPct != 100 || g_rhp.comp > 100) && g_cb_hp_state != 1) CbHpInstall("Boss Rush damage / arena level compensation");
    static ULONGLONG s_tallyAt; if (!s_tallyAt || s_tallyAt > now + 30000) s_tallyAt = now + 30000;  // first tick / clock restarted
    if (now >= s_tallyAt) { s_tallyAt = now + 30000; RushTallyLog("last 30 s"); }  // test13: raw vs applied while the fight runs
    if (g_rush_st.kind != was && InterlockedIncrement(&g_rush_logs) <= 200)
        Log("BOSS RUSH speed: %s -> %s, boss speed %d %% now, target %d %%, ramp %d ms in / %d ms out inside a %llu ms phase (boss HP %d %%)", N3RushKindName(was),
            N3RushKindName(g_rush_st.kind), pct, g_rush_st.kind ? g_rush_st.target : N3RushScaled(&c, 100), g_rush_st.kind ? g_rush_st.rampMs : 0, g_rush_st.kind ? g_rush_st.rampMs : 0,
            g_rush_st.kind ? (unsigned long long)(g_rush_st.until - g_rush_st.start) : 0ull, hp);
}
// Core tick (every frame): 20 Hz work; loading = stock
static void CbRushTick(void) {
    if (!g_cb_ready) return;
    const DWORD now = GetTickCount();
    if (now - g_rush_t < 50) return;
    g_rush_t = now;
    {   // arm the decide frame early (at stock) when Boss Rush asks for it: its own switch [BossRush] MoveCancel, published as Fight
        // Context "rush.move_cancel" (1 = arm). Unset (Boss Rush not loaded) or 0 = not armed early; a run still arms it when it asks.
        static int s_armed, s_said0;
        if (!s_armed && NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_get) {
            const int64_t rmc = g_core->ctx_get("rush.move_cancel", -1);
            if (rmc == 1) { s_armed = 1; CbEaArm("Boss Rush move cancelling is on ([BossRush] MoveCancel = 1)"); }
            else if (rmc == 0 && !s_said0) { s_said0 = 1; Log("Boss Rush move cancelling: not armed early ([BossRush] MoveCancel = 0 or Boss Rush off); a run still arms it when it asks"); }
        }
    }
    const uint8_t* gs = GameState();
    if (gs && gs[2]) { InterlockedExchange(&g_ntg, 0); RushTick(0); return; }
    const int lease = g_rush_lease != 0;
    (void)lease;
    if (CbActive()) CbTargetsRefresh();  // also outside a run: the base-game HP is learned from a boss fought in its own mission
    else InterlockedExchange(&g_ntg, 0);
    RushTick(g_ntg > 0);
}
// this tool's fight targets for the decide frame's boss scope (boss HP bar rows + target providers, refreshed at 20 Hz while in use)
static int CbDcTarget(uint64_t a, N3CbBoss* o) {
    const int n = (int)g_ntg;
    for (int i = 0; i < n && i < CB_TG_MAX; ++i) if (g_tg[i].a == a) { o->chr = g_tg[i].chr; snprintf(o->name, sizeof o->name, "boss"); return 1; }
    return 0;
}
