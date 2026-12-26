// ai_host.h - everything the AI overhaul takes from outside its own files, in one place:
//   Combat tool    hits (HP damage), the boss list          Bosses tool   set an enemy's HP
//   Summon service regular enemies: queue, state, removal   GameState     loading / mission redeal
//   Core           hook ledger, training.active             game code     rvas.json (Grva / GrFn) and ai_sites.h
// A missing tool turns off what needs it (one log line); nothing here reads another mod's files or calls another mod.
#pragma once
#include "../../common/tool_bind.h"
#include "../../shared/abi/bosses_abi.h"
#include "../../shared/abi/summon_abi.h"
#include "../../shared/abi/gamestate_abi.h"
#include "../../shared/session_ctx.h"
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
    static volatile LONG told[4]; const N3SvcHeader* t = (const N3SvcHeader*)*slot;
    if (t) return t;
    t = (const N3SvcHeader*)N3ToolGet(svc, ver, dll);
    if (t && t->size < size) t = 0;
    if (t) { *slot = t; N3ToolAcquire(svc, AI_TAG, dll); return t; }
    const int k = svc[0] == 'c' ? 0 : svc[0] == 'b' ? 1 : svc[0] == 's' ? 2 : 3;
    if (!InterlockedExchange(&told[k], 1)) Log("AI overhaul: the %s service (version %u) is not there: %s", svc, ver, without);
    return 0;
}
static const void* volatile g_ai_cb; static const void* volatile g_ai_bs; static const void* volatile g_ai_sm; static const void* volatile g_ai_gs;
static const N3CombatApi* AiCombat(void) { return (const N3CombatApi*)AiTool(&g_ai_cb, N3_COMBAT_SVC, 3, sizeof(N3CombatApi), "Nioh3Combat", "the overhaul stays off (which enemies are bosses is not known)"); }
static const N3BossesApi* AiBosses(void) { return (const N3BossesApi*)AiTool(&g_ai_bs, N3_BOSSES_SVC, 3, (uint32_t)(offsetof(N3BossesApi, hp_set) + sizeof(void*)), N3_BOSSES_DLL, "the overhaul stays off (which enemies are bosses is not known)"); }
static const N3SummonApi* AiSummon(void) { return (const N3SummonApi*)AiTool(&g_ai_sm, N3_SUMMON_SVC, 2, sizeof(N3SummonApi), N3_BOSSES_DLL, "no extra enemies"); }
static const N3GameStateApi* AiGameState(void) { return (const N3GameStateApi*)AiTool(&g_ai_gs, N3_GAMESTATE_SVC, 1, sizeof(N3GameStateApi), "Nioh3GameState", "no extra enemies"); }

// ---- GameState: the game's stop bytes, live. bit 0 = the mission deals its enemies anew, bit 2 = loading (rest, death, warp, reload) ----
#define AI_STOP_REDEAL 0x1
static int AiStop(void) { const N3GameStateApi* g = AiGameState(); return g ? g->stop_flags() : -1; }   // -1 = unknown
// time as the enemies live it: it goes on by 0.1 s a frame at the most. While a frame hangs nobody walks, so "he gets nowhere for 0.7 s" must not count it (ledge_tick.h, unstick_tick.h; 2026-12-26). Read by the game's AI too
static volatile LONG64 g_ai_play;
static ULONGLONG AiPlay(void) { return (ULONGLONG)g_ai_play; }
static void AiPlayTick(void) { static ULONGLONG t; const ULONGLONG n = GetTickCount64(), d = n - t; g_ai_play = t ? g_ai_play + (LONG64)(d > 100 ? 100 : d) : (LONG64)n; t = n; }
static int AiLoading(void) { const int f = AiStop(); return f >= 0 && (f & N3GS_STOP_LOADING); }
// a Training / Boss Match session runs (Core ctx key, session_ctx.h): no spawn of ours in it
static int AiSession(void) {
    const Nioh3CoreApi* c = N3ToolCore(); int mode = -1, act = -1; if (!c || !c->ctx_get) return 0;
    N3SessRead(c->ctx_get(N3CTX_TR_BEAT, 0), c->ctx_get(N3CTX_SESSION_MODE, 0), c->ctx_get(N3CTX_TR_ACTIVE, 0), GetTickCount64(), &mode, &act);
    return mode > 0 || act > 0;
}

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

// ---- hooks: shared/hookchain.h (another mod may hook the same place before or after us), claimed in Core's ledger first ----
// site: the address in this game; stock[nstock]: the bytes expected there; nhead (5..16): whole instructions without a relative operand.
static int AiHookAt(void** slot, uint64_t site, const uint8_t* stock, int nstock, int nhead, void* detour, const char* what) {
    uint8_t* s = (uint8_t*)site; uint8_t* stub = 0; uintptr_t prev = 0, fd = 0; int chained = 0, rc = HC_FOREIGN; const Nioh3CoreApi* c = N3ToolCore();
    *slot = 0; if (site < B + HOOK_MIN_RVA) { Log("%s: not found on this game version, stays stock", what); return 0; }
    { const int same = !memcmp(s, stock, (size_t)nhead); const unsigned jl = same ? 0 : HcForeignJump(s, s, &fd); int ok = same || jl;
      for (int i = (int)jl > nhead ? (int)jl : nhead; ok && i < nstock; ++i) ok = s[i] == stock[i] || (jl && s[i] == 0x90);   // an earlier hook (the [BossAI] ones too) may pad the head it replaced
      if (!ok) { Log("%s: the game code there is not what it should be, stays stock", what); return 0; } }
    if (c && !c->hook_claim(site, (uint32_t)nhead, AI_TAG)) { const char* o = c->hook_owner(site); Log("%s: this place belongs to %s, stays stock", what, o ? o : "another mod"); return 0; }
    if ((stub = HcNearPage(s, 0x1000)) != 0) {
        HookChainCtx x = {s, stub + 32, nhead, slot}; const uint64_t d = (uint64_t)detour;
        stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &d, 8);   // jmp [rip+0] -> detour
        rc = HcChainHead(s, stock, (unsigned)nhead, (uintptr_t)stub, HookChainBack, &x, &chained, &prev);
    } else rc = HC_RANGE;
    if (rc != HC_OK) { *slot = 0; if (stub) VirtualFree(stub, 0, MEM_RELEASE); Log("%s: hook refused (%d), stays stock", what, rc); return 0; }
    Log("%s: hooked at exe+%llX%s", what, (unsigned long long)(site - B), chained ? " (behind another mod's hook)" : ""); return 1;
}
#define AI_HOOK(slot, site, stock, nhead, detour, what) AiHookAt((void**)&(slot), (uint64_t)(site), (stock), (int)sizeof(stock), (nhead), (void*)(detour), (what))
// one call instruction (E8 rel32) in the game: make it call detour; *slot = what it called
static void AiCallPublish(void* ctx, uintptr_t prev) { *(void* volatile*)ctx = (void*)prev; MemoryBarrier(); }
static int AiHookCall(void** slot, uint8_t* site, void* detour, const char* what) {
    const Nioh3CoreApi* c = N3ToolCore(); uint8_t* stub = 0; uintptr_t prev = 0; int rc = HC_RANGE; const uint64_t d = (uint64_t)detour;
    if (site[0] != 0xE8) { Log("%s: no call there, stays stock", what); return 0; }
    if (c && !c->hook_claim((uint64_t)site, 5, AI_TAG)) { Log("%s: this place belongs to another mod, stays stock", what); return 0; }
    if ((stub = HcNearPage(site, 0x1000)) != 0) { stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &d, 8);
        FlushInstructionCache(GetCurrentProcess(), stub, 14); rc = HcChainCall(site, (uintptr_t)stub, AiCallPublish, slot, &prev); }
    if (rc != HC_OK) { Log("%s: hook refused (%d), stays stock", what, rc); if (stub) VirtualFree(stub, 0, MEM_RELEASE); return 0; }
    return 1;
}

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
static int AiSpawnSweep(void) {
    const N3SummonApi* s = AiSummon(); int n = 0;
    for (int k = 0; k < 96; ++k) { const int id = g_ai_ids[k]; g_ai_ids[k] = 0; if (!s || !id) continue; N3EnemyInfo i; memset(&i, 0, sizeof i); i.size = sizeof i; uint32_t key = 0;
        if (!s->enemy_info(id, &i) || (i.state != N3_BS_LOADING && i.state != N3_BS_ALIVE)) continue; if (i.actor && (!GameRead32(i.actor, &key) || key >> 4 != i.chr)) continue;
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
