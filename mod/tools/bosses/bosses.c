// Nioh3Bosses.dll - the Bosses tool (tools plan 3.3, batch A2): one DLL, two Core v4 services.
//   "bosses" v5 (shared/abi/bosses_abi.h): the boss registry (spawned, registered and native HUD bosses), event counters, the boss HP
//              bar, and the FindWrapper 135B78 hook (owned here; Training and others add resolvers instead of patching it).
//   "summon" v3 (shared/abi/summon_abi.h): spawn a catalogued boss where the player is (no mission load) and remove it again; queue
//              regular enemies in groups and count them, and repeat a Picture Scroll's own waves (enemies_*.h).
// Hidden tool: Mods\Tools\Bosses\ (manifest Tool=1), loaded first and always; no Mods-page row, no settings tab. Dormant until a mod
// uses it: no hook and no tick until the first acquire / spawn / bar / resolver. Every address by byte pattern (common/gamerva.h,
// rvas_gen.h; any game version); a missing one clears that capability bit and the users say "not on this game version".
// Logic: bosses_calc.h (tests/bosses_calc_test.c). Game side: bosses_game.h. Log: Mods\Tools\Bosses\Nioh3Bosses.log (BOSSES prefix).
// Exports: Nioh3Mod_Init (publishes the services), Nioh3Tool_GetService / Nioh3Tool_Acquire / Nioh3Tool_Release (the same tables
// for a Core older than v4; common/tool_bind.h).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
#include "../../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Bosses"
#include "../../common/mod_base.h"
#include "../../common/site_hooks.h"
#include "../../common/game_read.h"
#include "../../common/game_readers.h"
#include "../../common/boss_spawn.h"
#include "../../common/boss_gauge.h"
#include "../../common/boss_hud_read.h"
#include "../../common/dlc_read.h"
#include "../../common/chr_present.h"  // is this character in the running game
#include "../../shared/n3modules.h"
#include "../../shared/pattern_skip.h"
#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/n3svc.h"
#include "bosses_game.h"
#include "../../shared/n3abort.h"

static N3BossesApi g_bosses_api;
static N3SummonApi g_summon_api;
static void BsCapsSet(void);

// ---- the game-thread tick: Core v4 tick_add, else the pump chain at 56529C (as Jumpscare) ----
typedef uint64_t (*BsPumpFn)(uint64_t, uint64_t, uint64_t, uint64_t);
static BsPumpFn o_bs_pump;
static uint64_t h_bs_pump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    __try { BsTickCb(0); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("BOSSES tick exception %08lX", GetExceptionCode()); }
    return o_bs_pump(c, d, r8, r9);
}
static void BsPumpPublish(void* ctx, uintptr_t prev) { (void)ctx; o_bs_pump = (BsPumpFn)prev; }
static volatile LONG g_tickState;  // 0 none, 1 ticking, -1 refused
static int BsEnsureTick(void) {
    static SRWLOCK lk = SRWLOCK_INIT;
    if (g_tickState) return g_tickState == 1;
    AcquireSRWLockExclusive(&lk);
    if (!g_tickState) {
        int ok = 0;
        if (g_core) {
            ok = g_core->tick_add(40, BsTickCb, 0, 0, "Bosses") > 0;
            Log("BOSSES tick: Core tick %s (state %d)", ok ? "added" : "REFUSED", g_core->tick_state());
        } else if (g_ready) {
            uintptr_t prev = 0; int siteByte = 0; uint8_t* stub = 0;
            const int r = N3PumpChain((void*)h_bs_pump, BsPumpPublish, 0, &prev, &siteByte, &stub);
            ok = r == HC_OK;
            Log("BOSSES tick: no v4 Core, pump 56529C chained directly: %s (%d)", ok ? "ok" : "FAILED", r);
        }
        if (g_core || g_ready) InterlockedExchange(&g_tickState, ok ? 1 : -1);
    }
    ReleaseSRWLockExclusive(&lk);
    return g_tickState == 1;
}
// refs > 0 on either service: the tick runs (the watcher's thread or an API caller)
static volatile LONG g_refsB, g_refsS;
static void BsWatch(void* ctx, int refs) {
    volatile LONG* r = (volatile LONG*)ctx;
    InterlockedExchange(r, refs);
    if (refs > 0) BsEnsureTick();
}

// ---- "bosses" functions ----
static int BsSlots(N3BossInfo* out, int max) {
    int n = 0;
    if (!out || max <= 0) return 0;
    AcquireSRWLockShared(&g_bsLock);
    for (int i = 0; i < BS_MAX && n < max; ++i) if (g_bs.s[i].id && g_bs.s[i].state != N3_BS_FREE) { out[n].size = out[n].size ? out[n].size : (uint32_t)sizeof(N3BossInfo); BsInfoFill(&g_bs.s[i], &out[n]); ++n; }
    for (int i = 0; i < g_nnat && n < max; ++i) {
        BsSlot t; memset(&t, 0, sizeof t);
        t.id = g_nat[i].id; t.kind = N3_BK_NATIVE; t.state = g_nat[i].state; t.actor = g_nat[i].actor; t.handle = g_nat[i].gid; t.hp = g_nat[i].hp; t.hpMax = g_nat[i].hpMax;
        out[n].size = out[n].size ? out[n].size : (uint32_t)sizeof(N3BossInfo); BsInfoFill(&t, &out[n]); ++n;
    }
    ReleaseSRWLockShared(&g_bsLock);
    return n;
}
static int BsSlotInfo(int slot, N3BossInfo* out) {
    N3BossInfo tmp[BS_MAX + BS_NATIVE_MAX]; int n, i;
    if (!out) return 0;
    for (i = 0; i < BS_MAX + BS_NATIVE_MAX; ++i) tmp[i].size = sizeof(N3BossInfo);
    n = BsSlots(tmp, BS_MAX + BS_NATIVE_MAX);
    for (i = 0; i < n; ++i) if (tmp[i].slot == slot) { const uint32_t sz = out->size && out->size < sizeof(N3BossInfo) ? out->size : (uint32_t)sizeof(N3BossInfo); memcpy(out, &tmp[i], sz); out->size = sz; return 1; }
    return 0;
}
static int BsSlotAdd(uint32_t handle, uint32_t chr, const char* owner) {
    int id = 0;
    if (!handle) return 0;
    BsEnsureTick();
    AcquireSRWLockExclusive(&g_bsLock);
    for (int i = 0; i < BS_MAX && !id; ++i) if (g_bs.s[i].id && g_bs.s[i].kind == N3_BK_EXTERNAL && g_bs.s[i].handle == handle && BsLive(&g_bs.s[i])) { id = g_bs.s[i].id; BsRegister(&g_bs.s[i], handle, chr, GetTickCount64()); }
    if (!id) {
        BsSlot* s = BsAlloc(&g_bs, N3_BK_EXTERNAL, owner);
        if (s) { BsRegister(s, handle, chr, GetTickCount64()); g_bs.ev[N3_BEV_SPAWNED]++; BsEmit(N3_BEV_SPAWNED, s->id); id = s->id; }
    }
    ReleaseSRWLockExclusive(&g_bsLock);
    if (id) Log("BOSSES slot %d registered by %s: handle 0x%X chr %u", id, owner ? owner : "?", handle, chr);
    return id;
}
static int BsSlotDrop(int slot) {
    int ok = 0;
    AcquireSRWLockExclusive(&g_bsLock);
    BsSlot* s = BsFind(&g_bs, slot);
    if (s && s->kind == N3_BK_EXTERNAL) { if (g_bar.slot == slot) BsBarHide("slot dropped"); s->state = N3_BS_GONE; s->goneAt = GetTickCount64(); ok = 1; }
    ReleaseSRWLockExclusive(&g_bsLock);
    return ok;
}
static uint32_t BsCounter(int kind) { return kind > 0 && kind < N3_BEV_KINDS ? (uint32_t)InterlockedCompareExchange((volatile LONG*)&g_bs.ev[kind], 0, 0) : 0u; }
static int BsOnEvent(N3BossEventFn fn, void* ctx, const char* owner) {
    if (!fn) return 0;
    const LONG n = g_nsub;
    if (n >= 8) return 0;
    g_sub[n].ctx = ctx; snprintf(g_sub[n].tag, sizeof g_sub[n].tag, "%s", owner ? owner : "");
    g_sub[n].fn = fn; MemoryBarrier(); InterlockedIncrement(&g_nsub);
    BsEnsureTick();
    return (int)n + 1;
}
static void BsOffEvent(int h) { if (h > 0 && h <= 8) g_sub[h - 1].fn = 0; }
static int BsBarShow(int slot) {
    int ok = 0;
    { const int fw = BsFwInstall(); BsCapsSet(); if (!fw) return 0; }
    BsEnsureTick();
    AcquireSRWLockExclusive(&g_bsLock);
    BsSlot* s = BsFind(&g_bs, slot);
    if (s && BsLive(s)) { s->bar = 1; if (s->state == N3_BS_ALIVE) BsBarRequest(s); ok = 1; }
    ReleaseSRWLockExclusive(&g_bsLock);
    return ok;
}
static int BsBarHideApi(int slot) {
    int ok = 0;
    AcquireSRWLockExclusive(&g_bsLock);
    BsSlot* s = BsFind(&g_bs, slot);
    if (s) { s->bar = 0; if (g_bar.slot == slot) { g_bar.pending = 0; if (g_bar.shown) g_bar.slot = -slot; } ok = 1; }  // the tick hides it (slot no longer matches)
    ReleaseSRWLockExclusive(&g_bsLock);
    return ok;
}
static int BsFwAdd(N3FwResolveFn fn, const char* owner) {
    if (!fn) return 0;
    { const int fw = BsFwInstall(); BsCapsSet(); if (!fw) return 0; }
    const LONG n = g_nfwr;
    for (LONG i = 0; i < n; ++i) if (g_fwr[i] == fn) return 1;
    if (n >= 4) return 0;
    snprintf(g_fwrTag[n], sizeof g_fwrTag[n], "%s", owner ? owner : "");
    g_fwr[n] = fn; MemoryBarrier(); InterlockedIncrement(&g_nfwr);
    Log("BOSSES FindWrapper resolver added by %s", owner ? owner : "?");
    return 1;
}

// ---- "summon" functions ----
static uint32_t SmChrOf(uint32_t id, uint32_t flags) { return BsCatChr(&g_cat, id, (flags & N3_SP_BY_CHR) != 0); }
static int SmCanWhy(uint32_t id, uint32_t flags, char* why, int cap) {
    const char* w = 0; char t[96]; int bl;
    if (!g_ready) w = "the game code is not ready yet";
    else if (!g_spawnOk) w = "boss summon is not available on this game version";
    else if (!(flags & N3_SP_BY_CHR) && !g_catOk) w = "the boss table (Nioh3Bosses.tsv) is missing";
    else if (!SmChrOf(id, flags)) { snprintf(t, sizeof t, "%s 0x%X is not a summonable boss", flags & N3_SP_BY_CHR ? "character" : "mission", id); w = t; }
    else if ((bl = BsDlcLocked(id, (flags & N3_SP_BY_CHR) != 0)) != 0) w = N3BlockWhy(bl);
    if (why && cap > 0) snprintf(why, (size_t)cap, "%s", w ? w : "");
    return !w;
}
static int SmCan(uint32_t id, uint32_t flags, char* why, int cap) { return SmCanWhy(id, flags, why, cap); }
static int SmSpawn(const N3SpawnReq* rq) {
    char why[128]; int id = 0;
    if (!rq || rq->size < offsetof(N3SpawnReq, owner) + sizeof rq->owner) { BsWhySet("bad spawn request"); return 0; }
    if (!SmCanWhy(rq->id, rq->flags, why, sizeof why)) { BsWhySet("%s", why); Log("BOSSES spawn 0x%X (%s) refused: %s", rq->id, rq->owner, why); return 0; }
    if (!BsEnsureTick()) { BsWhySet("no game-thread tick on this game version"); return 0; }
    AcquireSRWLockExclusive(&g_bsLock);
    BsSlot* s = BsAlloc(&g_bs, N3_BK_SPAWNED, rq->owner);
    if (s) {
        s->chr = SmChrOf(rq->id, rq->flags); s->mission = rq->flags & N3_SP_BY_CHR ? 0 : rq->id; s->flags = rq->flags;
        memcpy(s->pos, rq->pos, sizeof s->pos); s->yaw = rq->yaw; s->dist = rq->dist; s->t0 = GetTickCount64();
        id = s->id;
    }
    ReleaseSRWLockExclusive(&g_bsLock);
    if (!id) { BsWhySet("%d bosses are tracked already (remove some first)", BS_MAX); return 0; }
    if (rq->flags & N3_SP_BAR) BsFwInstall();
    Log("BOSSES spawn queued by %.16s: slot %d, %s 0x%X -> chr %u (%s)%s", rq->owner, id, rq->flags & N3_SP_BY_CHR ? "character" : "mission", rq->id, SmChrOf(rq->id, rq->flags),
        BsCatName(&g_cat, SmChrOf(rq->id, rq->flags)), rq->flags & N3_SP_AT ? " at a given pose" : " in front of the camera");
    return id;
}
static int SmDespawn(int slot, int fade) {
    int ok = 0;
    AcquireSRWLockExclusive(&g_bsLock);
    BsSlot* s = BsFind(&g_bs, slot);
    if (s && s->kind == N3_BK_SPAWNED && BsLive(s)) { s->despawn = 1; s->fade = fade != 0; ok = 1; }
    ReleaseSRWLockExclusive(&g_bsLock);
    return ok;
}
static int SmDespawnOwner(const char* owner, int fade) {
    int n = 0;
    if (!owner) return 0;
    AcquireSRWLockExclusive(&g_bsLock);
    for (int i = 0; i < BS_MAX; ++i) {
        BsSlot* s = &g_bs.s[i];
        if (s->id && s->kind == N3_BK_SPAWNED && BsLive(s) && !strncmp(s->tag, owner, sizeof s->tag)) { s->despawn = 1; s->fade = fade != 0; ++n; }
    }
    ReleaseSRWLockExclusive(&g_bsLock);
    if (n) Log("BOSSES despawn of every %s boss: %d queued", owner, n);
    return n;
}
static int SmLastWhy(char* out, int cap) {
    int n;
    if (!out || cap <= 0) return 0;
    AcquireSRWLockShared(&g_whyLock); n = snprintf(out, (size_t)cap, "%s", g_why); ReleaseSRWLockShared(&g_whyLock);
    return n < 0 ? 0 : n;
}

// summon v2: regular enemies (enemies_calc.h, enemies_game.h); v3: groups
static int SmEnemyQueue(const N3EnemyReq* r, int n, int* ids) {
    int k;
    if (!g_ready || !g_spawnOk) { BsWhySet("%s", g_ready ? "enemy spawns are not available on this game version" : "the game code is not ready yet"); return 0; }
    for (int i = 0; r && i < n; ++i) if (N3ChrDlcBlock(r[i].chr)) {  // the group comes whole or not at all
        BsWhySet("%s", N3BlockWhy(N3_BLOCK_NOT_OWNED)); Log("BOSSES enemies of %.15s refused: chr %u is from a DLC that is not owned", r[i].owner, r[i].chr); return 0;
    }
    if (!BsEnsureTick()) { BsWhySet("no game-thread tick on this game version"); return 0; }
    AcquireSRWLockExclusive(&g_bsLock);
    k = EnAsk(r, n, ids, GetTickCount64());
    ReleaseSRWLockExclusive(&g_bsLock);
    if (!k) BsWhySet("bad enemy request, or %d enemies are tracked already", EN_MAX);
    return k;
}
static int SmEnemyInfo(int id, N3EnemyInfo* out) {
    int ok = 0;
    if (!out) return 0;
    AcquireSRWLockShared(&g_bsLock);
    { const EnSlot* s = EnFind(&g_en, id); if (s) { EnInfoFill(s, out); ok = 1; } }
    ReleaseSRWLockShared(&g_bsLock);
    return ok;
}
static int SmEnemyCancel(const char* owner, uint32_t group) {
    int n;
    AcquireSRWLockExclusive(&g_bsLock); n = EnCancel(&g_en, owner, group, GetTickCount64()); ReleaseSRWLockExclusive(&g_bsLock);
    if (n) Log("BOSSES %d queued enemies of %s cancelled", n, owner);
    return n;
}
static int SmEnemyRemove(int id) {
    int ok = 0;
    AcquireSRWLockExclusive(&g_bsLock);
    { EnSlot* s = EnFind(&g_en, id); if (s && EnLive(s)) { s->remove = 1; ok = 1; } }
    ReleaseSRWLockExclusive(&g_bsLock);
    return ok;
}
static int SmEnemyIs(uint32_t handle) {
    int ok = 0;
    AcquireSRWLockShared(&g_bsLock);
    for (int i = 0; handle && i < EN_MAX && !ok; ++i) ok = EnLive(&g_en.s[i]) && g_en.s[i].handle == handle;
    ReleaseSRWLockShared(&g_bsLock);
    return ok;
}
static int SmEnemyGroup(const char* owner, uint32_t group, N3EnemyGroup* out) {
    int ok = 0;
    if (!out) return 0;
    AcquireSRWLockShared(&g_bsLock);
    { const EnGroup* g = EgFind(&g_eg, owner, group); if (g) { EgInfoFill(g, &g_en, GetTickCount64(), out); ok = 1; } }
    ReleaseSRWLockShared(&g_bsLock);
    return ok;
}
static int SmEnemyGroupRemove(const char* owner, uint32_t group) {
    int n;
    AcquireSRWLockExclusive(&g_bsLock); n = EnGroupOut(owner, group, GetTickCount64()); ReleaseSRWLockExclusive(&g_bsLock);
    if (n) Log("BOSSES %d enemies of %s taken out (group %u)", n, owner, group);
    return n;
}
static int SmEnemyPreload(const char* owner, const uint32_t* chr, int n) {
    int k, r = 0;
    if (!g_ready || !g_spawnOk) { BsWhySet("%s", g_ready ? "enemy spawns are not available on this game version" : "the game code is not ready yet"); return -1; }
    if (!BsEnsureTick()) { BsWhySet("no game-thread tick on this game version"); return -1; }
    AcquireSRWLockExclusive(&g_bsLock);
    k = EpSet(&g_ep, owner, chr, n); if (k) r = EpReady(&g_ep, owner);
    ReleaseSRWLockExclusive(&g_bsLock);
    if (!k) { BsWhySet("bad list of characters, or %d mods hold one already", EP_OWNERS); return -1; }
    return r;
}
static int SmWaveRepeat(int times, uint32_t gap) { return WvRepeat(times, gap) && (!times || BsEnsureTick()); }

static int BsNameApi(uint32_t chr, uint32_t flags, char* out, int cap) {  // bosses v2 (g_cat is loaded once, before g_catOk is set)
    if (!out || cap <= 0) return 0;
    out[0] = 0;
    if (!g_catOk) return 0;
    return BsCatNameCopy(&g_cat, chr, (flags & N3_BOSSES_NAME_FULL) != 0, out, cap);
}
// bosses v3 hp_set: the same native write Training's boss vitals use (HP set 66C188 on hp+0x38, read back +0x58; a direct write of
// +0x58 when the call did not stick). Status = [actor+0x3A0], max HP +0x50, dead flag +0x48 == 1. Game thread, SEH on every touch.
static int BsHpSet(uint32_t handle, int thou) {
    if (!handle || thou < 1 || thou > 1000 || !g_hpSetOk) return -1;
    const uint64_t a = ActorByHandle(handle);
    uint64_t st = 0, max = 0, back = 0, target;
    int dead = 0;
    if (!a || !Rd64(a + 0x3A0, &st) || !st) return 0;
    __try { max = *(volatile uint64_t*)(st + 0x50); dead = *(volatile int32_t*)(st + 0x48) == 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (dead || !max) return 0;
    target = BsHpFromThou(max, thou);
    if (!target) return -1;
    __try { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, target); back = *(volatile uint64_t*)(st + 0x58); }
    __except (EXCEPTION_EXECUTE_HANDLER) { back = ~0ull; }
    if (back != target) {
        __try { *(volatile uint64_t*)(st + 0x58) = target; back = *(volatile uint64_t*)(st + 0x58); } __except (EXCEPTION_EXECUTE_HANDLER) { back = ~0ull; }
    }
    Log("BOSSES hp_set handle 0x%X %p: HP -> %llu / %llu (%d/1000, session, no save)%s", handle, (void*)a, (unsigned long long)target,
        (unsigned long long)max, thou, back == target ? "" : " - WRITE DID NOT STICK");
    return back == target ? 1 : 0;
}
static int BsCatalogueApi(char* out, int cap) {  // bosses v4: the tool's own copy of the boss catalogue (Boss Rematch's source file)
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\Nioh3Bosses_catalog.tsv", g_dir);
    return BsTextCopy(path, out, cap);
}
// ---- v5: the favourites (one list for Boss Match, Boss Rush and Boss Practice), in the tool's own file ----
static BsFavs g_favs;
static int g_favsRead;
static SRWLOCK g_favLock = SRWLOCK_INIT;
static void BsFavPath(char* out, size_t n) { snprintf(out, n, "%s\\Nioh3Bosses_favorites.txt", g_dir); }
static void BsFavRead(void) {  // under the lock, once
    char path[MAX_PATH];
    if (g_favsRead) return;
    g_favsRead = 1;
    BsFavPath(path, sizeof path);
    const int need = BsTextCopy(path, 0, 0);
    char* t = need > 0 ? (char*)malloc((size_t)need + 1) : 0;
    if (t && BsTextCopy(path, t, need + 1) > 0) BsFavParse(&g_favs, t);
    free(t);
    Log("BOSSES favorites: %d", g_favs.n);
}
static int BsFavWrite(void) {  // under the lock. The complete file or the old one: a temp file, then an atomic replace
    char path[MAX_PATH], tmp[MAX_PATH + 8];
    BsFavPath(path, sizeof path); snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = 1;
    for (int i = 0; i < g_favs.n; ++i) ok = fprintf(f, "%s\r\n", g_favs.id[i]) > 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (ok && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return 1;
    DeleteFileA(tmp);
    return 0;
}
static int BsFavHasApi(const char* id) {
    AcquireSRWLockExclusive(&g_favLock);
    BsFavRead();
    const int has = BsFavAt(&g_favs, id) >= 0;
    ReleaseSRWLockExclusive(&g_favLock);
    return has;
}
static int BsFavSetApi(const char* id, int on) {
    AcquireSRWLockExclusive(&g_favLock);
    BsFavRead();
    const int put = BsFavPut(&g_favs, id, id ? (int)strlen(id) : 0, on), saved = put && BsFavWrite();
    ReleaseSRWLockExclusive(&g_favLock);
    Log("BOSSES favorite %.31s %s (%s)", id ? id : "", on ? "on" : "off", !put ? "REFUSED" : saved ? "saved" : "SAVE FAILED");
    return !put ? -1 : saved;
}
#include "rules.h"  // v6: the Fight options
// ---- v8: player assists snapshot & boss-fight lifecycle event ring (no mod reads another mod's ctx directly) ----
static SRWLOCK g_assistLock = SRWLOCK_INIT;
static N3BossAssist g_assist;
static uint64_t g_assistAt;
static void BsAssistSet(const N3BossAssist* in) {
    if (!in || in->size < 12) return;
    N3BossAssist tmp;
    tmp.size = sizeof tmp;
    tmp.cant_die = -1;
    tmp.freeze = -1;
    for (int i = 0; i < N3_BOSSES_ASSIST_PS_MAX; ++i) tmp.ps[i] = -1;
    const uint32_t copyN = in->size < sizeof tmp ? in->size : (uint32_t)sizeof tmp;
    memcpy(&tmp, in, copyN);
    tmp.size = sizeof tmp;
    const uint64_t now = GetTickCount64();
    AcquireSRWLockExclusive(&g_assistLock);
    g_assist = tmp;
    g_assistAt = now;
    ReleaseSRWLockExclusive(&g_assistLock);
}
static int32_t BsAssistFresh(void) {
    AcquireSRWLockShared(&g_assistLock);
    const uint64_t at = g_assistAt;
    ReleaseSRWLockShared(&g_assistLock);
    return at > 0 && GetTickCount64() - at < N3_BOSSES_ASSIST_FRESH_MS;
}
static int32_t BsAssistGet(N3BossAssist* out) {
    if (!out || out->size < 12) return 0;
    N3BossAssist tmp;
    uint64_t at;
    AcquireSRWLockShared(&g_assistLock);
    tmp = g_assist;
    at = g_assistAt;
    ReleaseSRWLockShared(&g_assistLock);
    if (!at || GetTickCount64() - at >= N3_BOSSES_ASSIST_FRESH_MS) return 0;
    const uint32_t want = out->size;
    memcpy(out, &tmp, want < sizeof tmp ? want : sizeof tmp);
    out->size = want;
    return 1;
}
static SRWLOCK g_fevLock = SRWLOCK_INIT;
static N3BossFightEv g_fevRing[N3_BOSSES_FIGHT_RING];
static int64_t g_fevSeq;
static int64_t BsFightEvPush(const N3BossFightEv* ev) {
    if (!ev) return 0;
    AcquireSRWLockExclusive(&g_fevLock);
    const int64_t seq = ++g_fevSeq;
    g_fevRing[seq % N3_BOSSES_FIGHT_RING] = *ev;
    ReleaseSRWLockExclusive(&g_fevLock);
    return seq;
}
static int32_t BsFightEvRead(int64_t* seen_seq, N3BossFightEv* out, int32_t max) {
    if (!seen_seq) return 0;
    int32_t n = 0;
    AcquireSRWLockShared(&g_fevLock);
    const int64_t now = g_fevSeq;
    if (*seen_seq < 0) {
        *seen_seq = now;
    } else if (now > *seen_seq && out && max > 0) {
        int64_t q = now - *seen_seq > N3_BOSSES_FIGHT_RING ? now - N3_BOSSES_FIGHT_RING + 1 : *seen_seq + 1;
        for (; q <= now && n < max; ++q, ++n) out[n] = g_fevRing[q % N3_BOSSES_FIGHT_RING];
        *seen_seq = q - 1;
    }
    ReleaseSRWLockShared(&g_fevLock);
    return n;
}
static void BsTablesInit(void) {
    N3BossesApi b; N3SummonApi s;
    memset(&b, 0, sizeof b); memset(&s, 0, sizeof s);
    b.hdr.size = sizeof b; b.hdr.version = N3_BOSSES_VERSION;
    b.slots = BsSlots; b.slot_info = BsSlotInfo; b.slot_add = BsSlotAdd; b.slot_drop = BsSlotDrop; b.counter = BsCounter;
    b.on_event = BsOnEvent; b.off_event = BsOffEvent; b.bar_show = BsBarShow; b.bar_hide = BsBarHideApi; b.fw_add = BsFwAdd; b.fw_orig = BsFwOrig;
    b.name = BsNameApi;
    b.hp_set = BsHpSet;
    b.catalogue = BsCatalogueApi;
    b.fav_has = BsFavHasApi; b.fav_set = BsFavSetApi;
    b.rule = BrRule; b.rule_set = BrRuleSet; b.rules_ready = BrRulesReady; b.rules_host = BrRulesHost; b.rules_carry = BrRulesCarry; b.rules_fix = BrRulesFix; b.rules_before = BrRulesBefore; b.rules_before_set = BrRulesBeforeSet;
    b.assist_set = BsAssistSet; b.assist_fresh = BsAssistFresh; b.assist_get = BsAssistGet; b.fight_ev_push = BsFightEvPush; b.fight_ev_read = BsFightEvRead;
    s.hdr.size = sizeof s; s.hdr.version = N3_SUMMON_VERSION;
    s.chr_of = SmChrOf; s.can = SmCan; s.spawn = SmSpawn; s.despawn = SmDespawn; s.despawn_owner = SmDespawnOwner; s.last_why = SmLastWhy;
    s.enemy_queue = SmEnemyQueue; s.enemy_info = SmEnemyInfo; s.enemy_cancel = SmEnemyCancel; s.enemy_remove = SmEnemyRemove; s.enemy_is = SmEnemyIs;
    s.enemy_group = SmEnemyGroup; s.enemy_group_remove = SmEnemyGroupRemove; s.wave_repeat = SmWaveRepeat; s.wave_info = WvInfo; s.enemy_preload = SmEnemyPreload;
    g_bosses_api = b; g_summon_api = s;
}
static void BsCapsSet(void) {
    g_bosses_api.caps = N3_BOSSES_CAP_SLOTS | (g_barOk ? N3_BOSSES_CAP_BAR | N3_BOSSES_CAP_NATIVE | N3_BOSSES_CAP_BOSSMODE : 0) | (g_lifeOk ? N3_BOSSES_CAP_PLAYERDIED : 0) | (g_catOk ? N3_BOSSES_CAP_NAMES : 0) | (g_hpSetOk ? N3_BOSSES_CAP_HPSET : 0);
    g_summon_api.caps = (g_spawnOk ? N3_SUMMON_CAP_SPAWN | N3_SUMMON_CAP_ENEMY | (g_erOk ? N3_SUMMON_CAP_MANY : 0) | (g_kn.tell ? N3_SUMMON_CAP_KNOWS : 0) : 0) | (g_fadeOk ? N3_SUMMON_CAP_FADE : 0) | (g_catOk ? N3_SUMMON_CAP_CATALOG : 0);
}

// ---- interim lookup (no v4 Core): the same tables, own reference counts ----
__declspec(dllexport) const void* Nioh3Tool_GetService(const char* name, uint32_t min_version, uint32_t* size_out) {
    const N3SvcHeader* t = !name ? 0 : !strcmp(name, N3_BOSSES_SVC) ? &g_bosses_api.hdr : !strcmp(name, N3_SUMMON_SVC) ? &g_summon_api.hdr : 0;
    if (!t || t->version < min_version) return 0;
    if (size_out) *size_out = t->size;
    return t;
}
__declspec(dllexport) int Nioh3Tool_Acquire(const char* name, const char* user) {
    volatile LONG* r = name && !strcmp(name, N3_SUMMON_SVC) ? &g_refsS : &g_refsB;
    const LONG n = InterlockedIncrement(r);
    (void)user; BsEnsureTick();
    return (int)n;
}
__declspec(dllexport) int Nioh3Tool_Release(const char* name, const char* user) {
    volatile LONG* r = name && !strcmp(name, N3_SUMMON_SVC) ? &g_refsS : &g_refsB;
    (void)user;
    return (int)(*r > 0 ? InterlockedDecrement(r) : 0);  // at 0 the tick keeps running with nothing to do (never unhooked)
}

// ---- worker: wait for the decrypted code, resolve, load the boss table ----
static const uint32_t kBsSpawn[] = {0x1C0C5E0, 0x134314, 0x133440, 0x45B9E60, 0x3F9E58, 0x1C1DF80, 0x45B9E40, 0x681E9C, 0x4745348, 0x4759910,
                                    0x45B9E58, 0x20A914, 0x356018};
static const uint32_t kBsBar[] = {0x135B78, 0x1D115D4, 0x1C208BC, 0x45C84A8, 0x300F44, 0x5D1D8C, 0x1CEC2E0};
static int BsAllFound(const uint32_t* v, int n, char* miss, size_t cap) {
    int bad = 0;
    for (int i = 0; i < n; ++i) if (!Grva(v[i])) { size_t l = strlen(miss); snprintf(miss + l, cap - l, " %X", v[i]); ++bad; }
    return !bad;
}
static DWORD WINAPI BsWorker(LPVOID p) {
    (void)p;
    GrWaitCode("BOSSES");  // an address looked up while the game's code is still packed stays lost
    GrVerify();
    char m1[200] = "", m2[120] = "";
    InterlockedExchange(&g_spawnOk, BsAllFound(kBsSpawn, (int)(sizeof kBsSpawn / sizeof kBsSpawn[0]), m1, sizeof m1));
    InterlockedExchange(&g_barOk, BsAllFound(kBsBar, (int)(sizeof kBsBar / sizeof kBsBar[0]), m2, sizeof m2));
    InterlockedExchange(&g_fadeOk, Grva(0x2BC5DC) != 0);
    InterlockedExchange(&g_lifeOk, Grva(0x4745348) != 0);  // g:PlayerTab: the player death edge
    InterlockedExchange(&g_hpSetOk, Grva(0x66C188) != 0);  // v3 hp_set: the game's HP set
    if (!g_hpSetOk) { Log("BOSSES: hp_set off, game address 66C188 not found on this build"); PSkip_Off("Bosses", "boss HP set (game address not found)", NULL); }
    if (!g_spawnOk) { Log("BOSSES: summon off, game address(es)%s not found on this build", m1); PSkip_Off("Bosses", "boss summon (game address not found)", NULL); }
    if (!g_barOk) { Log("BOSSES: boss HP bar off, game address(es)%s not found on this build", m2); PSkip_Off("Bosses", "boss HP bar (game address not found)", NULL); }
    if (g_spawnOk) { ErFind(); KnFind(); }
    BsCatLoad();
    BsCapsSet();
    InterlockedExchange(&g_ready, 1);
    Log("BOSSES ready: summon %s, HP bar %s, fade %s, catalogue %s; dormant until a mod uses it", g_spawnOk ? "on" : "OFF", g_barOk ? "on" : "OFF", g_fadeOk ? "on" : "off", g_catOk ? "on" : "OFF");
    if (g_refsB > 0 || g_refsS > 0 || g_nsub || g_nfwr) BsEnsureTick();
    EcStart();
    return 0;
}

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Bosses", Log);
    if (NIOH3_CORE_HAS_V4(api)) g_core = api;
    if (g_core) {
        const int a = g_core->svc_publish(N3_BOSSES_SVC, N3_BOSSES_VERSION, &g_bosses_api, (uint32_t)sizeof g_bosses_api, "Bosses");
        const int b = g_core->svc_publish(N3_SUMMON_SVC, N3_SUMMON_VERSION, &g_summon_api, (uint32_t)sizeof g_summon_api, "Bosses");
        g_core->svc_watch(N3_BOSSES_SVC, BsWatch, (void*)&g_refsB, "Bosses");
        g_core->svc_watch(N3_SUMMON_SVC, BsWatch, (void*)&g_refsS, "Bosses");
        Log("BOSSES published: bosses v%d %s, summon v%d %s (Core v4)", N3_BOSSES_VERSION, a ? "ok" : "REFUSED", N3_SUMMON_VERSION, b ? "ok" : "REFUSED");
    } else Log("BOSSES: Core older than v4: the services are reached through Nioh3Tool_GetService");
    return 1;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        BsInit(&g_bs);
        BsTablesInit();
        Log("Nioh3Bosses loaded (tool: boss registry, boss HP bar, boss summon), base %p", (void*)B);
        GrInit(B, Log);
        g_gr_mod = "Bosses";
        HANDLE t = CreateThread(0, 0, BsWorker, 0, 0, 0);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
