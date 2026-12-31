// combat_rush.h - Boss Rush modifiers, game glue (moved here from training/rush_speed_game.h; pure timer rush_speed.h, real level
// rush_reallevel_calc.h, colours rush_kicolor_calc.h; config abi/combat_abi.h N3RushCfg). Included once by combat.c, after the hooks.
//   speed  : combat_speed.h asks CbRushSpeedFor(actor) for the rush bosses; 0 = off.
//   damage : combat_hits.h asks CbRushHitPcts / CbRushVictim / CbRushActor: the player's hits on a rush boss x the arena level
//            compensation (never a cut), a rush boss's hits on the player x damage % (no stacking with the users' %).
//   health : a fresh rush boss fights at its OWN mission's level (the game's re-level sequence), else the arena compensation.
//   cancel : this tool's own decide-frame hook (combat_decide.h, moved from Enemy AI), set live while a rush runs and back to the users'
//            base after (decide_install: Enemy AI's [BossAI] AttackRecoveryPct, else 100 = stock). Works with Enemy AI off.
//   Ki     : what a hit takes from a rush boss's Ki / the config's Ki % (CbRushKiAmt), and its Ki comes back that much faster (RushKiGive). The max is
//            the game's own, so nothing has to be put back after.
//   Ki bar : the boss Ki bar shows the speed event (combat_kibar.h paints it).
// The rush bosses: every boss on the native boss HUD (KbCollectHud) plus the users' target lists (Training: its boss slots).
// Boss Rush sends the config (mods_set) at the run start, per boss and every second; it lapses after N3RUSH_LEASE_MS without a refresh.
// CbRushTick (game thread, Core tick, 20 Hz) runs the rhythm (rush_beat.h: waves of pressure on the boss's attacks, else the timed phases). Not live (no config, no live rush boss, loading) = stock. The event
// clock (N3RushClock) holds while the game is paused (somebody holds the fight: the Frames tool's clock_state, the game's
// own pause bytes, time scale 0).
#include "rush_reallevel_calc.h"
#include "rush_beat.h"
#include "rush_mark.h"   // the gap and the cancels on the boss Ki bar
#include "rush_event.h"  // his speed in long events: this is what runs
#include "rush_press.h"    // he presses, and his red attacks may be feints
#include "combat_tune.h"   // its numbers from a file, while the fight runs
#include "rush_song.h"
#include "rush_bar.h"   // and the bar of a wave: which attack when, and the holes
#include "../../common/arena_tsv.h"
#include "../../common/fight_clock.h"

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
static N3RushBeat g_rush_bt;           // game thread only
// How hard the boss presses, 0 .. 1, smooth and a little ahead of his attacks (N3BeatPressure). 0 = no Boss Rush fight is live, between bosses, the player is
// dead, or the boss's Ki is broken. For the Ki bar's painter; any thread.
static volatile float g_rush_press;
static float CbRushPressure(void) { return g_rush_press; }
// 1 = slow time now: the boss is open and will not attack, the player's time for a combo. Set once it is certain, 0 again a little before he is let go.
static volatile LONG g_rush_slow;
static int CbRushSlowTime(void) { return (int)g_rush_slow; }
// How far this fight is, 0 .. 1: his lost health and the waves so far; 0 = no Boss Rush fight is live.
static volatile float g_rush_far;
static float CbRushProgress(void) { return g_rush_far; }
static N3RushClock g_rush_clk;         // the event clock: stands still while the game is paused (game thread only)
static int g_rush_paused;              // last pause state (log once per change)
static int g_rush_rec_on;              // decide-frame pct set live by the rush (0 = the ini value; game thread)
static volatile LONG g_rush_live, g_rush_pct = 100, g_rush_kind, g_rush_toBoss = 100, g_rush_byBoss = 100, g_rush_logs;
// 2.0.16-test10: per boss, every rush-scaled hit: [0] player hits on the boss, [1] boss hits on the player
static volatile LONG64 g_rush_tally_raw[2], g_rush_tally_out[2]; static volatile LONG g_rush_tally_n[2];
static volatile LONG g_rush_room, g_rush_roomHits[4];  // whose time it is: 0 his, 1 a hole, 2 the big opening, 3 a stagger or Ki break; the player's hits in it
static double RushMs(void);
// The player's hits while his gap runs do more (from Demon on), and a moment longer: a blow swung in the gap may land just after it.
#define RUSH_GAP_TAIL 80
static volatile LONG g_rush_gapOn, g_rush_inHits, g_rush_outHits, g_rush_inKi; static volatile double g_rush_gapEnd;
static int RushInGap(void) { return g_rush_gapOn || RushMs() < g_rush_gapEnd; }
static void CbRushTally(int who, int raw, int out) {
    if (!who) { InterlockedIncrement(&g_rush_roomHits[g_rush_room & 3]); InterlockedIncrement(RushInGap() ? &g_rush_inHits : &g_rush_outHits); }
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
    const int gap = RushInGap(); *toBoss = (int)g_rush_toBoss * (gap ? g_n3evK.reward : 100) / 100; *byBoss = (int)g_rush_byBoss;
    return 1;
}
// When his blows really land (N3BeatMoves): the first blow of the running attack on the player, told by the damage hook, learned at the next step.
static double RushMs(void) { static LARGE_INTEGER f; LARGE_INTEGER q; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&q); return (double)q.QuadPart * 1000.0 / (double)f.QuadPart; }
static N3BeatMoves g_rush_moves; static volatile LONG64 g_rush_lead, g_rush_struck;  // the boss the beat follows; ms of that blow, 0 = none
static N3BeatBar g_rush_bar; static DWORD g_rush_holdT;  // the wave's bar (rush_bar.h); its last look
#include "combat_rushhold.h"
static void CbRushStruck(uint64_t attacker) { if (attacker && (uint64_t)g_rush_lead == attacker) InterlockedCompareExchange64(&g_rush_struck, (LONG64)RushMs(), 0); }
static volatile LONG g_rush_guard;  // 1 = his Ki cannot be broken now (N3BeatGuard)
// ---- the boss's Ki (N3RushCfg.kiPct) ----
static volatile LONG g_rush_ki = 100; static volatile LONG g_rush_kiHits, g_rush_kiBreaks; static volatile LONG64 g_rush_kiRaw;
static float CbRushKiAmt(uint64_t K, float amt) {
    const int pct = (int)g_rush_ki, gap = RushInGap();
    if (!g_rush_live || (pct <= 100 && !gap) || !(amt > 0.0f) || !K) return amt;
    const int n = (int)g_ntg; int is = 0; for (int i = 0; i < n; ++i) is |= g_tg[i].K == K;
    if (!is) return amt;
    InterlockedIncrement(&g_rush_kiHits); InterlockedExchangeAdd64(&g_rush_kiRaw, (LONG64)amt);
    float out = amt * 100.0f / (float)(pct > 100 ? pct : 100); if (gap) { out *= g_n3evK.reward / 100.0f; InterlockedIncrement(&g_rush_inKi); }
    if (g_rush_guard) {  // his first attacks after a break and in the last stand: the hit takes Ki, but the last tenth stays
        __try { const float room = *(volatile float*)(K + 0x14) - 0.1f * *(volatile float*)(K + 0x18); if (*(volatile float*)(K + 0x18) > 0.0f && out > room) out = room > 0.0f ? room : 0.0f; } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    return out;
}
static struct { uint64_t K; float last; int broken; } g_rush_kiAt[CB_TG_MAX];
// 20 Hz, game thread: the Ki the boss got back by itself since the last look, once more by the % above 100. Never during a Ki break, never
// over the ceiling the hits left (max - [K+0x88], as the game's own KiSetCur).
static __attribute__((noinline)) void RushKiGive(int pct) {
    const int n = (int)g_ntg;
    for (int s = 0; s < n && s < CB_TG_MAX; ++s) {
        const uint64_t K = g_tg[s].K;
        __try {
            volatile float* cur = (volatile float*)(K + 0x14);
            const float v = *cur, mx = *(volatile float*)(K + 0x18), loss = *(volatile float*)(K + 0x88);
            const int broken = v <= 0.0f || *(volatile float*)(K + 0x74) > 0.0f;
            if (g_rush_kiAt[s].K != K) { g_rush_kiAt[s].K = K; g_rush_kiAt[s].last = v; g_rush_kiAt[s].broken = broken; continue; }
            if (broken && !g_rush_kiAt[s].broken) { const LONG k = InterlockedIncrement(&g_rush_kiBreaks); Log("BOSS RUSH Ki break %ld of this fight (slot %c, chr %u)", k, 'A' + s, g_tg[s].chr); }
            const float to = broken ? -1.0f : N3RushKiGive(g_rush_kiAt[s].last, v, mx, mx - loss, pct);
            if (to >= 0.0f && !g_rush_kiAt[s].broken) *cur = to;
            g_rush_kiAt[s].broken = broken; g_rush_kiAt[s].last = *cur;
        } __except (EXCEPTION_EXECUTE_HANDLER) { g_rush_kiAt[s].K = 0; }
    }
}
// The pause inside an attack (rush_event.h N3EV_GAP_MIDDLE): below 40 % only as long as that very attack runs. What comes after it, a stagger above all, starts at the event's speed at once.
static volatile LONG64 g_rush_midRow; static volatile LONG g_rush_midPct;   // the held attack's row, 0 = none; his speed in it
static uint64_t RushRowNow(uint64_t actor) { const uint64_t s = RushState(actor); uint64_t act = 0, row = 0; return s && Rd64(s + EA_OFF_ACT_MAIN, &act) && act && Rd64(act + 0x20, &row) ? row : 0; }
static int CbRushSpeedFor(uint64_t a) {
    if (!g_rush_live || !CbRushActor(a)) return 0;
    const LONG64 held = g_rush_midRow; if (held && a == (uint64_t)g_rush_lead && GetTickCount() - g_rush_holdT <= 300u && RushRowNow(a) == (uint64_t)held) return (int)g_rush_midPct;
    return g_rush_pct == N3BT_HELD_PCT ? N3BT_HELD_PCT : N3RushClampSpeed((int)g_rush_pct);
}

static int CbModsSet(const char* owner, const N3RushCfg* c) {
    N3RushCfg k; int ok = 0;
    const char* who = owner && owner[0] ? owner : "?";
    memset(&k, 0, sizeof k);
    if (c) { __try { if (c->size >= N3RUSH_CFG_MIN_SIZE) { memcpy(&k, c, c->size < (int)sizeof k ? (size_t)c->size : sizeof k); k.size = (int)sizeof k; ok = 1; } } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; } }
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
    if (changed) Log("BOSS RUSH modifiers (%s): base %d %%, chance %d %% (+%d %% under %d %% HP), weights fast %d @%d %% / slow %d @%d %% / overdrive %d @%d %% %d-%d ms / tempo %d %d %%>%d %%, health %d %%, boss damage %d %%, decide frame %d %% (cancel chance %d %%, cooldown %d ms), boss Ki %d %%",
                     who, k.basePct, k.chancePct, k.enrageAddPct, k.enrageHpPct, k.fastW, k.fastPct, k.slowW, k.slowPct, k.odW, k.odPct, k.odMinMs, k.odMaxMs, k.tempoW, k.tempoSlowPct, k.tempoFastPct, k.hpPct, k.dmgPct, k.recoveryPct, k.cancelChancePct, k.cancelCdMs, k.kiPct);
    return 1;
}
// Live state for the Boss Rush HUD: the boss speed % now and the event (N3R_*); 1 while the rush modifiers are live.
static int CbModsInfo(int* pct, int* kind) {
    const int live = g_rush_live != 0;
    if (pct) *pct = live ? g_rush_pct == N3BT_HELD_PCT ? 100 : (int)g_rush_pct : 100;
    if (kind) *kind = live ? (int)g_rush_kind : 0;
    return live;
}

// ---- move cancelling: this tool's own decide-frame hook (combat_decide.h; moved from Enemy AI, works with Enemy AI off) ----
static volatile LONG g_dc_base = 100, g_dc_pending;  // the users' AttackRecoveryPct (decide_install); a rush puts it back after
// 1 = the hook is in, or its five sites match this game version (it goes in when a run asks); 0 = the sites differ / code not checked yet
static int CbDecideState(void) {
    return g_cb_ready && EaUsable();
}
// arm the decide-frame hook at stock (100 % = the game's own frame) once: at the first rush config, or when Boss Rush publishes
// ctx N3CTX_RUSH_MOVE_CANCEL = 1 (armed early, never patched mid-fight when avoidable)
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
// journey 1: 13515, log 19:52:09 / 21:15:10). This tool learns these values itself.
static const struct { uint32_t chr; int jr; uint64_t hp; } kRushHomeSeed[] = {{307259, 1, 13515}};
static void CbLearnedPath(char out[MAX_PATH]) {
    snprintf(out, MAX_PATH, "%s\\Nioh3Combat_learned.ini", g_dir);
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
static volatile LONG g_rn_on;  // combat_level.h: a run gives its bosses their level
static void RushHomeLearnTick(void) {  // outside a rush: a boss in its own mission, first seen at full HP = its base-game max HP
    static uint64_t s_act;
    const int n = (int)g_ntg;
    if (g_rn_on) return;  // the health of a run's boss is not his base-game health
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
// ---- Boss Rush real level (a real HP fix, no recalculation): the boss fights at its OWN mission's level ----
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
static int RushCurveVerified(void) {  // -1 never checked, 0 missed, 1 matched (this tool's file)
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
                g_rhp.comp / 100, g_rhp.comp % 100, g_rhp.comp != 100 ? "" : " (none: the player's hits x1.00)");
            if (g_rhp.comp != 100) Log("BOSS RUSH arena level compensation: the boss takes x%d.%02d damage (effective HP %llu = base-game %llu x %d %%)",
                                      g_rhp.comp / 100, g_rhp.comp % 100, (unsigned long long)(spawn * 100 / (uint64_t)g_rhp.comp), (unsigned long long)(base ? base : spawn), c->hpPct);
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
static void RushKiTick(int rushLive, int kind, int pct) {  // an announced speed is not the bar's business: the pressure moves it
    uint64_t pc = 0, pm = 0; int pok = 0, why = 0;
    if (g_cfg_rushki && rushLive) { const uint64_t me = PlayerChar(); pok = me && ActorHp(me, &pc, &pm); }
    const int vis = N3RkWant((int)g_cfg_rushki, rushLive, pok, pc, kind, 0, &why);
    if (vis && !g_rk_hookTried) {
        g_rk_hookTried = 1;
        if (CbKibarInstall("Boss Rush Ki bar colours")) Log("RUSHKI: boss Ki bar colours on (orange faster, ice blue slower, red overdrive)");
    }
    const int paint = vis && KiTintReady() ? vis : N3RK_STOCK;
    InterlockedExchange(&g_rk_at, (LONG)(GetTickCount() | 1u));
    InterlockedExchange(&g_rk_vis, paint);  // only this: the announced speed packed on top made the bar clean whenever something was announced (24 Dec)
    InterlockedExchange(&g_rk_live, g_cfg_rushki && rushLive);  // test11: the rush owns the boss Ki bar colour (Training's GoldKiColors stand down)
    if (paint != g_rk_last) {
        if ((g_rk_last > 0 || paint) && InterlockedIncrement(&g_rk_logs) <= 400) {
            if (paint) Log("RUSHKI: boss Ki bar %s -> %s (event %s, boss speed %d %%)", N3RkName(g_rk_last > 0 ? g_rk_last : 0), N3RkName(paint), N3RushKindName(kind), pct);
            else Log("RUSHKI: boss Ki bar %s -> stock (%s)", N3RkName(g_rk_last), vis ? "hook not in" : N3RkWhyName(why));
        }
        g_rk_last = paint;
    }
}
// The game is paused: somebody holds the fight (the Frames tool's clock_state: a menu pause, the F9 freeze), the game's own pause bytes, or time scale 0.
static int RushGamePaused(void) {
    static const N3FramesApi* fr; static ULONGLONG next; static int said;
    if (!fr && GetTickCount64() >= next) { next = GetTickCount64() + 1000; fr = (const N3FramesApi*)N3SvcGet(g_core, N3_FRAMES_SVC, 1);
        if (!fr && !said) { said = 1; Log("RUSH: the Frames tool is missing or older (Mods\\Tools\\Frames, service 'frames'): a held fight is only seen by the game's own pause"); } }
    if (N3FightClock(fr) & N3FR_CLOCK_FROZEN) return 1;
    const uint8_t* gs = GameState();
    if (gs && (gs[3] | gs[4])) return 1;
    const float ts = DbgTimeScale();
    return ts >= 0.0f && ts < 0.01f;
}
static struct { double ms[4], all, idle, down; } g_rush_feel;  // this fight: ms slow (< 90 %) / normal / fast (> 120 %) / very fast (> 145 %), without an attack
static ULONGLONG g_rush_feelAt;
static void RushFeelTick(ULONGLONG now, int pct, const N3RushBeat* b, int out) {  // out = he is down or dying: no part of the fight's numbers
    const double dt = g_rush_feelAt && now > g_rush_feelAt ? (double)(now - g_rush_feelAt) : 0.0; g_rush_feelAt = now;
    if (out) { g_rush_feel.down += dt; return; }
    g_rush_feel.ms[pct < 90 ? 0 : pct <= 120 ? 1 : pct <= 145 ? 2 : 3] += dt; g_rush_feel.all += dt; if (!b->attacking) g_rush_feel.idle += dt;
}
static void RushFeelLog(const char* why) {
    const double a = g_rush_feel.all > 1 ? g_rush_feel.all : 1; const N3BeatStats* s = &g_rush_bt.st; const double l = s->all > 1 ? s->all / 100 : 1;
    const int n = s->attacks[0] + s->attacks[1] + s->attacks[2] + s->attacks[3];
    if (g_rush_feel.all > 1000) {
        Log("BOSS RUSH fight in numbers (%s): %.0f s (and %.0f s he was down); boss slow %.0f %%, normal %.0f %%, fast %.0f %%, very fast %.0f %% of it, no attack %.0f %%; attacks normal %d, fast %d, slow %d, overdrive %d; Ki hits %ld (raw %lld), Ki breaks %ld",
            why, a / 1000, g_rush_feel.down / 1000, 100 * g_rush_feel.ms[0] / a, 100 * g_rush_feel.ms[1] / a, 100 * g_rush_feel.ms[2] / a, 100 * g_rush_feel.ms[3] / a, 100 * g_rush_feel.idle / a,
            s->attacks[N3R_NONE], s->attacks[N3R_FAST], s->attacks[N3R_SLOW], s->attacks[N3R_OD], (long)g_rush_kiHits, (long long)g_rush_kiRaw, (long)g_rush_kiBreaks);
        Log("BOSS RUSH pressure (%s): calm %.0f %%, probing %.0f %%, building %.0f %%, rush %.0f %%, heavy %.0f %%, open %.0f %% of the time; %d waves; gap between attacks in a wave: usual %d ms, longest %d ms; openings: %d after a heavy attack, %d by a Ki break, %d by a stagger, free for %.0f ms on average (%.0f - %.0f); surprises %d of %d attacks; his pulse %d ms; kept back with no move of his own %.0f ms in all, in %d openings",
            why, s->lv[0] / l, s->lv[1] / l, s->lv[2] / l, s->lv[3] / l, s->lv[4] / l, s->lv[5] / l, s->waves, N3BeatGapMid(s), s->gapMax, s->open[N3BE_WAVE], s->open[N3BE_BREAK], s->open[N3BE_STAGGER],
            s->openN ? s->openSum / s->openN : 0.0, s->openMin, s->openMax, s->off, n, g_rush_bt.pulse, s->held, s->heldN);
    }
    memset(&g_rush_feel, 0, sizeof g_rush_feel); g_rush_feelAt = 0;
    InterlockedExchange(&g_rush_kiHits, 0); InterlockedExchange64(&g_rush_kiRaw, 0); InterlockedExchange(&g_rush_kiBreaks, 0);
}
// ---- the boss's own attack countdown: kept up while he is open, run out when he shall come ----
// int; 0 or less = the AI may attack; the game sets it to seconds after every attack (notes in enemyai/boss_ai_cd.h, 2757A8).
// brain = [[actor+0x3B0]+0x50]; the countdown's offset is read from the game's own update function (0xF9C on 2.02, 0xFB4 on 3.00.x).
// The pattern starts behind the 15 bytes Enemy AI may have hooked.
static uint32_t RushTimerOff(void) {
    static uint32_t s_off; static int s_tried;
    if (s_tried) return s_off;
    s_tried = 1;
    GrPat p; const uint8_t* hit = 0; const int n = GrParse("8B 81 ?? ?? 00 00 33 DB 48 8B F9 F3 0F 2C F1 85 C0 7F", &p) ? GrScan(&p, &hit) : -1;
    if (n == 1) memcpy(&s_off, hit + 2, 4);
    if (s_off < 0x800 || s_off > 0x2000 || (s_off & 3)) s_off = 0;
    if (s_off) Log("BOSS RUSH pressure: the boss's attack countdown is at +0x%X (by pattern)", s_off);
    else Log("BOSS RUSH pressure: the boss's attack countdown was not found (%d matches): his waits stay the game's own, only his speed and follow-ups change", n);
    return s_off;
}
static __attribute__((noinline)) void RushCountdown(int cd) {  // N3CD_*; FREE after HOLD runs it out too, so nobody is left waiting
    static int s_was, s_up[CB_TG_MAX]; static uint64_t s_ai[CB_TG_MAX];
    if (cd == N3CD_FREE && s_was != N3CD_HOLD) { s_was = cd; return; }
    const uint32_t off = RushTimerOff(); const int n = (int)g_ntg; int first = 0;
    while (first < n - 1 && !g_tg[first].hc) ++first;  // of two bosses only the one the beat follows is sent, the other keeps the game's own waits
    for (int s = 0; off && s < n && s < CB_TG_MAX; ++s) {
        uint64_t c = 0, ai = 0;
        if (!Rd64(g_tg[s].a + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) continue;
        __try {
            volatile int* t = (volatile int*)(ai + off); const int v = *t;
            if (cd == N3CD_HOLD) {
                if (s_ai[s] != ai || s_was != N3CD_HOLD) { s_ai[s] = ai; s_up[s] = v; }
                if (v > s_up[s] && v < 1000000) s_up[s] = v;                 // the highest the game itself had it
                if (s_up[s] < 600) s_up[s] = 600;
                if (v < s_up[s]) *t = s_up[s];
            } else if (v > 1 && v < 1000000 && ((cd == N3CD_DUE && s == first) || (s_was == N3CD_HOLD && s_ai[s] == ai))) *t = 1;
        } __except (EXCEPTION_EXECUTE_HANDLER) { s_ai[s] = 0; }
    }
    s_was = cd;
}
// Ki broken: the boss is down (as RushKiGive sees it)
static __attribute__((noinline)) int RushDown(uint64_t K) {
    if (!K) return 0;
    __try { return *(volatile float*)(K + 0x18) > 0.0f && (*(volatile float*)(K + 0x14) <= 0.0f || *(volatile float*)(K + 0x74) > 0.0f); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static DWORD g_rush_t;
static unsigned RushActId(uint64_t row) { uint16_t v = 0; return N3DlRd(&v, (row & 0xFFFFFFFFFFFFull) + 0x0C, 2) ? v : 0xFFFF; }
// The row as a name for this one action: the same attack twice in a row has the same row, only its frame starts again. So every second one gets a mark on top.
static uint64_t RushRow(const EaAct* x) {
    static uint64_t s_row, s_mark; static float s_frame; static int s_begun;  // its frame was seen near its start: not the one before's any more
    if (x->row != s_row) { s_row = x->row; s_begun = 0; s_frame = 0; }
    if (s_begun && x->attack && x->frame > 0 && x->frame < 15 && s_frame > 30) { s_mark ^= 1ull << 60; s_frame = 0; }
    if (x->frame > 0 && x->frame < 15) s_begun = 1;
    if (s_begun && x->frame > s_frame) s_frame = x->frame;
    return x->row ? x->row | s_mark : 0;
}
// The running attack in frames at 100 % (N3BeatMoves): when its first blow lands, its last one and his recovery are over, whether his string goes on from it.
static double g_rush_mvClock, g_rush_mvAt; static int g_rush_mvStay, g_rush_mvData;  // his clock at the last look and the frames then; it ran past the frame his string once went on from
static void RushMoves(N3BeatAct* act, const EaAct* ea, N3BeatMove* mv, uint64_t now) {
    const N3RushBeat* b = &g_rush_bt; const LONG64 hitMs = InterlockedExchange64(&g_rush_struck, 0); const int same = act->row == b->row && b->attacking, ok = N3BeatClockOk(&g_rush_moves);
    double at = 0, rate = 0;
    if (same) {
        at = b->frames + (double)(now - b->was) * b->pct * 0.0006;
        if (hitMs) { const double ago = RushMs() - (double)hitMs; const int was = mv->hit; N3BeatMoveLanded(&g_rush_moves, mv, at - (ago > 0 ? ago : 0) * b->pct * 0.0006, ea->hit, ea->end, ea->frame);
            static volatile LONG k; if (mv->hit != was && InterlockedIncrement(&k) <= 200) Log("BOSS RUSH beat: 0x%X lands %d frames after its start (its data says %d, his clock %.0f; clock right %d of %d)", ea->id, mv->hit, ea->hit, ea->frame, g_rush_moves.good, g_rush_moves.good + g_rush_moves.bad); }
        int x; if ((x = N3BeatCross(g_rush_mvClock, g_rush_mvAt, ea->frame, at, ea->hit)) && (!mv->cross || x < mv->cross)) mv->cross = x;
        if ((x = N3BeatCross(g_rush_mvClock, g_rush_mvAt, ea->frame, at, ea->end))) mv->end = x;
        if ((x = N3BeatCross(g_rush_mvClock, g_rush_mvAt, ea->frame, at, ea->rec))) mv->rec = x;
        if (mv->rec > at && ea->rec > ea->frame) rate = (ea->rec - ea->frame) / (mv->rec - at); else if (ea->frame > g_rush_mvClock && at > g_rush_mvAt && g_rush_mvClock > 0) rate = (ea->frame - g_rush_mvClock) / (at - g_rush_mvAt);
        if (mv->runAt && at > mv->runAt + 10 && !g_rush_mvStay) { g_rush_mvStay = 1; ++mv->stays; }
        if (!ea->rec && at > mv->len && at < 2000) mv->len = (int)at;
        g_rush_mvClock = ea->frame; g_rush_mvAt = at;
    } else { g_rush_mvClock = g_rush_mvAt = 0; g_rush_mvStay = 0; }
    act->hit = N3BeatMoveHit(&g_rush_moves, mv, act->hit); const int data = ea->end;
    if (ok && mv->end) act->end = mv->end; else if (ok && same && data > 0 && ea->frame > 0) act->end = ea->frame >= data ? (int)at : at + 1 > data ? (int)at + 1 : data; else if (data > 0 && act->hit > ea->hit) act->end += act->hit - ea->hit;
    if (act->end && act->end < act->hit) act->end = act->hit;
    act->rec = ok && mv->rec > act->end ? mv->rec : ea->rec > data ? act->end + ea->rec - data : mv->len;
    if (!act->link && N3BeatMoveRuns(mv)) act->link = 2;
    act->past = same && data > 0 && ea->frame > 0 ? ea->frame >= data ? 1 : -1 : 0; g_rush_mvData = same && ea->frame > 0 ? data : 0;
    act->frame = ok ? ea->frame : 0; act->rate = rate < 0.3 || rate > 4 ? 0 : rate;
}
// What was learned stays for the next session: one small file next to the tool, read once, written when a fight ends.
static int g_rush_mvKnown;  // what the file holds already (a sum over the moves)
static int RushMovesSum(void) { int s = g_rush_moves.n; for (int i = 0; i < g_rush_moves.n; ++i) { const N3BeatMove* m = &g_rush_moves.m[i]; s = s * 31 + m->hit + m->cross + m->end + m->rec + m->len + m->runs + m->stays + m->own + m->part + m->cut + m->lo + m->hi + m->chose + m->low; } return s; }
static void RushSeeds(void) {   // the bosses whose attacks are shipped with the tool
    for (int i = 0; i < (int)(sizeof kN3BarSeed / sizeof *kN3BarSeed); ++i) { const N3BarSeed* const s = &kN3BarSeed[i]; N3BarSeeded(N3BeatMoveOf(&g_rush_moves, 0, RushMoveId(s->chr, s->id)), s, s->chr); }
}
static void RushMovesFile(int save) {
    static int s_read; char fp[MAX_PATH]; snprintf(fp, sizeof fp, "%s\\Nioh3Combat_beats.txt", g_dir); N3BeatMoves* k = &g_rush_moves;
    if (!save) {
        if (s_read) return;
        s_read = 1; FILE* f = fopen(fp, "rb"); if (!f) { RushSeeds(); return; }
        N3BeatMove m; memset(&m, 0, sizeof m); int v = 0;
        if (fscanf(f, "beats %d %d %d", &v, &k->good, &k->bad) == 3 && v >= 1 && v <= 3 && k->good >= 0 && k->bad >= 0)
            while (k->n < 512 && fscanf(f, "%x %d %d %d %d %d %d %d %d", &m.id, &m.hit, &m.cross, &m.end, &m.rec, &m.len, &m.runs, &m.runAt, &m.stays) == 9) {
                if (v == 1) m.runs = m.runAt = m.stays = 0;                 // his strings "went on" there because nobody asked him to wait
                else if (fscanf(f, "%d %d %d %d %d %d %d %u", &m.own, &m.part, &m.cut, &m.lo, &m.hi, &m.chose, &m.top, &m.who) != 8) break;
                else if (v < 3) m.low = m.top; else if (fscanf(f, "%d", &m.low) != 1) break;
                if ((m.hit | m.cross | m.end | m.rec | m.len | m.runs | m.runAt | m.stays) >= 0 && m.hit < 2000 && m.rec < 5000 && m.end < 5000 && m.len <= 2000 && (m.cut | m.lo | m.hi | m.chose | m.top | m.low) >= 0) k->m[k->n++] = m;
            }
        fclose(f); RushSeeds(); g_rush_mvKnown = RushMovesSum(); Log("BOSS RUSH beat: %d attacks known from earlier fights", k->n);
    } else if (RushMovesSum() != g_rush_mvKnown) {
        FILE* f = fopen(fp, "wb"); if (!f) return;
        const int kp = k->good + k->bad > 400 ? 2 : 1; fprintf(f, "beats 3 %d %d\n", k->good / kp, k->bad / kp);
        for (int i = 0; i < k->n; ++i) { const N3BeatMove* m = &k->m[i]; if (m->hit | m->cross | m->end | m->rec | m->len | m->runs | m->chose) fprintf(f, "%x %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %u %d\n", m->id, m->hit, m->cross, m->end, m->rec, m->len, m->runs, m->runAt, m->stays, m->own, m->part != 0, m->cut, m->lo, m->hi, m->chose, m->top, m->who, m->low); }
        fclose(f); g_rush_mvKnown = RushMovesSum();
    }
}
// The bar of the wave: what he begins next and when, and when he begins nothing (rush_bar.h). After N3BeatStep.
// The cancel lock (difficulty: cancel_chance / cancel_cd): one roll for each attack he begins, one wait after a cancel, whichever way it is used: his recovery skipped, or an
// attack dropped before its last blow. His own strings are free.
static int g_rush_exit;  // this tick: the attack before was left early by his own choice
static EaGate g_rush_gate = {100, 0, 0x1B873593u, {{0}}}; static int g_rush_locked;
static struct { int attacks, strings, full, recovery, before, hit, open; } g_rush_ex;
static int g_rush_openMs, g_rush_cut;    // this attack: the opening after its last blow, 0 = his whole recovery; the blow after which he may leave it, 0 = none
static N3RushEvent g_rush_ev;
// Each tick: from which frame of the running attack he may choose anew (act->from, act->cut), for the rhythm, the decide frame and the picks.
static N3Cancels g_rush_cx; static int g_rush_inOk; static const N3RushCfg* g_rush_leaveCfg;   // this attack may be left inside too
static int g_rush_forced = -1, g_rush_piece;   // the attack that was begun for him (rush_press.h): no cancel of his, no part of a string; the running attack is a part of one
static void RushMayLeave(N3BeatAct* act, const EaAct* ea) {
    int open = 0, hold = 0, at = 0, to = 0; const N3RushCfg* const c = g_rush_leaveCfg;
    if (act && c && N3EvTuneOf(c).press && c->recoveryPct != 100 && act->attack && !act->down && !act->react) {   // the groove says when he may leave, and how long his opening is
        const uint64_t now = GetTickCount64(), ev = g_rush_ev.last; if (g_rush_cut && (g_rush_cut > act->nw || g_rush_ev.mid || act->clock > N3EvCutTo(act, g_rush_cut))) g_rush_cut = 0;
        const int armed = !g_rush_cx.last && now >= g_rush_cx.till; if (!g_rush_cut && armed) { g_rush_cut = N3EvGrooveCut(c, &g_rush_ev, act, g_rush_cx.twice, ev); { const int place = g_n3evK.place[g_rush_ev.hard & 1]; if (place == 2) g_rush_inOk = 1; else if (place == 1) g_rush_inOk = 0; } if (g_rush_cut && g_rush_cut < act->nw && !g_rush_inOk) g_rush_cut = 0; }
        g_rush_locked = act->locked = !g_rush_cut; g_rush_openMs = g_rush_cut ? 0 : N3EvGrooveOpen(c, &g_rush_ev); InterlockedExchange64(&g_rush_freeRow, (LONG64)ea->row);
    }
    InterlockedExchange(&g_rush_tail, act && act->attack && c && N3EvTuneOf(c).press && g_rush_ev.tailOn == 1);
    if (act && act->attack && !act->down && !act->react) {
        if (g_rush_cut > act->nw) g_rush_cut = 0;
        if (g_rush_cut && g_rush_cut < act->nw && act->clock > N3EvCutTo(act, g_rush_cut)) g_rush_cut = act->nw;   // not taken: after the last blow then
        if (g_rush_cut) { hold = g_rush_cut == act->nw && !g_rush_inOk ? 20000 : act->ws[g_rush_cut - 1]; at = act->we[g_rush_cut - 1] + 1; to = N3EvCutTo(act, g_rush_cut); act->from = at; act->cut = g_rush_cut; }
        else if (g_rush_openMs && ea->end > 0) act->from = open = ea->end + 1 + (int)(g_rush_openMs * (g_rush_ev.pct > 0 ? N3EvTuneOf(c).press ? N3EvNow(&g_rush_ev) : g_rush_ev.pct : 100) * 0.0006);
    }
    InterlockedExchange(&g_rush_openAt, open); InterlockedExchange(&g_rush_cutHold, hold); InterlockedExchange(&g_rush_cutTo, to); InterlockedExchange(&g_rush_cutAt, at);
}
static void RushLockLog(const char* why) {
    int held = 0, no = 0; for (int i = 0; i < EA_GATE_MAX; ++i) { held += g_rush_gate.s[i].held; no += g_rush_gate.s[i].rolledNo; }
    if (g_rush_ex.attacks) Log("BOSS RUSH cancels (%s): %d attacks; %d went on in his own string, %d played out (%d of them only to the end of his opening), %d left early in the recovery, %d dropped before the last blow, %d broken by the player; held by the lock %d, by the roll %d (%d %% / %d ms)",
        why, g_rush_ex.attacks, g_rush_ex.strings, g_rush_ex.full, g_rush_ex.open, g_rush_ex.recovery, g_rush_ex.before, g_rush_ex.hit, held, no, g_rush_gate.chance, g_rush_gate.cdMs);
    memset(&g_rush_ex, 0, sizeof g_rush_ex); EaGateClear(&g_rush_gate); InterlockedExchange64(&g_rush_freeRow, 0); InterlockedExchange(&g_rush_feint, 0); g_rush_locked = 0; g_rush_openMs = g_rush_cut = 0; RushMayLeave(0, 0);
}
// Each tick, before the rhythm: how the action before ended, and may the attack that begins now be left early?
static void RushLock(const N3RushCfg* c, uint64_t lead, const N3BeatAct* act, const EaAct* ea) {
    static uint64_t s_row, s_lead; static int s_attack, s_id, s_end, s_rec, s_next; static double s_clock; g_rush_exit = 0;
    const int on = N3BeatOn(c); InterlockedExchange(&g_rush_lockOn, on); if (!on) { s_row = 0; g_rush_locked = 0; return; }
    if (act->row != s_row || lead != s_lead) {
        if (s_attack && lead == s_lead) {
            ++g_rush_ex.attacks; const double left = s_clock + 5; const int strings = g_rush_ex.strings, real = g_rush_forced != ea->id && (!N3EvLock(c) || N3CancelReal(g_rush_locked, ea->id));
            if (act->react || act->down) ++g_rush_ex.hit; else if (ea->id == s_next || ea->id == (int)g_rush_linkId || s_clock < 12 || N3MotionKind(ea->motion) >= N3MO_OTHER) ++g_rush_ex.strings;   // an action of a few frames only passes him on
            else if (!real) { ++g_rush_ex.full; g_rush_ex.open += g_rush_openMs > 0 && s_rec > 0 && left < s_rec; }
            else if (s_end > 0 && left < s_end) { ++g_rush_ex.before; g_rush_exit = 1; } else if (s_rec > 0 && left < s_rec && (act->attack || ea->id != 2)) { ++g_rush_ex.recovery; g_rush_exit = s_end > 0; } else ++g_rush_ex.full;
            N3CancelEnd(&g_rush_cx, g_rush_exit, g_rush_ex.strings != strings && !N3EvEach(c), c->cancelCdMs, N3EvTwice(c), EaGateRand(&g_rush_gate.rnd) >> 8, GetTickCount64());
            if (g_rush_exit && g_rush_cx.twice && InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH cancel: a second one may follow at once");
        }
        s_row = act->row; s_lead = lead; s_clock = 0; g_rush_locked = 0; g_rush_openMs = g_rush_cut = 0; LONG64 row = 0; LONG feint = 0;
        if (act->attack && !act->down) {
            g_rush_gate.chance = c->cancelChancePct; g_rush_gate.cdMs = c->cancelCdMs;
            const int may = c->recoveryPct == 100 ? 0 : N3EvLock(c) ? N3CancelMay(&g_rush_cx, c->cancelChancePct, EaGateRand(&g_rush_gate.rnd) >> 8, GetTickCount64()) : EaGateStep(&g_rush_gate, lead, act->row, ea->end > 0 ? ea->end : 60, GetTickCount64(), 0);
            g_rush_inOk = (int)(EaGateRand(&g_rush_gate.rnd) / 256u % 100u) < N3EvInside(c); g_rush_locked = !may; if (may) { row = (LONG64)ea->row; feint = !N3EvEach(c) && (int)(EaGateRand(&g_rush_gate.rnd) % 100u) < 35; }
            const uint32_t rnd = EaGateRand(&g_rush_gate.rnd) >> 8; if (may && (int)(rnd % 100u) < N3EvInside(c)) g_rush_cut = N3EvCut(act, act->clock, rnd / 100u);
            if (!may && c->recoveryPct != 100 && (g_rush_openMs = N3EvOpenMs(c, g_rush_ev.kind, rnd)) != 0) row = (LONG64)ea->row;
            else if (!may && c->recoveryPct != 100 && ea->rec > ea->end && ea->end > 0 && N3EvTuneOf(c).pace > 100) { const N3EvTune t = N3EvTuneOf(c);   // the player wants him sooner where his whole recovery is the rule: so much less of it
                g_rush_openMs = (int)((ea->rec - ea->end) * 100.0 / t.pace / ((g_rush_ev.pct > 0 ? g_rush_ev.pct : 100) * 0.0006)); row = (LONG64)ea->row; }
        }
        InterlockedExchange64(&g_rush_freeRow, row); InterlockedExchange(&g_rush_feint, feint);
    }
    else if (N3EvLock(c) && c->recoveryPct != 100 && act->attack && !act->down && act->past <= 0 && !N3EvTuneOf(c).press && N3CancelLate(&g_rush_cx, g_rush_locked, ea->frame, ea->end, GetTickCount64())) {
        g_rush_locked = 0; g_rush_openMs = 0; InterlockedExchange64(&g_rush_freeRow, (LONG64)ea->row); { const uint32_t rnd = EaGateRand(&g_rush_gate.rnd) >> 8; if ((int)(rnd % 100u) < N3EvInside(c)) g_rush_cut = N3EvCut(act, act->clock, rnd / 100u); }
        if (InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH cancel: the wait is over in the middle of %X (frame %.0f, last blow %d), he may cancel its recovery", (unsigned)ea->id, (double)ea->frame, ea->end);
    }
    s_attack = act->attack && !act->down; s_id = ea->id; s_end = ea->end; s_rec = ea->rec; s_next = ea->next; if (ea->frame > s_clock) s_clock = ea->frame; (void)s_id;
}
static double g_rush_ranClock; static int g_rush_ranData;  // the attack before by his own clock: where it was left, its last blow (0 = not known)
static int g_rush_strung;  // the last attack's string goes on
static double g_rush_room_ms[4]; static uint64_t g_rush_roomAt; static int g_rush_roomN;  // this wave: ms and holes
static void RushBar(const N3RushCfg* c, const N3BeatAct* act, int actId, N3BeatMove* mv, int ranAt, int hp, uint64_t lead, uint32_t chr, uint64_t now) {
    N3RushBeat* const b = &g_rush_bt; static uint32_t s_prev; static int s_link, s_attack, s_kept, s_end; static uint64_t s_row, s_forced;  // the action before; when one was begun for him
    static LONG s_hits[4], s_holeHits; const int cm = RushFar(lead); uint32_t play = 0; const uint64_t state = RushState(lead);
    if (g_rush_bar.who != chr) { memset(&g_rush_bar, 0, sizeof g_rush_bar); g_rush_bar.who = chr; }
    const int linked = b->changed && actId == (int)InterlockedExchange(&g_rush_linkId, -1), piece = s_attack && (s_link || linked);   // his string goes on: his data says so, or it came by a record only the attack before has
    if (b->changed && !b->useTimed && mv) {
        const int came = N3BarCame(&g_rush_moves, &g_rush_bar, mv->id); mv->who = chr;
        N3BarSaw(mv, s_attack ? N3BarMove(&g_rush_moves, s_prev) : 0, ranAt, s_link, act->link, came, s_kept && g_rush_hold_state != 1, hp, cm, now);
        if (came && InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH bar: his attack %X came as asked, %.0f ms later (%s %X was at frame %d, its last blow %d)", mv->id ^ RushMoveId(chr, 0), (double)(now - g_rush_bar.askedAt), s_attack ? "attack" : "after", s_prev ? s_prev ^ RushMoveId(chr, 0) : 0, s_attack ? ranAt : 0, s_attack ? s_end : 0);
        if (s_attack && (g_rush_ranData > 0 ? g_rush_ranClock < g_rush_ranData - 4 : s_end > 0 && ranAt < s_end - 4) && InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH bar: CUT, %X left at frame %d before its last blow at %d, by his clock %.0f of %d (%s)", s_prev ^ RushMoveId(chr, 0), ranAt, s_end, g_rush_ranClock, g_rush_ranData, came ? "asked for" : s_link ? "his own string" : "his own choice");
    }
    const int fails = g_rush_bar.fails; const uint32_t asked = g_rush_bar.asked;
    if (!N3BeatOn(c)) { b->keep = b->hole = 0; }
    else play = N3SongStep(c, b, &g_rush_moves, &g_rush_bar, act->attack ? mv : 0, act, piece, hp, cm, now);
    if (g_rush_bar.fails > fails) Log("BOSS RUSH bar: his attack %X did not come: his own mind (action %X, frame %.0f, by his clock %.0f; the game asked %ld times and he had no answer)", asked ^ RushMoveId(chr, 0), actId, b->frames, g_rush_mvClock, (long)g_rush_noneN);
    if (g_rush_bar.asked != asked) InterlockedExchange(&g_rush_noneN, 0);
    if (g_rush_bar.say[0] && InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH song: %s (bar %.2f)", g_rush_bar.say, b->press);
    InterlockedExchange(&g_rush_song, N3BeatOn(c) && !b->useTimed && b->keep && !act->down && !act->react ? 1 + (g_rush_bar.soon != 0) : 0); InterlockedExchange(&g_rush_linkOk, g_rush_bar.linkOk); InterlockedExchange(&g_rush_ban, N3BeatOn(c) && g_rush_bar.sameN >= 2 ? (LONG)(g_rush_bar.lastId ^ RushMoveId(chr, 0)) : -1);
    if (s_forced > now) s_forced = 0;
    if (play && InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH bar: next %X (player %d cm away, after %s %X at frame %.0f, first blow %d, last %d, own recovery until %d)", play ^ RushMoveId(chr, 0), cm, act->attack ? "attack" : "move", actId, b->frames, b->hit, b->end, b->rec);
    InterlockedExchange64(&g_rush_holdState, (LONG64)state); g_rush_holdChr = chr; g_rush_holdT = GetTickCount();
    InterlockedExchange(&g_rush_holdAsked, g_rush_bar.asked && !b->useTimed && !act->down && !act->react ? (LONG)(g_rush_bar.asked ^ RushMoveId(chr, 0)) : -1);
    InterlockedExchange(&g_rush_holdOn, b->keep && !b->useTimed && !act->down && !act->react ? b->keep == 2 ? 3 : 1 + (g_rush_bar.soon != 0) : 0);   // 1 not now, 2 no step either, 3 he waits for the beat
    // whose time it is, and what the player made of it
    const int room = b->useTimed ? 0 : b->hole ? 1 : b->open ? b->why == N3BE_WAVE ? 2 : 3 : 0;
    if (g_rush_roomAt && now > g_rush_roomAt && now - g_rush_roomAt < 1000) g_rush_room_ms[g_rush_room & 3] += (double)(now - g_rush_roomAt);
    g_rush_roomAt = now;
    if (room == 1 && g_rush_room != 1) { s_holeHits = g_rush_roomHits[1]; ++g_rush_roomN; }
    if (g_rush_bar.holeWas && InterlockedIncrement(&g_rush_logs) <= 1500)
        Log("BOSS RUSH hole: %s, %d ms (planned %d), %ld of the player's hits in it", N3BarSizeName(g_rush_bar.size), g_rush_bar.holeWas, g_rush_bar.holePlan, (long)(g_rush_roomHits[1] - s_holeHits));
    InterlockedExchange(&g_rush_room, room);
    if (b->newWave) {
        const double all = g_rush_room_ms[0] + g_rush_room_ms[1] + g_rush_room_ms[2]; LONG h[4]; for (int i = 0; i < 4; ++i) { h[i] = g_rush_roomHits[i] - s_hits[i]; s_hits[i] = g_rush_roomHits[i]; }
        if (all > 1000 && InterlockedIncrement(&g_rush_logs) <= 1500)
            Log("BOSS RUSH wave %d, the player's part: open %.0f %% (%d holes %.1f s, slow time %.1f s), on defence %.1f s; his hits: %ld in holes, %ld in slow time, %ld in between, %ld while he was down; refused moves %ld, answered with the bar's %ld",
                b->st.waves - 1, 100 * (g_rush_room_ms[1] + g_rush_room_ms[2]) / all, g_rush_roomN, g_rush_room_ms[1] / 1000, g_rush_room_ms[2] / 1000, g_rush_room_ms[0] / 1000, (long)h[1], (long)h[2], (long)h[0], (long)h[3], (long)InterlockedExchange(&g_rush_holdN, 0), (long)InterlockedExchange(&g_rush_swapN, 0));
        memset(g_rush_room_ms, 0, sizeof g_rush_room_ms); g_rush_roomN = 0;
        if (g_rush_bar.on && InterlockedIncrement(&g_rush_logs) <= 1500) { char s[80]; int l = 0; s[0] = 0;
            for (int i = 0; i < g_rush_bar.n; ++i) l += snprintf(s + l, sizeof s - (size_t)l, g_rush_bar.id[i] ? "%X%s " : "own%.0u%s ", g_rush_bar.id[i] ? g_rush_bar.id[i] ^ RushMoveId(chr, 0) : 0u, N3BarHoleAt(&g_rush_bar, i) ? " _" : "");
            Log("BOSS RUSH song: wave %d begins with %s, %d %%, beat %d ms, phrase %s(_ = the gap), %d rounds, sections %s", b->st.waves, N3SongName(g_rush_bar.sec), b->wave, b->beatLen, s, g_rush_bar.loops, g_rush_bar.plan ? g_rush_bar.plan : ""); }
    }
    if (act->row != s_row || act->attack) { s_row = act->row; s_attack = act->attack && !act->down; s_link = act->link; s_prev = mv ? mv->id : 0; s_end = act->end; }
    s_kept = b->keep; g_rush_strung = s_attack && s_link;
    {   // he stands and has not chosen for a while although it is time: from standing it may be begun for him, no pose is cut there
        static uint64_t w_row, w_at, w_still; static int w_said; const int plain = !act->attack && !act->react && !act->down;
        if (act->row != w_row) { w_row = act->row; w_at = now; }
        if (g_rush_bar.asked && plain && actId == 2 && now - w_at > 60 && now - g_rush_bar.askedAt > 90 && now - s_forced > 700) {
            const uint32_t id = g_rush_bar.asked ^ RushMoveId(chr, 0); s_forced = now;
            if (InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH bar: %X is begun for him, he stood for %.0f ms (before it %X, asked for %.0f ms ago)", id, (double)(now - w_at), s_prev ? s_prev ^ RushMoveId(chr, 0) : 0, (double)(now - g_rush_bar.askedAt));
            if (!RushStart(state, id)) Log("BOSS RUSH bar: his attack %X could not be started", id);
        }
        // the freeze check: in a wave, and neither an attack that can still hit nor a hole, a stagger or a move of his own
        if (act->shared) { w_still = now; w_said = 0; }
        else if (b->useTimed || b->open || b->hole || !plain ? !(act->attack && !b->open && !b->hole && !b->useTimed && b->frames > (act->rec > act->end ? act->rec : act->end ? act->end : 600)) : act->busy || act->shared || g_rush_bar.on == 0) { w_still = now; w_said = 0; }
        else if (now - w_still > 1000 && !act->attack && !g_rush_bar.fails) { g_rush_bar.fails = 1; g_rush_bar.asked = 0; if (InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH bar: nothing came for 1 s (action %X): his own mind", actId); }   // whatever the cause was
        else if (now - w_still > 1500 && !w_said) { w_said = 1; if (InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH bar: he stood still for 1.5 s (action %X, frame %.0f, asked %X, not come %d, waiting %d, own choice %d)", actId, b->frames, g_rush_bar.asked ? g_rush_bar.asked ^ RushMoveId(chr, 0) : 0, g_rush_bar.fails, g_rush_bar.waiting, b->keep == 0); }
    }
}
// ---- he presses, and his red attacks may be feints (rush_press.h) ----
#define RUSH_REACH 350           /* cm: the player is in his reach */
static N3Press g_rush_pr; static uint32_t g_rush_prChr;
static int RushHitOf(int id) {   // frames to its first blow; 0 = not known, none, or no attack of the form he has now
    const N3BeatMove* const m = N3BarMove(&g_rush_moves, RushMoveId(g_rush_prChr, id)); if (!m || (id >= 0x4E20 && id < 0x4E20 + RUSH_EMPTY_N && g_rush_empty[id - 0x4E20])) return 0;
    return N3MotionKind(RushMotion((uint64_t)g_rush_holdState, id)) == N3MO_ATTACK ? m->hit > 0 ? m->hit : m->cross : 0; }
static double RushHitIn(const N3BeatAct* act, const N3BeatMove* mv, double pct) {   // ms to the running attack's first blow
    const N3RushEvent* const e = &g_rush_ev; const N3BeatAct w = N3EvWindows(e, act); double rate = 1.15; for (int i = 0; mv && i < 32; ++i) if (e->rateId[i] == mv->id) rate = e->rateOf[i];
    if (e->idNow == (mv ? mv->id : 0) && e->clkMs > 120) rate = N3EvRate(e); return (w.ws[0] - act->clock) / (pct * 0.0006 * rate); }
// Before the rhythm's step: a red attack that will be a feint has no slow motion in its wind-up.
static void RushFeintBegin(const N3RushCfg* c, N3BeatAct* act, const EaAct* ea, const N3BeatMove* mv) {
    static uint64_t s_row; N3Press* const p = &g_rush_pr; if (!p->rnd) p->rnd = (uint32_t)GetTickCount64() | 1;
    if (act->row != s_row) { s_row = act->row; if (p->plan == 1) p->plan = -1;
        if (ea->red && act->attack && act->nw > 0 && !act->noMid && N3BeatOn(c) && N3EvTuneOf(c).press && !g_rush_ev.broke) { const double ms = RushHitIn(act, mv, g_rush_ev.pct > 0 ? g_rush_ev.pct : 100);
            if (N3FeintPlan(p, act->row, ms, g_n3evK.feint[g_rush_ev.hard & 1])) Log("BOSS RUSH red: %X will be a feint, after %.0f of %.0f ms", (unsigned)ea->id, p->at, ms); } }
    if (p->plan == 1) act->noMid = 1; }
static void RushPressTick(const N3RushCfg* c, const N3BeatAct* act, const EaAct* ea, int hp, uint64_t lead, uint32_t chr, uint64_t now) {
    static uint64_t s_row, s_t; static int s_wishR; N3Press* const p = &g_rush_pr; N3RushEvent* const e = &g_rush_ev; const int dt = s_t && now > s_t ? now - s_t > 60 ? 60 : (int)(now - s_t) : 0; s_t = now;
    const int fresh = act->row != s_row; s_row = act->row; if (fresh) { const int own = g_rush_forced != ea->id; g_rush_forced = -1; if (chr != g_rush_prChr) { p->n = 0; g_rush_prChr = chr; }
        if (own && act->attack && act->nw > 0 && !g_rush_piece) g_rush_wish[(InterlockedIncrement(&g_rush_wishW) - 1) & 63] = ea->id; }
    uint64_t c0 = 0, m0 = 0; const uint64_t me = PlayerChar(), state = RushState(lead); const int live = N3BeatOn(c) && N3EvTuneOf(c).press && hp > 0 && me && ActorHp(me, &c0, &m0) && c0, press = g_n3evK.press[e->hard & 1], cm = RushFar(lead);
    if (!live || !cm) { InterlockedExchange(&g_rush_noStep, 0); s_wishR = g_rush_wishW; return; }
    for (const int w = g_rush_wishW; s_wishR != w; ++s_wishR) if (w - s_wishR <= 64) N3PressWish(p, (int)g_rush_wish[s_wishR & 63], cm, now);
    if (g_rush_forced >= 0 && now > p->did + 500) g_rush_forced = -1;        // it did not come
    if (ea->red) N3PressRed(p, ea->id);
    const int calm = !act->react && !act->down && !act->broke && !act->rising && !act->shared && !e->broke;
    if (p->plan == 1 && p->row == act->row && act->attack) {
        const double left = RushHitIn(act, act->attack ? N3BarMove(&g_rush_moves, RushMoveId(chr, ea->id)) : 0, N3EvNow(e));
        if (N3FeintNow(p, left, dt, calm && !e->mid)) { const int id = N3PressPick(p, cm, ea->id, e->pct, 1, now, RushHitOf);
            if (id && RushStartSoft(state, (uint32_t)id)) { N3FeintDone(p); g_rush_forced = id; e->hurt = 1; p->did = now;
                Log("BOSS RUSH red feint: %X left at frame %.0f after %.0f ms, first blow at %d (%.0f ms before it), next %X, its blow in about %.0f ms (player %d cm away)", (unsigned)ea->id, act->clock, p->ran, act->ws[0], left, id, RushHitOf(id) / (e->pct * 0.0006), cm); return; }
            p->plan = -1; Log("BOSS RUSH red: %X is no feint: no quick attack of his is known that fits (%d known, player %d cm away)", (unsigned)ea->id, p->n, cm); }
        else if (p->plan == -1) Log("BOSS RUSH red: %X is no feint: too near to its blow", (unsigned)ea->id); }
    InterlockedExchange(&g_rush_noStep, press > 0 && calm && cm <= RUSH_REACH && p->n >= 2);
    int where = 0; if (calm && !e->mid && !e->armed && !e->gapTill && e->movesN > 1 && g_rush_forced < 0) {
        if (act->attack) { const int last = act->nw > 0 ? act->we[act->nw - 1] : 0; where = last > 0 && act->clock > last + 1 && (act->from ? act->clock >= act->from : !e->tailOn) && (!act->link || (ea->rec > 0 && act->clock > ea->rec)); }
        else where = ea->id == 2 || (ea->id >= 0x3FB && ea->id <= 0x3FD) || (ea->id >= 0x4E20 && N3MotionKind(ea->motion) == N3MO_MOVE) ? 2 : 0; }
    if (!N3PressNow(p, press, where, dt, now)) return;
    const int id = N3PressPick(p, cm, ea->id, e->pct, 0, now, RushHitOf); const double free = p->free; N3PressDid(p, now); if (!id || !RushStartSoft(state, (uint32_t)id)) return;
    g_rush_forced = id; if (InterlockedIncrement(&g_rush_logs) <= 3000) Log("BOSS RUSH press: %X begun for him after %.0f ms (%s %X, player %d cm away)", id, free, where == 1 ? "in the recovery of" : "out of", (unsigned)ea->id, cm); }
// ---- his speed in long events (rush_event.h), in the place of the song and the bar; those stay in the code, not used ----
#define RUSH_EVENTS 1
static N3RushEvent g_rush_ev; static struct { double fr[N3EV_N], ms[N3EV_N]; uint64_t frRow; double f0, t0; } g_rush_real;  // his own clock against the time, per event: the speed he really had
static void RushEventLog(const char* why, int pct, int ms, int att, int gaps, int gapMs, int open, int busy, int kind, int moves, int cans, double free, double held) {
    const double r = g_rush_real.ms[kind] > 200 ? g_rush_real.fr[kind] / (g_rush_real.ms[kind] * 0.0006) : 0;
    Log("BOSS RUSH event: %s over (%s): %d %% for %.1f s (the frame counter of his attacks: %.0f %%, some count faster by themselves); %d attacks = %.1f in 10 s, attacking %.0f %% of it, %d gaps = %.1f in 10 s, %d ms each, from his last blow to his next attack %d ms; free to act %.1f s: %d blows begun = %.1f in 10 s of it, %d cancels, held in reactions %.0f %%", N3EvName(kind), why, pct, ms / 1000.0, r, att, ms > 0 ? att * 10000.0 / ms : 0.0, ms > 0 ? 100.0 * busy / ms : 0.0, gaps, ms > 0 ? gaps * 10000.0 / ms : 0.0, gapMs, open, free / 1000, moves, free > 0 ? moves * 10000.0 / free : 0.0, cans, free + held > 0 ? 100 * held / (free + held) : 0.0);
    g_rush_real.fr[kind] = g_rush_real.ms[kind] = 0;
}
static void RushGrooveLog(int len, int kept, int off, int tails, int extra) {
    const LONG in = InterlockedExchange(&g_rush_inHits, 0), out = InterlockedExchange(&g_rush_outHits, 0), ki = InterlockedExchange(&g_rush_inKi, 0);
    Log("BOSS RUSH groove over: slow motion of %d ms: %d openings on time, %d later, %d of them in his recovery, %d more in his combos; the player hit him %ld times in it (x%d.%02d, Ki %ld times), %ld times outside", len, kept, off, tails, extra, in, g_n3evK.reward / 100, g_n3evK.reward % 100, ki, out);
}
static void RushEventEnd(const char* why) {
    const N3RushEvent* e = &g_rush_ev; const double all = e->all > 0 ? e->all : 1; if (!e->inited || e->all < 1000) { memset(&g_rush_ev, 0, sizeof g_rush_ev); return; }
    RushEventLog(why, e->pct, (int)(e->last - e->since), e->attacks, e->gaps, e->gaps ? e->gapSum / e->gaps : 0, e->openN ? e->openSum / e->openN : 0, (int)e->busy, e->kind, e->moves, e->cans, e->free, e->heldMs);
    if (e->len) RushGrooveLog(e->len, e->kept, e->off, e->tails, e->extra);
    Log("BOSS RUSH events (%s): %.0f s; normal %.0f %%, slower %.0f %%, faster %.0f %%, a lot faster %.0f %% of the time; events %d / %d / %d / %d; attacks in 10 s %.1f / %.1f / %.1f / %.1f; %d gaps = %.1f in 10 s, %d ms each; free to act %.0f s, %d attacks with a blow = %.1f in 10 s of it, %d cancels = one in %.1f s, held in reactions %.0f s; gaps between two moves of a string %d, places left out: too narrow %d, a leap %d",
        why, e->all / 1000, 100 * e->ms[0] / all, 100 * e->ms[1] / all, 100 * e->ms[2] / all, 100 * e->ms[3] / all, e->n[0], e->n[1], e->n[2], e->n[3],
        e->att[0] * 10000 / (e->ms[0] + 1), e->att[1] * 10000 / (e->ms[1] + 1), e->att[2] * 10000 / (e->ms[2] + 1), e->att[3] * 10000 / (e->ms[3] + 1), e->gapN, e->gapN * 10000 / all, e->gapN ? e->gapAll / e->gapN : 0, e->all / 1000, e->movesN, e->movesN * 10000 / all, e->cansN, e->cansN ? all / 1000 / e->cansN : 0.0, e->heldAll / 1000, e->between, e->narrow, e->leaps);
    memset(&g_rush_ev, 0, sizeof g_rush_ev); memset(&g_rush_real, 0, sizeof g_rush_real);
}
static N3RushMark g_rush_mark;
static void RushMark(const N3RushCfg* c, const N3BeatAct* act, int piece, uint64_t now) {   // the bar only: the fight is decided already
    static volatile LONG s_lines; static const char* const n[3] = {"", "green", "purple"}; N3RushMark* const m = &g_rush_mark; if (now < m->last) memset(m, 0, sizeof *m);
    m->last = now; N3MarkStep(m, c, &g_rush_bt, &g_rush_ev, act, g_rush_exit && !piece, now); g_rush_bt.markAt = RushMs();
    char s[2][24] = {"-", "-"}; const N3MarkNote* const d = &m->said; if (m->over && d->next >= 0) snprintf(s[0], sizeof s[0], "%d ms", d->next); if (m->over && d->blow >= 0) snprintf(s[1], sizeof s[1], "%d ms", d->blow);
    if (m->over && InterlockedIncrement(&s_lines) <= 1500) Log("BOSS RUSH kibar: %s over, shown %d ms (planned %d), next attack after %s, next blow after %s", n[m->over], d->shown, d->planned, s[0], s[1]);
    if (m->begins && InterlockedIncrement(&s_lines) <= 1500) Log("BOSS RUSH kibar: %s begins, planned %d ms (%s)", n[m->begins], m->note[m->begins].planned, m->begins == N3MK_CANCEL ? act->attack ? "he left his attack early for another" : "he left his attack early" : act->locked ? "his recovery plays out" : "the gap");
}
// No pause inside this attack: a grab, he is in the air or moves fast through a leap, or holding him did not work on this game version.
static int g_rush_midBad;
static int RushNoMid(uint64_t actor, const EaAct* ea, const N3BeatAct* act) {
    static uint64_t s_who; static float s_p[4], s_ground; static double s_at; static int s_no; const double now = RushMs(); float q[4]; if (g_rush_midBad >= 2 || ea->grab) return 1;
    if (!actor || !N3DlRd(q, actor + 0x110, 16)) return 1;
    const double dt = (now - s_at) / 1000; if (actor != s_who || dt > 0.3) { s_who = actor; s_ground = q[1]; memcpy(s_p, q, sizeof s_p); s_at = now; return s_no = 1; }
    if (dt < 0.03) return s_no;                                             // over 30 ms at least: his place moves in steps
    const double x = (q[0] - s_p[0]) / dt, y = (q[1] - s_p[1]) / dt, z = (q[2] - s_p[2]) / dt; if (!act->attack && y < 60 && y > -60) s_ground = q[1];
    memcpy(s_p, q, sizeof s_p); s_at = now; return s_no = y > 150 || y < -150 || q[1] > s_ground + 60 || x * x + z * z > 1200.0 * 1200.0;   // cm a second, cm
}
static int RushEvent(const N3RushCfg* c, const N3BeatAct* act, const EaAct* ea, N3BeatMove* mv, int hp, uint64_t lead, uint32_t chr, uint64_t now) {
    static uint64_t s_row; static int s_attack, s_link, s_end; static uint32_t s_id; N3RushBeat* const b = &g_rush_bt; N3RushEvent* const e = &g_rush_ev;
    const int fresh = act->row != s_row, linked = fresh && ea->id == (int)InterlockedExchange(&g_rush_linkId, -1), piece = fresh && s_attack && act->attack && (s_link || linked) && g_rush_forced != ea->id; if (fresh) g_rush_piece = piece;
    if (fresh && s_attack && (g_rush_ranData > 0 ? g_rush_ranClock < g_rush_ranData - 4 : 0) && !act->react && !act->down && InterlockedIncrement(&g_rush_logs) <= 1500)
        Log("BOSS RUSH event: %X left before its last blow, by his clock %.0f of %d, for %X (%s)", (unsigned)s_id, g_rush_ranClock, g_rush_ranData, (unsigned)ea->id, piece ? "his own string" : "his own choice");
    if (mv) mv->who = chr;
    // his clock against the time, inside one attack: the real speed
    if (act->attack && !e->mid && act->frame > 0 && act->row == g_rush_real.frRow && act->frame > g_rush_real.f0 && !act->react && !act->down) { g_rush_real.fr[e->kind] += act->frame - g_rush_real.f0; g_rush_real.ms[e->kind] += (double)now - g_rush_real.t0; }
    g_rush_real.frRow = act->row; g_rush_real.f0 = act->frame; g_rush_real.t0 = (double)now;
    if (g_rush_exit && !piece) { ++e->cans; ++e->cansN; }
    const int gapWas = e->mid; const int press = N3EvTuneOf(c).press > 0;
    if (g_tune_wait && !e->mid && (e->dipTo || !e->inited || now + 1500 < e->due || now > e->due + 4000) && CbTuneTake()) N3EvRetune(c, e);   // an opening is over: the next bar has the new numbers
    if (press && act->attack && !act->react && !act->nw && !act->hit && !ea->end && act->clock > 15 && ea->id >= 0x4E20 && ea->id < 0x4E20 + RUSH_EMPTY_N) g_rush_empty[ea->id - 0x4E20] = 1;
    const int was = e->kind, brokeWas = e->broke, midWas = e->mid, played = N3EvStep(c, b, e, mv, act, piece, hp, now), pct = e->mid ? press ? (int)(N3EvNow(e) + 0.5) : e->pct : played;
    if (gapWas && !e->mid && g_rush_gapOn) g_rush_gapEnd = RushMs() + RUSH_GAP_TAIL; InterlockedExchange(&g_rush_gapOn, e->mid && N3EvTuneOf(c).press); if (e->broke || act->react) g_rush_gapEnd = 0;
    InterlockedExchange(&g_rush_midPct, played); InterlockedExchange(&g_rush_wantBlow, press && N3EvWantsBlow(e, now)); InterlockedExchange64(&g_rush_midRow, e->mid ? (LONG64)ea->row : 0);
    if (e->mid && !midWas && InterlockedIncrement(&g_rush_logs) <= 1500) Log("BOSS RUSH middle gap: %X after blow %d of %d, frame %.0f (its last hit frame %d, the next blow from %d), %d ms: down in %d, back to %d %% in %d (his clock x%.2f)%s", (unsigned)ea->id, e->midBlow, act->nw, act->clock, e->midBlow ? act->we[e->midBlow - 1] : 0, (int)e->midNext, e->gapMs, e->midIn, e->dip ? (int)(N3EvNow(e) * e->dipTop + 0.5) : e->pct, e->midOut, e->midRate, e->dip && e->dipLen < e->gapMs ? ", the rest is his recovery at normal speed" : "");
    if (midWas && !e->mid) {
        const int bad = e->midWas && e->midMoved > e->midWant * 1.6 + 2; g_rush_midBad = bad ? g_rush_midBad + 1 : e->midWas ? 0 : g_rush_midBad;
        if (InterlockedIncrement(&g_rush_logs) <= 1500 || bad) Log("BOSS RUSH middle gap over after %d ms: %s%s", e->midLast, e->midWas ? "he goes on" : act->react || act->down ? "hit out of it" : "another action of his", g_rush_midBad >= 2 ? "; holding him does not work here, gaps only after his attacks from now on" : "");
        if (e->midWas) Log("BOSS RUSH middle gap: his clock moved %.0f frames in it, %.0f thought", e->midMoved, e->midWant); }
    if (e->broke != brokeWas) Log("BOSS RUSH reaction: %s (action 0x%X, motion %d, Ki broken %d), %s", e->broke ? "he is out of the fight" : "he is up again", (unsigned)ea->id, ea->motion, act->down, e->broke ? "the speed event, the gap and the marks are dropped" : "a new speed event begins with his next move");
    InterlockedExchange(&g_rush_free, e->broke); g_rush_topRate = N3EvTopRate(c); g_rush_floor = e->floorAt > now ? RushMs() + (double)(e->floorAt - now) : 0;
    RushMark(c, act, piece, now);
    if (e->began) { RushEventLog("next one", e->wasPct, e->wasMs, e->wasAtt, e->wasGaps, e->wasGapMs, e->wasOpen, e->wasBusy, was, e->wasMoves, e->wasCans, e->wasFree, e->wasHeld); Log("BOSS RUSH event: %s begins, %d %%, %.1f s (boss HP %d %%, action 0x%X)", N3EvName(e->kind), e->pct, (double)(e->until - e->since) / 1000, hp, (unsigned)ea->id);
        if (e->wasLen) RushGrooveLog(e->wasLen, e->wasKept, e->wasOff, e->wasTails, e->wasExtra);
        if (e->len) Log("BOSS RUSH groove: %s, slow motion of %d ms every %d ms", N3EvName(e->kind), e->len * N3EvTuneOf(c).gapLen / 100, g_n3evK.period[e->hard & 1][e->kind & 3]); }
    if (b->changed && InterlockedIncrement(&g_rush_logs) <= 1500) { char wins[96]; int wl = 0; wins[0] = 0; for (int k = 0; k < act->nw && k < 6; ++k) wl += sprintf_s(wins + wl, sizeof wins - (size_t)wl, " %d-%d", act->ws[k], act->we[k]);
        Log("BOSS RUSH attack: 0x%X in %s, %d %%, first blow %d, last %d, own recovery until %d, %d blows%s%s%s; hit frames%s", (unsigned)ea->id, N3EvName(e->kind), pct, act->hit, act->end, act->rec, act->nw, N3EvMidPlace(act) ? " with room between them" : "", piece ? ", goes on with his string" : "", !act->locked ? act->cut && act->cut < act->nw ? ", may cancel it inside" : ", may cancel its recovery" : act->from ? ", its opening is set" : "", wins); }
    if (fresh) { s_row = act->row; s_attack = act->attack && !act->down; s_link = act->link; s_id = (uint32_t)ea->id; } s_end = act->end; (void)s_end; g_rush_strung = s_attack && s_link;
    InterlockedExchange64(&g_rush_holdState, (LONG64)RushState(lead)); g_rush_holdChr = chr; g_rush_holdT = GetTickCount(); InterlockedExchange(&g_rush_holdAsked, -1); InterlockedExchange(&g_rush_holdOn, 0);
    InterlockedExchange(&g_rush_song, b->keep ? 1 : 0); InterlockedExchange(&g_rush_linkOk, N3BeatOn(c) ? e->linkOk : 1); InterlockedExchange(&g_rush_feint, 0);
    InterlockedExchange(&g_rush_ban, N3BeatOn(c) && e->sameN >= 2 ? (LONG)(e->lastId ^ RushMoveId(chr, 0)) : -1);
    InterlockedExchange(&g_rush_room, e->kind == N3EV_SLOW ? 2 : b->hole ? 1 : 0);
    return pct;
}
static void RushTick(int live) {
    const ULONGLONG real = GetTickCount64();
    const int paused = RushGamePaused();
    const ULONGLONG now = N3RushClockStep(&g_rush_clk, (uint64_t)RushMs(), paused);  // event time (holds while paused)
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
            RushFeelLog(!on ? "run over" : "fight over"); RushLockLog(!on ? "run over" : "fight over"); memset(&g_rush_mark, 0, sizeof g_rush_mark); RushEventEnd(!on ? "run over" : "fight over"); if (g_rush_bar.plan && g_rush_bar.told + g_rush_bar.own) { N3SongWhy(&g_rush_bar, "the fight ended"); N3SongSay(&g_rush_bt, &g_rush_bar, now); Log("BOSS RUSH song: %s", g_rush_bar.say); } RushMovesFile(1);
        }
        InterlockedExchange(&g_rush_ki, 100); memset(g_rush_kiAt, 0, sizeof g_rush_kiAt);
        if (!on && InterlockedExchange(&g_rush_acq, 0) && NIOH3_CORE_HAS_V4(g_core) && g_core->svc_release) g_core->svc_release(N3_COMBAT_SVC, "Combat.rush");
        InterlockedExchange(&g_rush_live, 0); InterlockedExchange(&g_rush_pct, 100); InterlockedExchange(&g_rush_kind, 0);
        InterlockedExchange(&g_rush_toBoss, 100); InterlockedExchange(&g_rush_byBoss, 100); InterlockedExchange(&g_rush_gapOn, 0); g_rush_gapEnd = 0;
        InterlockedExchange64(&g_rush_lead, 0); InterlockedExchange64(&g_rush_struck, 0); InterlockedExchange(&g_rush_guard, 0); InterlockedExchange(&g_rush_slow, 0); g_rush_far = 0; InterlockedExchange64(&g_rush_midRow, 0); InterlockedExchange(&g_rush_wantBlow, 0); InterlockedExchange(&g_rush_tail, 0); InterlockedExchange(&g_rush_noStep, 0); g_rush_forced = -1; g_rush_pr.n = 0; g_rush_pr.plan = 0; if (g_tune_wait) CbTuneTake();
        InterlockedExchange(&g_rush_holdOn, 0); InterlockedExchange64(&g_rush_holdState, 0); InterlockedExchange(&g_rush_room, 0); memset(&g_rush_bar, 0, sizeof g_rush_bar); for (int i = 0; i < g_rush_moves.n; ++i) g_rush_moves.m[i].seen = 0;
        g_rush_press = 0; EaSetLead(-1, 0); RushCountdown(N3CD_FREE);
        N3BeatReset(&g_rush_bt, c.seed ^ (uint32_t)now);
        RushKiTick(0, N3R_NONE, 100);  // the boss Ki bar back to stock at once
        return;
    }
    if (paused != g_rush_paused) { g_rush_paused = paused; Log("BOSS RUSH speed: %s (game %s)", paused ? "held" : "running", paused ? "paused" : "resumed"); }
    if (paused) RushKiTick(1, g_rush_bt.shown, (int)g_rush_pct);  // the Ki bar colour holds with the event
    if (paused) return;  // the event and its speed stay as they are; the clock above does not move
    int hp = -1;  // lowest live boss HP % (enrage); unknown = no enrage
    { const int n = (int)g_ntg; for (int s = 0; s < n; ++s) if (g_tg[s].hm) { const int p = (int)(g_tg[s].hc * 100 / g_tg[s].hm); if (hp < 0 || p < hp) hp = p; } }
    const int was = g_rush_bt.kind, wasPct = (int)g_rush_pct, wasTimed = g_rush_bt.useTimed;
    uint64_t lead = 0; uint32_t leadChr = 0; EaAct ea; memset(&ea, 0, sizeof ea); N3BeatAct act; memset(&act, 0, sizeof act);  // the beat = the first live rush boss whose action can be read
    { const int n = (int)g_ntg; for (int s = 0; s < n && !act.ok; ++s) { EaAct x; if (!g_tg[s].hc || !EaActRead(g_tg[s].a, (int)g_ea_pct, &x)) continue;
        lead = g_tg[s].a; leadChr = g_tg[s].chr; act.ok = 1; act.attack = x.attack; act.row = RushRow(&x); act.hit = x.hit; act.end = x.end; act.react = x.react; act.link = x.link; act.rec = x.rec; act.down = RushDown(g_tg[s].K); act.broke = N3MotionKind(x.motion) == N3MO_BREAK; act.rising = N3MotionKind(x.motion) == N3MO_OTHER; act.busy = !x.attack && !(x.id < 0x10 || (x.id >= 0x3F0 && x.id < 0x400)); act.piece = g_rush_strung; act.shared = x.id >= 0x3FE && x.id < 0x4E20; act.nw = x.nw; memcpy(act.ws, x.ws, sizeof act.ws); memcpy(act.we, x.we, sizeof act.we); act.clock = x.frame; act.noMid = RushNoMid(lead, &x, &act); ea = x; } }  // from standing, walking and a plain step only
    if (hp == 0 && !act.ok) {   // he is dead: no time he was down, no attacks that cannot be read
        InterlockedExchange(&g_rush_holdOn, 0); InterlockedExchange(&g_rush_pct, 100); InterlockedExchange(&g_rush_kind, 0); InterlockedExchange(&g_rush_slow, 0); g_rush_press = 0; g_rush_roomAt = 0; EaSetLead(-1, 0); RushCountdown(N3CD_FREE); RushKiTick(1, N3R_NONE, 100); return;
    }
    RushMovesFile(0);
    N3BeatMove* const mv = act.attack ? N3BeatMoveOf(&g_rush_moves, act.row, RushMoveId(leadChr, ea.id)) : 0; const int ranAt = (int)g_rush_mvAt; g_rush_ranClock = g_rush_mvClock; g_rush_ranData = g_rush_mvData;
    if (mv) RushMoves(&act, &ea, mv, now);
    RushLock(&c, lead, &act, &ea); act.locked = g_rush_locked; g_rush_leaveCfg = &c; if (N3EvTuneOf(&c).press && act.attack && !act.nw && !act.react && act.hit > 0) { act.nw = 1; act.ws[0] = (short)act.hit; act.we[0] = (short)(act.end > act.ws[0] ? act.end : act.ws[0] + 6); }   // a blow the data does not show, as it was seen
    RushMayLeave(&act, &ea); RushFeintBegin(&c, &act, &ea, mv);
    const int played = RUSH_EVENTS ? RushEvent(&c, &act, &ea, mv, hp, lead, leadChr, now) : N3BeatStep(&c, &g_rush_bt, now, hp, &act), pct = g_rush_bt.heldTill ? g_rush_bt.tempo : played;  // a held start is no speed of its own for the log and the bar
    if (g_rush_bt.ranOn && g_rush_bt.ranFrom) for (int i = 0; i < g_rush_moves.n; ++i) if (g_rush_moves.m[i].row == g_rush_bt.ranFrom) { N3BeatMove* const m = &g_rush_moves.m[i]; N3BeatMoveRan(m, ranAt); Log("BOSS RUSH beat: his string went on from action %X at frame %d (%d times; past it %d times)", m->id ^ (leadChr * 2654435761u), ranAt, m->runs, m->stays); }
    RushPressTick(&c, &act, &ea, hp, lead, leadChr, now);
    InterlockedExchange64(&g_rush_lead, (LONG64)lead); InterlockedExchange(&g_rush_guard, N3BeatGuard(&g_rush_bt, now));
    InterlockedExchange(&g_rush_slow, RUSH_EVENTS ? g_rush_bt.evOn && (g_rush_bt.evKind == N3EV_SLOW || act.down) : N3BeatSlow(&g_rush_bt, act.down)); g_rush_far = (float)N3BeatFar(&g_rush_bt, hp);
    const int shown = g_rush_bt.shown;  // the colour comes a touch before the speed
    InterlockedExchange(&g_rush_pct, played); InterlockedExchange(&g_rush_kind, shown);
    if (!RUSH_EVENTS) RushBar(&c, &act, ea.id, mv, ranAt, hp, lead, leadChr, now);
    EaSetLead(g_rush_bt.lead, g_rush_bt.from); RushCountdown(g_rush_bt.cd == N3CD_DUE && act.attack && !(act.past > 0 || (!act.past && ((act.end > 0 && g_rush_bt.frames >= act.end) || (act.rec > 0 && g_rush_bt.frames >= act.rec)))) ? N3CD_FREE : g_rush_bt.cd);  // the pressure leads his follow-ups and his waits. While an attack can still hit his wait runs as the game has it: sent then, he picks the next one at once and drops this one half way (4E4E left at frame 12 of 59, 24 December 22:05:48)
    { uint64_t c0 = 0, m0 = 0; const uint64_t me = PlayerChar(); g_rush_press = N3BeatOn(&c) && me && ActorHp(me, &c0, &m0) && c0 ? (float)N3BeatPressure(&g_rush_bt) : 0.0f; }
    RushFeelTick(now, pct, &g_rush_bt, act.down || hp <= 0 || g_rush_bt.useTimed);
    RushKiTick(1, shown, pct);
    RushHpTick(&c, (DWORD)real);  // test11: real max HP (base-game x tier)
    InterlockedExchange(&g_rush_toBoss, g_rhp.act && g_rhp.comp > 0 ? g_rhp.comp : 100); InterlockedExchange(&g_rush_byBoss, c.dmgPct);  // the player's hits are only cut when the player set the boss's health over 100 %
    if (!g_rush_live) { for (int w = 0; w < 2; ++w) { g_rush_tally_n[w] = 0; g_rush_tally_raw[w] = 0; g_rush_tally_out[w] = 0; }
        InterlockedExchange(&g_rush_live, 1); Log("BOSS RUSH modifiers: live (boss HP %d %%, %ld rush boss(es), owner %s)", hp, g_ntg, g_rush_owner);
        Log("BOSS RUSH player damage multiplier x%d.%02d (1.00 = untouched; above 1.00 as arena level compensation or for less boss health, below it only when boss health is set over 100 %%; Practice DamageDealtPct untouched); boss damage %d %% (%s)",
            (int)g_rush_toBoss / 100, (int)g_rush_toBoss % 100, c.dmgPct, c.dmgPct != 100 || g_cb_hp_state == 1 ? "hit hook on, player hits tallied every 30 s" : "no hit hook, nothing changes a hit");
    }
    if (g_rush_bt.inited && !g_rush_bt.useTimed) RushHoldInstall();
    InterlockedExchange(&g_rush_ki, c.kiPct);
    const int reward = N3EvTuneOf(&c).press > 0;
    if ((c.kiPct != 100 || reward) && g_cb_ki_state != 1) CbKiInstall("Boss Rush boss Ki"); if (c.kiPct != 100) RushKiGive(c.kiPct);
    if (!N3RushSpeedStock(&c)) CbSpdInstall("Boss Rush speed events");
    if ((c.dmgPct != 100 || (g_rhp.act && g_rhp.comp > 0 && g_rhp.comp != 100) || reward) && g_cb_hp_state != 1) CbHpInstall("Boss Rush damage / arena level compensation");
    static ULONGLONG s_tallyAt; if (!s_tallyAt || s_tallyAt > now + 30000) s_tallyAt = now + 30000;  // first tick / clock restarted
    if (now >= s_tallyAt) { s_tallyAt = now + 30000; RushTallyLog("last 30 s"); }  // test13: raw vs applied while the fight runs
    const N3RushBeat* bt = &g_rush_bt;
    if (bt->useTimed != wasTimed)
        Log(bt->useTimed ? "BOSS RUSH rhythm: timed phases (this boss's attacks %s)" : "BOSS RUSH rhythm: back on the boss's attacks (%s)", bt->useTimed ? act.ok ? "do not show" : "cannot be read" : "an attack was read");
    if (bt->openBegan && InterlockedIncrement(&g_rush_logs) <= 1500)
        Log("BOSS RUSH opening: %d ms (%s; boss HP %d %%)", bt->openMs, N3BeatEndName(bt->why), hp);
    if (bt->newWave && InterlockedIncrement(&g_rush_logs) <= 1500) {
        if (bt->st.waves > 1) Log("BOSS RUSH wave %d over: planned %s, played %s, ended by %s, staggers in it %d, the opening was free for %.0f ms", bt->st.waves - 1, bt->prev, bt->prevPlayed,
                                  bt->prevWhy == N3BE_BREAK ? "a Ki break" : strchr(bt->prevPlayed, 'H') ? "his heavy attack" : "time", bt->prevStaggers, bt->openFree);
        Log("BOSS RUSH wave %d: %s%s (boss HP %d %%, heat %d, his pulse %d ms, harder by %d %%)", bt->st.waves, bt->seq, bt->desperate == 1 ? ", all in" : bt->storm ? ", straight at full speed" : bt->again ? ", a second rush follows" : "", hp, N3BeatHeat(&c, bt, hp), bt->pulse, (int)(100 * bt->rise));
    }
    if (!RUSH_EVENTS && bt->changed && InterlockedIncrement(&g_rush_logs) <= 1500) {
        if (bt->useTimed) Log("BOSS RUSH timed: %s -> %s, %d %% -> %d %% (boss HP %d %%)", N3RushKindName(was), N3RushKindName(bt->kind), wasPct, bt->target, hp);
        else Log("BOSS RUSH attack: %s, %s, %d %% all the way%s (pressure %.2f, action 0x%X, first hit frame %d = %d ms, last %d, own recovery until %d%s; held %d ms, beat %d ms, hit time from %s)", N3BeatLevelName(N3BeatLevel(bt)), N3BeatOffName(bt->off),
                 pct, bt->lead ? ", flows into the next" : "", N3BeatPressure(bt), RushActId(act.row), act.hit, bt->tempo ? bt->heldMs + (int)(act.hit / 0.0006 / bt->tempo) : 0, act.end, act.rec, act.link ? ", his string goes on" : "", bt->heldMs, bt->beatLen, mv && mv->hit ? "seen" : act.hit != ea.hit ? "his clock" : "data");
    }
}
// The boss the beat follows began another action since the last tick.
static int RushNewAction(void) {
    if (!g_rush_live || g_rush_paused || g_rush_bt.useTimed) return 0;
    const int n = (int)g_ntg; EaAct x;
    for (int s = 0; s < n; ++s) if (g_tg[s].hc && EaActRead(g_tg[s].a, (int)g_ea_pct, &x)) return (x.attack || x.react) && RushRow(&x) != g_rush_bt.row;
    return 0;
}
// Core tick (every frame): 20 Hz work, and at once when the boss starts an attack; loading = stock
static void CbRushTick(void) {
    if (!g_cb_ready) return;
    const DWORD now = GetTickCount();
    if (now - g_rush_t < 50 && !(g_rush_live && (g_rush_bt.heldTill || g_rush_bar.waiting || ((RUSH_EVENTS || g_rush_bar.on || g_rush_bt.open) && !g_rush_bt.useTimed && now - g_rush_t > 12))) && !RushNewAction()) return;  // a new attack gets its speed on its first frame
    g_rush_t = now;
    {   // arm the decide frame early (at stock) when Boss Rush asks for it: its own switch [BossRush] MoveCancel, published as Fight
        // Context N3CTX_RUSH_MOVE_CANCEL (shared/abi/bossrush_abi.h; 1 = arm). Unset (Boss Rush not loaded) or 0 = not armed early; a run
        // still arms it when it asks.
        static int s_armed, s_said0;
        if (!s_armed && NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_get) {
            const int64_t rmc = g_core->ctx_get(N3CTX_RUSH_MOVE_CANCEL, -1);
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
