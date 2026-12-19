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
static struct { uint64_t act, want, spawn, home; uint32_t chr; DWORD at; int checks, pct, revertLogged; } g_rhp;
static int RushHpWrite2(uint64_t a, uint64_t mx, uint64_t cu) {  // max HP = mx, current = cu; 1 = read back
    uint64_t st = 0, m = 0, c = 0; if (!Rd64(a + 0x3A0, &st) || !st) return 0;
    __try { *(volatile uint64_t*)(st + 0x50) = mx; *(volatile uint64_t*)(st + 0x58) = cu; m = *(volatile uint64_t*)(st + 0x50); c = *(volatile uint64_t*)(st + 0x58); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return m == mx && c == cu;
}
static int RushHpWrite(uint64_t a, uint64_t v) { return RushHpWrite2(a, v, v); }  // a fresh boss: max and current = v
static void RushHpTick(const N3RushCfg* c, DWORD now) {  // rush live: each new boss gets its base-game HP x the tier, checked at +1 s / +5 s
    for (int s = 0; s < N3T_SLOTS; ++s) {
        if (!g_bv_live[s].live || !g_bv_live[s].hm) continue;
        const uint64_t a = BvActor(s); if (!a) continue;
        if (a != g_rhp.act || g_bv_live[s].chr != g_rhp.chr) {  // a new boss (test8: the next boss can reuse the actor address)
            if (g_bv_live[s].hc != g_bv_live[s].hm) continue;  // only a fresh boss
            uint32_t mis = 0, mode = 0; uint8_t jr = 0; const int msOk = MsRead(&mis, &jr, &mode);
            const uint64_t home = msOk ? RushHomeHp(g_bv_live[s].chr, jr) : 0, spawn = g_bv_live[s].hm;
            const uint64_t want = N3RushHpTarget(spawn, home, c->hpPct);
            g_rhp.act = a; g_rhp.chr = g_bv_live[s].chr; g_rhp.spawn = spawn; g_rhp.home = home; g_rhp.want = want; g_rhp.at = now; g_rhp.checks = 0;
            g_rhp.pct = c->hpPct; g_rhp.revertLogged = 0;
            const int ok = want == spawn ? 1 : RushHpWrite(a, want);
            Log("BOSS RUSH boss spawned: slot %c chr %u max HP %llu as spawned (this arena's level), base-game %llu (%s, journey %u), health %d %% -> max HP %llu %s",
                'A' + s, g_bv_live[s].chr, (unsigned long long)spawn, (unsigned long long)(home ? home : spawn), home ? "learned in its own mission" : "NOT known yet: fight it once in its own mission",
                (unsigned)jr, c->hpPct, (unsigned long long)want, want == spawn ? "(unchanged)" : ok ? "(written)" : "(write FAILED: it keeps the game's HP; the player's hits are never scaled)");
            return;
        }
        if (a == g_rhp.act && c->hpPct != g_rhp.pct && g_bv_live[s].hc > 0) {  // test12: health % changed mid-fight: rescale, keep the HP fraction
            const uint64_t mx = g_bv_live[s].hm, cu = g_bv_live[s].hc;
            const uint64_t want = N3RushHpTarget(g_rhp.spawn, g_rhp.home, c->hpPct), nc = N3RushHpRescale(cu, mx, want);
            const int ok = RushHpWrite2(a, want, nc);
            Log("BOSS RUSH health %d %% -> %d %% mid-fight: slot %c chr %u HP %llu/%llu -> %llu/%llu (fraction kept) %s", g_rhp.pct, c->hpPct, 'A' + s, g_rhp.chr,
                (unsigned long long)cu, (unsigned long long)mx, (unsigned long long)nc, (unsigned long long)want, ok ? "(written)" : "(write FAILED)");
            g_rhp.pct = c->hpPct; g_rhp.want = want; g_rhp.at = now; g_rhp.checks = 0; g_rhp.revertLogged = 0;
            return;
        }
        if (a == g_rhp.act && g_rhp.want != g_rhp.spawn && !g_rhp.revertLogged && g_bv_live[s].hm != g_rhp.want) {  // test12: any later revert
            g_rhp.revertLogged = 1;  // test11 02:38:41.590 48433/48433 -> 02:38:43.619 45638/45692: the game put the spawned max back after a hit
            Log("BOSS RUSH max HP reverted by the game +%lu ms after the write: HP %llu/%llu, written max %llu (the spawned value is back)", now - g_rhp.at,
                (unsigned long long)g_bv_live[s].hc, (unsigned long long)g_bv_live[s].hm, (unsigned long long)g_rhp.want);
        }
        if (a == g_rhp.act && g_rhp.want != g_rhp.spawn && g_rhp.checks < 2 && now - g_rhp.at >= (g_rhp.checks ? 5000u : 1000u)) {
            ++g_rhp.checks;
            const uint64_t m = g_bv_live[s].hm;
            if (m != g_rhp.want)
                Log("BOSS RUSH max HP check +%lu ms: the game has %llu, not %llu: left as the game has it (the player's hits are never scaled)", now - g_rhp.at, (unsigned long long)m, (unsigned long long)g_rhp.want);
            else Log("BOSS RUSH max HP check +%lu ms: %llu holds", now - g_rhp.at, (unsigned long long)m);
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
    if (paused) RushKiTick(1, g_rush_st.kind, now >= g_rush_st.tempoAt, (int)g_rush_pct);  // the Ki bar colour holds with the event
    if (paused) return;  // the event and its speed stay as they are; the clock above does not move
    int hp = -1;  // lowest live boss HP % (enrage); unknown = no enrage
    for (int s = 0; s < N3T_SLOTS; ++s)
        if (g_bv_live[s].live && g_bv_live[s].hm) { const int p = (int)(g_bv_live[s].hc * 100 / g_bv_live[s].hm); if (hp < 0 || p < hp) hp = p; }
    const int was = g_rush_st.kind;
    const int pct = N3RushStep(&c, &g_rush_st, now, hp);
    InterlockedExchange(&g_rush_pct, pct); InterlockedExchange(&g_rush_kind, g_rush_st.kind);
    RushKiTick(1, g_rush_st.kind, now >= g_rush_st.tempoAt, pct);  // the boss Ki bar's colour follows the event (rush_kicolor_calc.h)
    RushHpTick(&c, (DWORD)real);  // test11: real max HP (base-game x tier)
    InterlockedExchange(&g_rush_toBoss, 100); InterlockedExchange(&g_rush_byBoss, c.dmgPct);  // user 02:24: the player's hits always 100 %
    if (!g_rush_live) { for (int w = 0; w < 2; ++w) { g_rush_tally_n[w] = 0; g_rush_tally_raw[w] = 0; g_rush_tally_out[w] = 0; }
        InterlockedExchange(&g_rush_live, 1); Log("BOSS RUSH modifiers: live (boss HP %d %%)", hp);
        Log("BOSS RUSH player damage multiplier 1.00: the player's hits on the boss are not scaled (to boss %d %%, Practice DamageDealtPct untouched); boss damage %d %% (%s)",
            (int)g_rush_toBoss, c.dmgPct, c.dmgPct != 100 || g_hpdmg_hooked ? "hit hook on, player hits tallied every 30 s" : "no hit hook, nothing changes a hit");
    }
    if (!N3RushSpeedStock(&c)) PstSpdHookInstall();
    if (c.dmgPct != 100 && !g_hpdmg_hooked) HpDmgHookInstall("Boss Rush health / damage");
    static ULONGLONG s_tallyAt; if (!s_tallyAt || s_tallyAt > now + 30000) s_tallyAt = now + 30000;  // first tick / clock restarted
    if (now >= s_tallyAt) { s_tallyAt = now + 30000; RushTallyLog("last 30 s"); }  // test13: raw vs applied while the fight runs, not only at its end
    if (g_rush_st.kind != was && InterlockedIncrement(&g_rush_logs) <= 200)
        Log("BOSS RUSH speed: %s -> %s, boss speed %d %% (boss HP %d %%)", N3RushKindName(was), N3RushKindName(g_rush_st.kind), pct, hp);
}
