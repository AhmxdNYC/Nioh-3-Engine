// ai_host.h - everything the AI overhaul takes from outside its own files, in one place:
//   Combat tool    hits (HP damage), the boss list          Bosses tool   set an enemy's HP
//   Summon service regular enemies: queue, state, removal   GameState     loading / mission redeal
//   Trips tool     is a mode of ours on ("session")         Core          hook ledger
//   game code     rvas.json (Grva / GrFn) and ai_sites.h
// A missing tool turns off what needs it (one log line); nothing here reads another mod's files or calls another mod.
#pragma once
#include "../../common/tool_bind.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/summon_abi.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../shared/abi/session_abi.h"
#include "../../shared/abi/runmind_abi.h"
#include "choices.h"
#include "ai_sites.h"
#define AI_TAG "EnemyAI"

// ---- small readers ----
static __attribute__((noinline)) uint32_t ActIdOf(uint64_t ctrl) {   // the action a controller runs: dword at [ctrl+0xE8]; 0xFFFF = none, 0xFFFFFFFF = unreadable
    uint64_t p = 0; if (!ctrl || !Rd64(ctrl + 0xE8, &p)) return 0xFFFFFFFFu; if (!p) return 0xFFFF;
    __try { return *(volatile uint32_t*)p; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; }
}
static int ActorHp(uint64_t a, uint64_t* cur, uint64_t* max) {   // Character::GetHpRate: [[actor+0x3A0]+0x58] / [+0x50]
    uint64_t h = 0; *cur = *max = 0; return a && Rd64(a + 0x3A0, &h) && h && Rd64(h + 0x58, cur) && Rd64(h + 0x50, max);
}
static int PlayerHp(uint64_t* cur, uint64_t* max) { return ActorHp(PlayerChar(), cur, max) && *max && *max <= 100000000ull && *cur <= *max; }
static int ActorTeam(uint64_t a) { uint64_t c = 0; uint32_t v = 0; return a && Rd64(a + 0xB0, &c) && c && GameRead32(c + 0x10, &v) ? (int)v : -999; }
// who stands at this address: character key + handle. The game reuses addresses, so state kept by pointer is checked against it
static uint64_t ActorWho(uint64_t a) { uint32_t k = 0, h = 0; return a && GameRead32(a, &k) && GameRead32(a + 4, &h) ? (uint64_t)(k >> 4) << 32 | h : 0; }
static uint32_t ActorHandle(uint64_t a) { uint32_t h = 0; return a && GameRead32(a + 4, &h) ? h : 0; }

// ---- tools ----
static const void* AiTool(const void* volatile* slot, const char* svc, uint32_t ver, uint32_t size, const char* dll, const char* without) {
    static volatile LONG told[6]; const N3SvcHeader* t = (const N3SvcHeader*)*slot;
    if (t) return t;
    t = (const N3SvcHeader*)N3ToolGet(svc, ver, dll);
    if (t && t->size < size) t = 0;
    if (t) { *slot = t; N3ToolAcquire(svc, AI_TAG, dll); return t; }
    const int k = svc[0] == 'c' ? 0 : svc[0] == 'b' ? 1 : !strcmp(svc, N3_SESSION_SVC) ? 4 : !strcmp(svc, N3_RUNMIND_SVC) ? 5 : svc[0] == 's' ? 2 : 3;
    if (!InterlockedExchange(&told[k], 1)) Log("AI overhaul: the %s service (version %u) is not there: %s", svc, ver, without);
    return 0;
}
static const void* volatile g_ai_cb; static const void* volatile g_ai_bs; static const void* volatile g_ai_sm; static const void* volatile g_ai_gs; static const void* volatile g_ai_ss; static const void* volatile g_ai_mn;
static const N3CombatApi* AiCombat(void) { return (const N3CombatApi*)AiTool(&g_ai_cb, N3_COMBAT_SVC, 3, sizeof(N3CombatApi), "Nioh3Combat", "the overhaul stays off (which enemies are bosses is not known)"); }
static const N3BossesApi* AiBosses(void) { return (const N3BossesApi*)AiTool(&g_ai_bs, N3_BOSSES_SVC, 3, (uint32_t)(offsetof(N3BossesApi, hp_set) + sizeof(void*)), N3_BOSSES_DLL, "the overhaul stays off (which enemies are bosses is not known)"); }
static const N3SummonApi* AiSummon(void) { return (const N3SummonApi*)AiTool(&g_ai_sm, N3_SUMMON_SVC, 2, sizeof(N3SummonApi), N3_BOSSES_DLL, "no extra enemies"); }
static const N3GameStateApi* AiGameState(void) { return (const N3GameStateApi*)AiTool(&g_ai_gs, N3_GAMESTATE_SVC, 1, (uint32_t)(offsetof(N3GameStateApi, stop_flags) + sizeof(void*)), "Nioh3GameState", "no extra enemies"); }

static const N3RunMindApi* AiMinds(void) { return (const N3RunMindApi*)AiTool(&g_ai_mn, N3_RUNMIND_SVC, 1, sizeof(N3RunMindApi), 0, "a Roguelike run cannot ask for smarter enemies"); }
static const N3SessionApi* AiModes(void) { return (const N3SessionApi*)AiTool(&g_ai_ss, N3_SESSION_SVC, 1, sizeof(N3SessionApi), 0, "no extra enemies and no ambushes (the Trips tool says whether a mode is on)"); }

// ---- GameState: the game's stop bytes, live. bit 0 = the mission deals its enemies anew, bit 2 = loading (rest, death, warp, reload) ----
#define AI_STOP_REDEAL 0x1
static int AiStop(void) { const N3GameStateApi* g = AiGameState(); return g ? g->stop_flags() : -1; }   // -1 = unknown
// time as the enemies live it: it goes on by 0.1 s a frame at the most. While a frame hangs nobody walks, so "he gets nowhere for 0.7 s" must not count it (ledge_tick.h, unstick_tick.h; 2026-12-26). Read by the game's AI too
static volatile LONG64 g_ai_play;
static ULONGLONG AiPlay(void) { return (ULONGLONG)g_ai_play; }
static void AiPlayTick(void) { static ULONGLONG t; const ULONGLONG n = GetTickCount64(), d = n - t; g_ai_play = t ? g_ai_play + (LONG64)(d > 100 ? 100 : d) : (LONG64)n; t = n; }
static int AiLoading(void) { const int f = AiStop(); return f >= 0 && (f & N3GS_STOP_LOADING); }
// ---- whose fight is it? Tools only, asked every 250 ms from the tick (ai_master.h) ----
static int g_ai_run;        // a Roguelike run is live (Combat run_info, also between its rooms): its enemies are its own, no extra ones and no second wind of ours
static N3RunMind g_ai_mind; static int g_ai_asked;   // a run says how its enemies are to fight (Combat tool, "runmind"): that counts while it is on, not the player's [AiMaster] rows
static int g_ai_tier;       // a boss with a difficulty is up (Combat mods_info: Boss Rush, One boss, Boss run; a full run that asks for smarter enemies only with its boss rhythm on): the overhaul keeps out
static int g_ai_mode = 1;   // a mode of ours is on, or nobody can say: no spawn of ours
static int AiSummonedBoss(void) {   // the Bosses tool: a boss a mod put there, coming or alive. The game's own (native) do not count
    const N3BossesApi* b = AiBosses(); if (!b) return 1; N3BossInfo l[24]; memset(l, 0, sizeof l); for (int i = 0; i < 24; ++i) l[i].size = sizeof l[i];
    const int n = b->slots(l, 24); for (int i = 0; i < n && i < 24; ++i) if (AiBossCounts(l[i].kind, l[i].state, l[i].owner)) return 1; return 0;
}
// A boss of the GAME makes the Training tool say "a mode is on" as well: it borrows him as its slot A ("NATIVE SLOT"), mode 1, active 2, for as long as he is loaded. That is not a mode, but it switched our spawns off for the
// whole land around him: in the greater Crucible of 2026-12-29 (13:00 to 13:18) only the groups decided in the first quarter of a second after each death had their adds, the rest had nobody, and once he was dead everybody
// came; the bosses of boss_swap.h and the Jailer Oni changed back and forth with it. A real session has bit 0 of active, a boss match of its own is held by match_held, a summoned boss is in the Bosses tool.
static int AiNative(int said, int boss) {
    const N3GameStateApi* g = AiGameState(); int32_t mode = 0, active = 0; if (said != N3SESSION_MODE || !g || !N3_SVC_HAS(g, N3GameStateApi, match_held_on) || !g->session_get || !g->match_held_on) return 0;
    const int fresh = g->session_get(&mode, &active) == 1; return AiNativeSaid(said, boss, fresh, active, g->match_held_on() != 0); }
static void AiOwners(void) {
    const N3CombatApi* c = AiCombat(); const N3SessionApi* s = AiModes(); N3RunInfo r; memset(&r, 0, sizeof r); r.size = sizeof r;
    const N3RunMindApi* q = AiMinds(); N3RunMind m; memset(&m, 0, sizeof m); m.size = sizeof m; const int asked = q && q->get(&m) == 1, rhythm = m.bossRhythm; m.bossRhythm = 0;
    if (asked != g_ai_asked || (asked && memcmp(&m, &g_ai_mind, sizeof m))) { if (asked) Log("AI overhaul: a run asks for %s: %d attackers, %d in a big fight, attack rate %d %%", m.on ? "smarter enemies" : "the game's own enemies", m.attackers, m.attackersBig, m.ratePct); else Log("AI overhaul: the run is over, your own settings count again"); }
    g_ai_mind = m; g_ai_asked = asked;
    const int run = asked || (c && N3_SVC_HAS(c, N3CombatApi, run_rule) && c->run_info(&r) == 1), tier = AiTierOf(c && c->mods_info(0, 0) == 1, asked, rhythm), boss = AiSummonedBoss(); int said = s ? s->on() : 0;
    if (AiNative(said, boss)) { static int told; if (!told++) Log("AI overhaul: the mode the Training tool speaks of is only a boss of the game: spawns stay on"); said = 0; }
    const int mode = !s || said || boss || run || tier;
    if (run != g_ai_run) Log("AI overhaul: Roguelike run %s", run ? "on: no extra enemies, ambushes or second wind of ours" : "over");
    if (tier != g_ai_tier) Log("AI overhaul: boss fight with a difficulty %s", tier ? "on: the overhaul keeps out" : "over");
    if (s && mode != g_ai_mode) Log("AI overhaul: %s (session %X, summoned boss %d)", mode ? "a mode is on: no extra enemies or ambushes" : "no mode is on: extra enemies and ambushes may come", said, boss);
    g_ai_run = run; g_ai_tier = tier; g_ai_mode = mode;
}
static int AiSession(void) { return g_ai_mode; }   // 1 = no spawn of ours now

// ---- Combat: enemies that are bosses of the fight now (bar on screen, summoned, registered) ----
// A boss that is not known to be one would be treated like a normal enemy (forced moves, squad rules): without the list the overhaul stays off.
static int AiKnowsBosses(void) { const N3CombatApi* c = AiCombat(); const N3BossesApi* b = AiBosses(); return c && b && (b->caps & N3_BOSSES_CAP_NATIVE); }
static int AiBossBars(uint64_t* out, int max) {
    const N3CombatApi* t = AiCombat(); N3CbBoss b[16]; int n = t ? t->boss_list(b, 16) : 0, k = 0;
    for (int i = 0; i < n && k < max; ++i) if (b[i].actor) out[k++] = b[i].actor;
    return k;
}
// ---- Combat: hits. Two callbacks for the whole overhaul, gated by the mod's own switch ----
static void PrOnHit(uint64_t victimHp, int raw, uint64_t attacker);   // pressure.h
static int SwDmgPct(uint64_t chr);                                    // secondwind.h
static void AiHitRaw(void* ctx, N3CbHpHit* h) { (void)ctx; if (h->flags & N3CB_HIT_ATK_PLAYER) PrOnHit(h->hp, h->raw, h->attacker); }
static void AiHitAdjust(void* ctx, N3CbHpHit* h) {   // a cursed enemy hits harder
    (void)ctx; if (h->dmg <= 0 || !(h->flags & N3CB_HIT_VIC_PLAYER) || !h->attacker || h->attacker == h->player) return;
    const int pc = SwDmgPct(h->attacker), d = h->dmg; if (pc == 100) return;
    h->dmg = (int)(((int64_t)d * pc + 99) / 100);
    static volatile LONG n; if (InterlockedIncrement(&n) <= 30) Log("SECONDWIND curse hit: %p hit the player for %d, scaled to %d (%d %%)", (void*)h->attacker, d, h->dmg, pc);
}
static void AiHitsWant(void) {   // from the tick: asks again while the game code is not ready
    static int added, done; static ULONGLONG last; const ULONGLONG now = GetTickCount64();
    if (done || now - last < 1000) return; last = now;
    const N3CombatApi* t = AiCombat(); if (!t) return;
    const uint32_t want = N3CB_CAP_HP | N3CB_CAP_ATTACKER, got = t->hooks_want(want, "Enemy AI (combo pressure, second wind)");
    if (got & N3CB_CAP_PENDING) return;
    done = 1; if ((got & want) != want) { Log("AI overhaul: the Combat tool has no hit hook on this game version: no combo pressure, no curse damage"); return; }
    if (!added) { added = 1; const int a = t->hp_add(N3CB_PRE, 100, AiHitRaw, 0, lg_flag(), AI_TAG), b = t->hp_add(N3CB_ADJUST, 100, AiHitAdjust, 0, lg_flag(), AI_TAG);
        if (a <= 0 || b <= 0) Log("AI overhaul: the Combat tool refused a hit callback (%d, %d)", a, b); }
}
static int AiHeal(uint64_t a) { const N3BossesApi* b = AiBosses(); const uint32_t h = ActorHandle(a); return b && h && b->hp_set(h, 1000) == 1; }

// ---- forced move: the game's own SetActionID 66C4A8(ctrl, id, mode, blend frames). Mode 2 with 8 frames blends into the move; mode 0 / 0.0
// snaps the pose to its first frame (the game's own calls use mode 2 and 3..12 frames). RxForce (reactions.h) is the only caller. ----
static void AiForce(uint64_t ctrl, uint32_t id) { ((void (*)(uint64_t, uint64_t, uint64_t, float))GrFn(0x66C4A8))(ctrl, id, 2, 8.0f); }

#include "ai_hook.h"

// ---- Summon service: one enemy at a time (elite.h plans, the tool builds). AiSpawn queues; AiSpawnPoll reports the handle as soon as the
// game took it, then watches the last ones for a fall through the floor (the tool has deleted those already). ----
static int g_ai_ids[96], g_ai_idw;   // everybody of ours the game took since the last load or rest (as many as the tool keeps)
enum { AI_NSP = 48 };   // so many may be on the way at once: one that has no place yet is watched for 2 s, and ten others come in a second
static struct { int id; uint32_t h; ULONGLONG t; } g_ai_sp[AI_NSP]; static int g_ai_spw, g_ai_cur, g_ai_noplace;   // g_ai_cur: the id being built, 0 = none; g_ai_noplace: the one fell() is told about never got a place in the world (he did not fall)
static int AiSpawn(uint32_t chr, const float p[3], float yaw) {
    const N3SummonApi* s = AiSummon(); N3EnemyReq r; int id = 0; if (!s || g_ai_cur) return 0;
    memset(&r, 0, sizeof r); r.size = sizeof r; r.chr = chr; r.flags = N3_EF_FLOOR; memcpy(r.pos, p, 12); r.yaw = yaw; snprintf(r.owner, sizeof r.owner, "%s", AI_TAG);
    if (s->enemy_queue(&r, 1, &id) != 1) { static ULONGLONG t; const ULONGLONG now = GetTickCount64(); if (now - t > 10000) { char w[120] = ""; t = now; s->last_why(w, sizeof w); Log("SPAWN %u refused: %s", chr, w); } return 0; }
    g_ai_cur = id; return id;
}
static void AiSpawnPoll(void (*done)(uint32_t handle, uint32_t owner), void (*fell)(uint32_t handle)) {
    const N3SummonApi* s = AiSummon(); if (!s) return;
    if (g_ai_cur) {
        N3EnemyInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; const int ok = s->enemy_info(g_ai_cur, &i);
        if (ok && i.handle) { const int k = g_ai_spw++ % AI_NSP; g_ai_sp[k].id = g_ai_cur; g_ai_sp[k].h = i.handle; g_ai_sp[k].t = GetTickCount64(); g_ai_ids[g_ai_idw++ % 96] = g_ai_cur; g_ai_cur = 0; done(i.handle, i.owner_placement); }
        else if (!ok || i.state != N3_BS_LOADING) { g_ai_cur = 0; done(0, 0); }
    }
    for (int k = 0; k < AI_NSP; ++k) if (g_ai_sp[k].id) {
        N3EnemyInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; const int ok = s->enemy_info(g_ai_sp[k].id, &i);
        if (ok && i.state == N3_BS_FAILED && i.why == N3_EW_FELL) { g_ai_sp[k].id = 0; g_ai_noplace = i.y == 0.0f; fell(g_ai_sp[k].h); g_ai_noplace = 0; }
        else if (!ok || GetTickCount64() - g_ai_sp[k].t > 9000) g_ai_sp[k].id = 0;   // 4 s to appear + 3 s on the floor
    }
}
static void AiSpawnDrop(void) { const N3SummonApi* s = AiSummon(); g_ai_cur = 0; memset(g_ai_sp, 0, sizeof g_ai_sp); if (s) s->enemy_cancel(AI_TAG, 0); }

// A rest does not take all of ours (2026-12-23: in 4 of 8 rests one of them lived on, at 20:03 through two rests in a row). Who is still there goes, or every rest would put new ones beside him.
// Only the character we made: the game may have given the handle to somebody else by now. Returns how many
// Somebody who has turned into somebody else since is still ours (user 2026-12-26 21:44: a Yoki, 22:02 a grown Gaki, neither ever went away again): the game builds the new body with the
// SAME handle and another character (exe+22DC12C); whom he began as stands behind the enemy flag (+AB98), and the game itself compares the two to know who has turned.
// The rule itself: rest.h AiOurs.
static int AiOurs(uint32_t key, uint32_t began, uint32_t chr);   // rest.h
static int AiSpawnSweep(void) {
    const N3SummonApi* s = AiSummon(); int n = 0;
    for (int k = 0; k < 96; ++k) { const int id = g_ai_ids[k]; g_ai_ids[k] = 0; if (!s || !id) continue; N3EnemyInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; uint32_t key = 0;
        if (!s->enemy_info(id, &i) || (i.state != N3_BS_LOADING && i.state != N3_BS_ALIVE)) continue; uint32_t began = 0; if (i.actor && OFF_ENEMYFLAG) GameRead32(i.actor + OFF_ENEMYFLAG + 4, &began); if (i.actor && (!GameRead32(i.actor, &key) || !AiOurs(key, began, i.chr))) continue;
        n += s->enemy_remove(id) == 1; }
    return n;
}
// one of ours by his handle. 1 = he goes
static int AiTake(uint32_t h) { const N3SummonApi* s = AiSummon(); if (s) for (int k = 0; k < 96; ++k) { const int id = g_ai_ids[k]; if (!id) continue; N3EnemyInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; if (s->enemy_info(id, &i) && i.handle == h && i.state == N3_BS_ALIVE) { g_ai_ids[k] = 0; return s->enemy_remove(id) == 1; } } return 0; }
static void AiRemoveAll(void) { AiSpawnDrop(); const int k = AiSpawnSweep(); Log("SPAWN %d enemies of ours are taken away", k); }   // online.h: somebody joins

// the camera's yaw in degrees (common/boss_spawn.h N3CamYawDeg): camera 20A914(0), yaw getter 356018. 0 = no camera or not found
static __attribute__((noinline)) float AiCamYaw(void) {
    const uint32_t a = Grva(0x20A914), b = Grva(0x356018); if (!a || !b) return 0; void* c = ((void* (*)(int))(B + a))(0);
    return c ? ((float (*)(void*))(B + b))(c) * 57.2957764f : 0;
}

// ---- files: next to this DLL ----
static void AiPath(char* out, size_t n, const char* file) { snprintf(out, n, "%s\\%s", g_ea_self, file); }
