static float CamYawDeg(void) {
    void* cam = ((void* (*)(int))GrFn(0x20A914))(0);
    if (!cam) return 0.0f;
    return ((float (*)(void*))GrFn(0x356018))(cam) * 57.2957764f;
}
static int g_fwdmode = 0, g_autogauge = 1;
static void FwdVec(float yawDeg, float* dx, float* dz) {
    float y = yawDeg * 0.01745329252f, s = sinf(y), c = cosf(y);
    switch (g_fwdmode) { case 1: *dx = c; *dz = s; break; case 2: *dx = -s; *dz = c; break; case 3: *dx = c; *dz = -s; break; default: *dx = s; *dz = c; }
}
#define MAXSP 32
static void PoolAdd(uint32_t chr);
static uint64_t g_sp_actor[MAXSP]; static uint32_t g_sp_handle[MAXSP]; static int g_nsp;
// bridge 12666: per-actor identity for multi-boss Training. g_sp_chr[i] = character id of g_sp_actor[i]; slots A/B = the menu's two summon slots
static void FallbackTracked(uint32_t handle, uint32_t chr);
static uint32_t g_sp_chr[MAXSP], g_watch_chr; static int g_watch_slot = -1, g_sp_slot_next = -1, g_watch_session; static int SlotAlive(int s);
// boss-spawn fix: g_nsp only grew (individual despawns / pruned dead actors leave a null entry, only Despawn all resets it), so after
// 32 summons in one place every new boss was refused or spawned untracked (no slot, no Remove, its boss mode never ended). Drop the null
// entries (order kept, so the last spawn stays last) when the table is full. Returns the new count.
static int SpCompact(void) {
    int w = 0;
    for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i]) { g_sp_actor[w] = g_sp_actor[i]; g_sp_handle[w] = g_sp_handle[i]; g_sp_chr[w] = g_sp_chr[i]; ++w; }
    for (int i = w; i < g_nsp; ++i) { g_sp_actor[i] = 0; g_sp_handle[i] = 0; g_sp_chr[i] = 0; }
    g_nsp = w; return w;
}
// user #14306 / #14309: unlimited Training bosses A, B, C ... (N3T_SLOTS letters; tracking still capped by MAXSP live actors). Each boss has its own
// stance (g_slot_fight: 0 = idle, the default; 1 = Fight normally / CPU), aggro (g_slot_aggro) and HP / Ki page (boss_vitals_game.h).
#include "../boss_vitals/boss_vitals.h"
#define N3T_SLOTS BV_SLOTS
static void HgNew(int s);
static uint64_t g_slot_act[N3T_SLOTS]; static uint32_t g_slot_chr[N3T_SLOTS];
static volatile LONG g_slot_fight[N3T_SLOTS], g_slot_rehold[N3T_SLOTS], g_slot_aggro[N3T_SLOTS];
static uint32_t g_slot_native[N3T_SLOTS], g_slot_mission[N3T_SLOTS];
static int NativeSlotAlive(int s);
static int NativeSlotsActive(void);
// 2026-12-19: 1 = chr is a record-less native slot boss (Battlefield of Carnage Commander / Floor Boss). Those rest in action 0x0
// between attacks (live Nue 311642: 0x4E31 > 0x0 > 0x3FD > 0x4E39, held in 0x0 for 18 s; recorded bosses rest in 0x2 and show 0x0 only for
// ~2 s at spawn), so the repeat state machine (move_repeat.h MvRest) takes 0x0 as their rest. Defined in native_slots_game.h.
static int NativeSlotZeroRest(uint32_t chr);
#define MV_ZERO_REST(chr) NativeSlotZeroRest(chr)
static int g_slot_ih[N3T_SLOTS];  // 1 = this slot is the Training session boss whose stance is still the Idle hold (idle_hold.h), not the slot hold
#define N3_SLOT_OF_HERE
#include "../common/slot_read.h"
#undef N3_SLOT_OF_HERE
static int SlotFree(void) { for (int s = 0; s < N3T_SLOTS; ++s) if (!SlotAlive(s)) return s; return -1; }
static void SlotNew(int s);  // per-boss defaults for a boss that just took slot s
static uint64_t g_snap[1024]; static int g_nsnap; static DWORD g_watch_t0; static int g_watch; static uint32_t g_watch_id;
static int InSnap(uint64_t a) { for (int i = 0; i < g_nsnap; ++i) if (g_snap[i] == a) return 1; return 0; }
static int InSp(uint64_t a) { for (int i = 0; i < g_nsp; ++i) if (g_sp_actor[i] == a) return 1; return 0; }
static int g_dump_pending, g_dump_full; static uint32_t g_dump_owner;
// bridge 4650: log-only diagnostics for "no live registered actor to own the boss" (passive boss)
static __attribute__((noinline)) void DumpWords(const char* tag, uint64_t a, uint32_t owner, int bytes) {
    __try {
        char row[200];
        for (int o = 0; o < bytes; o += 32) {
            int k = 0; for (int j = 0; j < 8; ++j) k += snprintf(row + k, sizeof row - k, "%08X ", *(uint32_t*)(a + o + j * 4));
            Log("  %s +%04X: %s", tag, o, row);
        }
        for (int o = 0; o < 0x2000; o += 4) { uint32_t v = *(uint32_t*)(a + o); if (owner > 1 && v == owner) Log("  %s owner id %u found at +%X", tag, owner, o); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("  %s: unreadable %p", tag, (void*)a); }
}
static __attribute__((noinline)) void DumpOwnerState(const char* why) {
    __try {
        uint64_t cm = 0, c0 = 0, me = PlayerChar(); GrRd64(Grva(0x45B9E40), &cm); if (cm) Rd64(cm, &c0);
        Log("DUMP [%s] charMgr=%p c0=%p player=%p", why, (void*)cm, (void*)c0, (void*)me);
        uint64_t cur[1024]; int n = Actors(cur, 1024);
        Log("DUMP actors: %d in table", n);
        for (int i = 0; i < n; ++i) { float xyz[4] = {0}; memcpy(xyz, (void*)(cur[i] + 0x110), 16);
            Log("  actor %p%s handle %08X %08X pos %.0f %.0f %.0f +ab84=%08X", (void*)cur[i], cur[i] == me ? " PLAYER" : "", *(uint32_t*)cur[i], *(uint32_t*)(cur[i] + 4), xyz[0], xyz[1], xyz[2], *(uint32_t*)(cur[i] + (TrIsDlc2() ? 0xAB94u : 0xAB84u))); }
        if (c0) {
            uint64_t* reg = *(uint64_t**)(c0 + 0x48); uint64_t arr = reg[0], cnt = reg[1];
            Log("DUMP registry c0+0x48=%p count=%llu", (void*)reg, cnt);
            int shown = 0;
            for (uint64_t i = 0; i < cnt; ++i) {
                uint32_t id = *(uint32_t*)(arr + i * 16); uint64_t w = *(uint64_t*)(arr + i * 16 + 8), live = 0, rec = 0; uint32_t pl = 0;
                if (w) { Rd64(w, &live); Rd64(w + 0x18, &rec); pl = *(uint32_t*)(w + 0x20); }
                if (!live && shown >= 100) continue;  // live rows always, dead rows only the first 100
                if (!live) ++shown;
                if (live && live != me && g_dump_full) { char tg[40]; snprintf(tg, sizeof tg, "reg%u wrapper", id); DumpWords(tg, w, 0, 0x60); }
                char rb[200] = {0}; int k = 0; if (rec) for (int j = 0; j < 12; ++j) k += snprintf(rb + k, sizeof rb - k, "%u ", ((uint32_t*)rec)[j]);
                Log("  reg id=%u w=%p live=%p%s pl=%u rec=%p [%s]", id, (void*)w, (void*)live, live == me ? " PLAYER" : "", pl, (void*)rec, rb);
            }
        }
        if (me) DumpWords("player", me, 0, 0x100);
        if (g_dump_full) for (int i = 0; i < n; ++i) if (cur[i] != me) { char tg[40]; snprintf(tg, sizeof tg, "actor%d(%08X)", i, *(uint32_t*)(cur[i] + 4)); DumpWords(tg, cur[i], 0, 0x100); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("DUMP [%s]: exception", why); }
}
// bridge 4878: boss monitor, 20 s after a spawned boss enters the table: boss->player distance and team every 500 ms (engagement evidence: an active boss closes in)
static struct { uint64_t a; DWORD t0, last; float minD; } g_mon;
static int g_cfg_awarefix = 1;  // bridge 5089: 0 off, 1 SetAwareFlg + diag, 2 also AI-on 66982C, 3 also lock-on 68210C
static int ActorTeam(uint64_t actor);
// bridge 5201: perception entry ref = {qword key = *(u64*)actor, dword serial = actor+0x18} (27B870), empty key = 0xF; 20A6F0(perc,i) resolves it to the actor
// through the actor table. The old diag compared the key with the actor POINTER, so 'player-entry' was always -1 (false negative).
static uint64_t PercOf(uint64_t actor, uint64_t* comp, uint64_t* ai) {
    uint64_t c = 0, a = 0, p = 0;
    if (!actor || !Rd64(actor + 0x3B0, &c) || !c || !Rd64(c + 0x50, &a) || !a || !Rd64(a + 0x10, &p)) return 0;
    if (comp) *comp = c; if (ai) *ai = a; return p;
}
static uint64_t PercEntry(uint64_t perc, int i) { return ((uint64_t (*)(uint64_t, int))GrFn(0x20A6F0))(perc, i); }
static int PercFind(uint64_t perc, uint64_t who) { for (int i = 0; i < 8; ++i) if (who && PercEntry(perc, i) == who) return i; return -1; }
static __attribute__((noinline)) int PercDiag(uint64_t actor, const char* tag) {  // log-only; returns the player's entry index or -1
    uint64_t comp = 0, ai = 0, perc = PercOf(actor, &comp, &ai), me = PlayerChar();
    if (!perc) { Log("PERC %s %p: no comp/ai/perc (comp %p ai %p)", tag, (void*)actor, (void*)comp, (void*)ai); return -1; }
    int hit = -1, used = 0; char row[600]; int k = 0; row[0] = 0;
    __try {
        for (int i = 0; i < 8; ++i) {
            uint64_t key = *(uint64_t*)(perc + 0x28 + i * 0x58), e = PercEntry(perc, i);
            if (key != 0xF) used++;
            if (e && e == me) hit = i;
            if (key != 0xF) k += snprintf(row + k, sizeof row - k, "[%d %s%p id %08X team %d aw %u] ", i, e == me ? "PLAYER " : "", (void*)e, e ? *(uint32_t*)(e + 4) : 0, e ? ActorTeam(e) : -999, *(uint8_t*)(perc + 0x10 + i * 0x58));
        }
        uint64_t mt = ((uint64_t (*)(uint64_t))GrFn(0xA8520))(actor);
        const int dlc2 = TrIsDlc2();
        Log("PERC %s %p id %08X team %d: ai+1574=%u ai+1AA8=%u perc+2D0=%d +2DC=%d +558=%d +378=%d actor+8A4=%d player+8A4=%d actor+ACCA=%u player-entry %d used %d main-target %s%p | %s",
            tag, (void*)actor, *(uint32_t*)(actor + 4), ActorTeam(actor), *(uint8_t*)(ai + (dlc2 ? 0x15A4u : 0x1574u)), *(uint32_t*)(ai + (dlc2 ? 0x1AE8u : 0x1AA8u)), *(int32_t*)(perc + 0x2D0), *(int32_t*)(perc + 0x2DC),
            *(int32_t*)(perc + 0x558), *(int32_t*)(perc + 0x378), *(int32_t*)(actor + (dlc2 ? 0x8B8u : 0x8A4u)), me ? *(int32_t*)(me + (dlc2 ? 0x8B8u : 0x8A4u)) : -999, *(uint8_t*)(actor + (dlc2 ? 0xACDAu : 0xACCAu)), hit, used, mt && mt == me ? "PLAYER " : "", (void*)mt, row);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PERC %s %p: exception %08lX", tag, (void*)actor, GetExceptionCode()); }
    return hit;
}
// bridge 5201 fix candidate (ini [Summon] PerceptionFix, command 'percfix N'): put the player into the boss's perception list the way the native perception update does
// when it adds a new target (289CB0 tail 28A0BD..28A17A: clear the slot, ref = 27B870(player), perc+0x2DC = 0, 2BE2E8(perc, idx) = make it the current target), then SetAwareFlg.
// 1 = inject only when the player is missing, 2 = also 66982C (AlgoActiveFlag 1 + AI reset) before the inject.
static int g_cfg_percfix = 0, g_cfg_percdiag = 1;
static int PercInject(uint64_t actor, const char* why) {
    uint64_t comp = 0, ai = 0, perc = PercOf(actor, &comp, &ai), me = PlayerChar(); if (!perc || !me) return -1;
    int idx = PercFind(perc, me);
    if (idx >= 0) { Log("PERCFIX %s: player already in entry %d", why, idx); }
    else {
        for (int i = 0; i < 8 && idx < 0; ++i) if (*(uint64_t*)(perc + 0x28 + i * 0x58) == 0xF) idx = i;
        if (idx < 0) idx = 7;
        uint8_t* e = (uint8_t*)(perc + idx * 0x58);
        *(uint64_t*)(e + 0x14) = 0; *(uint64_t*)(e + 0x1C) = 0; *(uint64_t*)(e + 0x40) = 0; e[0x10] = 0; *(int32_t*)(e + 0x48) = -1;
        *(uint16_t*)(e + 0x38) = 0; *(uint64_t*)(e + 0x4C) = 0; *(uint64_t*)(e + 0x54) = 0; *(uint32_t*)(e + 0x3C) = 0; *(uint32_t*)(e + 0x5C) = 0; e[0x60] = 0;
        *(uint64_t*)(e + 0x28) = *(uint64_t*)me; *(uint32_t*)(e + 0x30) = *(uint32_t*)(me + 0x18);
        *(int32_t*)(perc + 0x2DC) = 0;
        Log("PERCFIX %s: player written into entry %d (resolves to %p)", why, idx, (void*)PercEntry(perc, idx));
    }
    if (g_cfg_percfix >= 2) ((void (*)(uint64_t))GrFn(0x66982C))(actor);
    ((void (*)(uint64_t, int))GrFn(0x2BE2E8))(perc, idx);
    ((void (*)(uint64_t, uint8_t, int))GrFn(0x1FF1FA0))(comp, 1, 0);
    return idx;
}
static void AwareDiag(const char* tag) { PercDiag(g_mon.a, tag); }
static __attribute__((noinline)) void AwareApply(void) {
    uint64_t comp = 0, me = PlayerChar(); if (!g_cfg_awarefix || !Rd64(g_mon.a + 0x3B0, &comp) || !comp) return;
    __try {
        AwareDiag("before");
        if (g_cfg_awarefix >= 2) ((void (*)(uint64_t))GrFn(0x66982C))(g_mon.a);
        if (g_cfg_awarefix >= 3 && me) ((void (*)(uint64_t, uint64_t))GrFn(0x68210C))(comp, me);
        ((void (*)(uint64_t, uint8_t, int))GrFn(0x1FF1FA0))(comp, 1, 0);
        AwareDiag("after");
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("AWARE: native call faulted"); }
}
static __attribute__((noinline)) void MonTick(void) {
    if (!g_mon.a) return;
    DWORD now = GetTickCount(); if (now - g_mon.last < 500) return; g_mon.last = now;
    uint64_t cur[1024]; int n = Actors(cur, 1024), found = 0; for (int i = 0; i < n; ++i) if (cur[i] == g_mon.a) found = 1;
    float b[4] = {0}, p[4] = {0};
    if (!found || !PlayerPos(p)) { Log("BOSSMON +%lu ms boss actor gone", now - g_mon.t0); g_mon.a = 0; return; }
    memcpy(b, (void*)(g_mon.a + 0x110), 16);
    float dx = b[0] - p[0], dy = b[1] - p[1], dz = b[2] - p[2], d = sqrtf(dx * dx + dy * dy + dz * dz) / 100.0f; if (d < g_mon.minD) g_mon.minD = d;
    if (now - g_mon.t0 < 6000) AwareApply();
    if (g_cfg_percfix && now - g_mon.t0 >= 600 && now - g_mon.t0 < 8000) {  // bridge 5201: re-inject while the player is missing (the native update may evict it)
        uint64_t perc = PercOf(g_mon.a, 0, 0);
        if (perc && PercFind(perc, PlayerChar()) < 0) { PercDiag(g_mon.a, "before-fix"); __try { PercInject(g_mon.a, "mon"); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("PERCFIX: exception %08lX", GetExceptionCode()); } PercDiag(g_mon.a, "after-fix"); }
    }
    if (g_cfg_percdiag && ((now - g_mon.t0) / 500) % 4 == 0) PercDiag(g_mon.a, "mon");
    uint64_t c = 0; Rd64(g_mon.a + 0xB0, &c);
    Log("BOSSMON +%lu ms boss %.0f %.0f %.0f player %.0f %.0f %.0f dist %.1f m (min %.1f) team %d", now - g_mon.t0, b[0], b[1], b[2], p[0], p[1], p[2], d, g_mon.minD, c ? *(int32_t*)(c + 0x10) : -999);
    if (now - g_mon.t0 > 20000) { Log("BOSSMON end: closest %.1f m", g_mon.minD); g_mon.a = 0; }
}
static int g_cfg_sidefix = 1;
static int ActorTeam(uint64_t actor);
// bridge 4942: Character::SetAwareFlg(boss) (VM 2394200) = 1FF1FA0(actor+0x3B0, 1, 0) -> FC4EA0([[ai+0x50]+0x10], 1, 0). The duel script calls it once the player is within 8 m; a
// CreateDynamic boss has no script, so passive bosses (Takeda Shingen) never notice the player. Applied to every spawned boss at +AwareDelayMs and again 1.5 s later.
static int g_cfg_aware = 1, g_cfg_aware_ms = 400;
static struct { uint64_t a; DWORD t; int n; } g_aw;
static __attribute__((noinline)) int SetAware(uint64_t actor, const char* why) {
    uint64_t ai = 0; if (!actor || !Rd64(actor + 0x3B0, &ai) || !ai) { Log("AWARE %s: no AI object on %p", why, (void*)actor); return 0; }
    __try { ((void (*)(uint64_t, uint8_t, uint32_t))GrFn(0x1FF1FA0))(ai, 1, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("AWARE %s: exception %08lX", why, GetExceptionCode()); return 0; }
    Log("AWARE %s: SetAwareFlg applied to actor %p (ai %p)", why, (void*)actor, (void*)ai); return 1;
}
static void AwareTick(void) {
    if (!g_aw.a || (int)(GetTickCount() - g_aw.t) < 0) return;
    // user 2026-12-22 (Rodrigo R4A21 crash, CharacterAIThread +5F4B7B): a round reset deleted the boss 0.4 s before its 1.5 s retry, and SetAwareFlg
    // ran on the freed actor's AI object ('AWARE retry: exception C0000005', then the AI thread read a null pointer). Only a live actor gets the call.
    if (!ActorInTable(g_aw.a)) { Log("AWARE %s: actor %p gone (deleted), skipped", g_aw.n ? "retry" : "spawn", (void*)g_aw.a); g_aw.a = 0; return; }
    SetAware(g_aw.a, g_aw.n ? "retry" : "spawn");
    if (g_aw.n++ >= 1) g_aw.a = 0; else g_aw.t = GetTickCount() + 1500;
}
// per-actor identity (bridge 12666): bosses summoned from the same owner share the +4 handle, so gauge / boss mode bind to the actor pointer WatchTick finds
static uint64_t g_newActor; static uint32_t g_newH, g_newSeq;
// user #13164: Summon Boss menu 'Passive time' slider ([Summon] SummonPassiveMs, 0 = aggressive at once). A boss summoned into slot A/B keeps its AI
// off (668D74, the #9133 BOSSHOLD call) for that long after it appears, re-held when the game switches it back on, then gets it back (66982C). SphTick.
#define SUM_PASSIVE_MAX 60000
static int g_cfg_sum_passive = 3000;
static struct { uint64_t a; DWORD t0, tRe; int ms, phase, nOff, sess, chase; } g_sph[N3T_SLOTS];  // chase: #14462 aggro walk-up, AI on while set
// user #14304: in a Training session every boss starts in the Training idle stance. g_sph[s].ms = SPH_TRAINING = slot boss held (AI off) until
// the user picks: stance 'Fight normally' (IhIdleStance 0), a repeat move for that boss (MvRepeatId), or the session ends. Used for bosses
// summoned into slot A / B during a session and for the session boss whose Idle hold a new summon ends (IhKeepForSummon: no AI-on hand-back).
#include "slot_hold.h"  // SPH_TRAINING, SphReleaseWhy / SphAiAction / SphChaseWanted (user #14462)
static int SlotIdleDefault(void); static int IhIdleStance(void); static uint32_t MvRepeatId(uint32_t chr); static void IhKeepForSummon(void); static int TrActive(void); static int MvRepFresh(uint32_t chr);
static float g_slot_sp[N3T_SLOTS][4]; static int g_slot_sp_ok[N3T_SLOTS];  // user #13787: where the boss in each slot appeared ('Reset boss position', aggro.h)
#include "orphan_rules.h"  // user 2026-12-25: missed round boss (Rodrigo 10:18:42) taken back by its handle
static uint32_t g_sess_h, g_sess_chr;  // the last Training session boss spawn: owner handle + character (OrphanTrack, training_session.h)
static uint32_t ActorHandleSafe(uint64_t a) { uint32_t h = 0; __try { h = *(volatile uint32_t*)(a + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { h = 0; } return h; }
static uint32_t ActorChrSafe(uint64_t a) { uint32_t v = 0; if (!a) return 0; __try { v = *(volatile uint32_t*)a; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } v >>= 4; return v && v < 0x1000000u ? v : 0; }
static int LiveDelQueued(uint64_t a);  // training_session.h
static uint64_t ActorByHandle(uint32_t h);
static __attribute__((noinline)) void WatchTick(void) {  // after CreateDynamic: collect actors that were not in the pre-spawn snapshot
    if (!g_watch) return;
    uint64_t cur[1024]; int n = Actors(cur, 1024), forced = -1;
    // user 2026-12-25: the new boss is the one its handle points at; if the snapshot rule has not found it after 100 ms, take that actor
    // (same character, alive, not tracked, not the old boss waiting for its delete). Without this the round boss could stay untracked.
    if (OrphanWatchFallbackDue(GetTickCount() - g_watch_t0)) {
        const uint64_t a = ActorByHandle(g_watch_id); uint64_t hc = 0, hm = 0;
        if (a && OrphanAdoptOk(1, InSp(a), LiveDelQueued(a), a == PlayerChar(), ActorChrSafe(a), g_watch_chr, ActorHp(a, &hc, &hm) ? hc : 0, hm)) {
            int k = 0; while (k < n && cur[k] != a) ++k;
            if (k == n && n < 1024) cur[n++] = a;
            if (k < n) { forced = k; Log("SPAWN watch: new actor for handle %08X not found by the snapshot rule after %lu ms, taking ActorByHandle %p (chr %u)", g_watch_id, GetTickCount() - g_watch_t0, (void*)a, ActorChrSafe(a)); }
        }
    }
    for (int i = 0; i < n; ++i) if ((i == forced || (!InSnap(cur[i]) && !InSp(cur[i]) && ActorHandleSafe(cur[i]) == g_watch_id)) && (g_nsp < MAXSP || SpCompact() < MAXSP)) {
        float xyz[4] = {0}; memcpy(xyz, (void*)(cur[i] + 0x110), 16);
        g_sp_chr[g_nsp] = g_watch_chr;
        if (g_watch_session) FallbackTracked(g_watch_id, g_watch_chr);
        // ally #89: the Training session boss (arena boss / round respawn) is Boss A when slot A is free, so Boss A moves / Summon into A see it.
        // No SummonPassiveMs hold for it: BOSSHOLD / Idle stance own its AI.
        // user #14309: the first free letter when A is taken (summons made before the session)
        if (g_watch_slot < 0 && g_watch_session && g_watch_chr && SlotFree() >= 0) {
            const int fs = SlotFree();
            g_slot_act[fs] = cur[i]; g_slot_chr[fs] = g_watch_chr; memset(&g_sph[fs], 0, sizeof g_sph[0]);
            memcpy(g_slot_sp[fs], xyz, sizeof xyz); g_slot_sp_ok[fs] = 1; SlotNew(fs); g_slot_ih[fs] = 1;
            Log("SLOT %c = Training session boss chr %u actor %p", 'A' + fs, g_watch_chr, (void*)cur[i]);
        }
        g_watch_session = 0;
        if (g_watch_slot >= 0 && g_watch_slot < N3T_SLOTS) { g_slot_act[g_watch_slot] = cur[i]; g_slot_chr[g_watch_slot] = g_watch_chr;
            memcpy(g_slot_sp[g_watch_slot], xyz, sizeof xyz); g_slot_sp_ok[g_watch_slot] = 1; SlotNew(g_watch_slot);
            // user #14304 / #14336 item 7: every summoned boss starts idle (AI held) until its own stance is set to Fight normally or a move repeats;
            // the old SummonPassiveMs 'wait before attacking' timer is no longer used for menu summons.
            if (SlotIdleDefault()) {  // #38077: only a Practice session starts summons idle; Boss Matches summons fight (CPU) from the start
                memset(&g_sph[g_watch_slot], 0, sizeof g_sph[0]); g_sph[g_watch_slot].a = cur[i]; g_sph[g_watch_slot].t0 = GetTickCount();
                g_sph[g_watch_slot].ms = SPH_TRAINING; g_sph[g_watch_slot].phase = 1; g_sph[g_watch_slot].sess = TrActive();
                Log("SUMPASSIVE slot %c actor %p: idle by default, AI held until this boss is set to Fight normally or repeats a move (#14304 / #14309)", 'A' + g_watch_slot, (void*)cur[i]);
            } else { InterlockedExchange(&g_slot_fight[g_watch_slot], 1); Log("SUMPASSIVE slot %c actor %p: CPU-controlled by default (Boss Matches, #38077)", 'A' + g_watch_slot, (void*)cur[i]); }
            g_watch_slot = -1; }
        MvRepFresh(g_watch_chr);  // user #14462: a repeat armed for this character starts over for the new boss (idle first, one gap)
        g_sp_handle[g_nsp] = *(uint32_t*)(cur[i] + 4);
        g_sp_actor[g_nsp++] = cur[i]; g_newActor = cur[i]; g_newH = g_watch_id; g_newSeq++;
        Log("SPAWN actor #%d appeared in table: %p handle %08X %08X pos %.0f %.0f %.0f +ab84=%08X (+%lu ms)", g_nsp - 1, (void*)cur[i], *(uint32_t*)cur[i], *(uint32_t*)(cur[i] + 4), xyz[0], xyz[1], xyz[2], *(uint32_t*)(cur[i] + (TrIsDlc2() ? 0xAB94u : 0xAB84u)), GetTickCount() - g_watch_t0);
        { uint64_t c = 0, me = PlayerChar(), pc = 0; Rd64(cur[i] + 0xB0, &c); if (me) Rd64(me + 0xB0, &pc);
          Log("SPAWN actor #%d team %d (player team %d)", g_nsp - 1, c ? *(int32_t*)(c + 0x10) : -999, pc ? *(int32_t*)(pc + 0x10) : -999); }
        if (g_cfg_sidefix) {  // bridge 5030 FIX 1 (pc RE): runtime side change + AI retarget; fallback SetSideEnemy 669510
            int t0 = ActorTeam(cur[i]), pt = ActorTeam(PlayerChar());
            if (1) {  // pc 5033: team already 1 yet the boss stayed passive, so always run the retarget call, not only when the team is wrong
                __try { ((void (*)(uint64_t, int))GrFn(0x1C272F0))(cur[i], 1); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SIDEFIX: 1C272F0 faulted"); }
                int t1 = ActorTeam(cur[i]);
                Log("SIDEFIX: 1C272F0(actor,1) team %d -> %d", t0, t1);
                if (t1 == t0 && (t0 == pt || t0 == 0)) { __try { ((void (*)(uint64_t))GrFn(0x669510))(cur[i]); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SIDEFIX: 669510 faulted"); }
                    Log("SIDEFIX: fallback 669510 team %d -> %d", t1, ActorTeam(cur[i])); }
            } else Log("SIDEFIX: skipped, team %d already differs from player's %d", t0, pt);
        }
        g_mon.a = cur[i]; g_mon.t0 = g_mon.last = GetTickCount(); g_mon.minD = 1e9f;
        if (g_cfg_aware) { g_aw.a = cur[i]; g_aw.n = 0; g_aw.t = GetTickCount() + g_cfg_aware_ms; }
        if (g_dump_pending) { DumpWords("boss", cur[i], g_dump_owner, 0x100); g_dump_pending = 0; }
        g_watch = 0;
    }
    if (GetTickCount() - g_watch_t0 > 3000) { Log("SPAWN: no new actor with handle id %08X appeared within 3 s (previous actor of the same owner/slot still alive? despawn it first)", g_watch_id); g_watch = 0; }
}
static void FakeGaugeHide(const char* why);
static void SlotForget(uint64_t a) { for (int k = 0; k < N3T_SLOTS; ++k) if (a && g_slot_act[k] == a) { g_slot_native[k] = 0; g_slot_act[k] = 0; g_slot_chr[k] = 0; g_slot_ih[k] = 0; g_sph[k].phase = 0; } }
static int DespawnDeadDefer(int idx);
static int Despawn2(int idx, int deferDead) {
    FakeGaugeHide("despawn");
    if (idx < 0 || idx >= g_nsp) { Log("DESPAWN #%d: no such spawned actor (have %d)", idx, g_nsp); return 0; }
    uint64_t a = g_sp_actor[idx], cur[1024]; int n = Actors(cur, 1024), found = 0;
    for (int i = 0; i < n; ++i) if (cur[i] == a) found = 1;
    if (!found) { Log("DESPAWN #%d %p: not in actor table any more (already gone)", idx, (void*)a); SlotForget(g_sp_actor[idx]); g_sp_actor[idx] = 0; g_sp_handle[idx] = 0; return 0; }
    if (deferDead && DespawnDeadDefer(idx)) return 1;
    if (g_aw.a == a) g_aw.a = 0;  // no SetAwareFlg retry on the deleted boss (user 2026-12-22 crash)
    if (g_mon.a == a) g_mon.a = 0;
    ActorDelete(a);
    Log("DESPAWN #%d %p: native delete 2BF7E8 called", idx, (void*)a);
    SlotForget(g_sp_actor[idx]); g_sp_actor[idx] = 0; g_sp_handle[idx] = 0;
    return 1;
}
static int Despawn(int idx) { return Despawn2(idx, 0); }
// Character::FadeOut(id, frames) (VM 238DC40): live = wrapper[0]; c = [live+0x20]; if c: 2BC5DC(c+0x240, 0.0f target, frames) -- a lerp {start,target,cur,t,dur}
// toward alpha 0. Mission scripts call it with f30 and follow with Character::Delete. Does not free the actor; Despawn later does. (ported from work-src529, 13:50 fade build)
static __attribute__((noinline)) int FadeOutActor(int idx, float frames) {
    if (idx < 0 || idx >= g_nsp || !g_sp_actor[idx]) return 0;
    uint64_t a = g_sp_actor[idx], cur[1024], c = 0; int n = Actors(cur, 1024), found = 0;
    for (int i = 0; i < n; ++i) if (cur[i] == a) found = 1;
    if (!found) { Log("FADEOUT #%d %p: not in actor table any more", idx, (void*)a); return 0; }
    const int fr = ActorFadeStart(a, frames, &c);  // common/boss_spawn.h
    if (fr == 0) { Log("FADEOUT #%d %p: no fade component at +0x20", idx, (void*)a); return 0; }
    if (fr < 0) { Log("FADEOUT #%d: exception in 2BC5DC", idx); return 0; }
    Log("FADEOUT #%d %p: native fade 2BC5DC(%p+0x240, 0, %.0f) started", idx, (void*)a, (void*)c, frames);
    return 1;
}
// #6185 summon death toggles. Native Character::EnemyForceKill (VM 238D504) / EnemyForceKillWithItemDrop (VM 238DAA0) both call the death component
// 786C84(comp = actor+0x3B0, dmg 0, type 0, r9 -1, drop, force 1, 0, 0, notify 1) guarded by actor+0xAB84 == -1; the only difference is drop (arg 5):
// 786C84 hands it to the death/drop handler 1FFFEDC(comp, type, drop) and sets death-message bit 0x8000 when it is 0 (no item drop).
// With force = 1 the HP-floor guard (hp+0x188 bit 1, cleared through EC4C5C(hp+0x178,1,-1)) is bypassed, so it kills a boss that sits at HP 1 waiting for its death blow.
// 786C84 returns at once when hp+0x48 == 1 (already dead), so a second call is harmless. Ally bridge 458: Yamagata 'kill last 1' -> loot pillars + Amrita.
static int g_cfg_loot = 0, g_cfg_deathblow = 1, g_cfg_cutscene = 0, g_cfg_fin_timeout = 6000;
// #7465/#7467 [Summon] KiBreakNoFinisher (default 0): no grapple finisher on a watched boss, gold Ki bar while it is Ki-broken, HP-0 window (see NfTick).
static int g_cfg_nofin = 0, g_cfg_nofin_ms = 1000;
// #38077: a Boss Matches session (practice 0) starts with the Boss Match defaults: boss loot OFF and no-finisher / HP-0 window OFF (live only, not saved).
// A Practice session keeps whatever was set; the user's own values come back when the Boss Match ends (BossMatchRestore in TrainStop). The boss itself is CPU-controlled in a Boss Match (IhDefaultSession), summons included (SlotIdleDefault).
static void BossMatchDefaults(void); static void BossMatchRestore(const char* why); static int g_bmd_on, g_bmd_loot, g_bmd_nofin;  // stash of the user's values while a Boss Match runs
static void MvSet(const uint32_t* ids, int n); static int MvForce(uint32_t id); static volatile LONG g_mv_hooked; static volatile int g_mv_nblock; static volatile LONG g_mv_vetoes, g_mv_rerolls;  // #9928 move toggles (defined before KiBreakTick)
static void BhStart(uint32_t handle); static void IhStop(const char* why, int failed); static void IhDefault(int fresh); static void IhDefaultSession(void); static int IhWantIdle(void); static int IhAdoptBossHold(uint32_t handle, uint64_t actor);
static int HpDmgHookInstall(const char* who); static void NfInstallHooks(void); static void NfBreakNow(uint64_t st, const char* why, uint64_t a); static uint64_t NfFirstBoss(void); static int NfPrimeHold(uint64_t a, DWORD ms);
static void NfTraceStart(DWORD ms); static void NfSnap(int diff);
static int g_nf_clear101 = 1; static LONG g_nf_n101;  // #8827 [Summon] KiBreakHp0ClearDeathBlow (run time 'nofin101 0|1')
static int g_nf_kirow_unbreak = 1;  // #8827 [Summon] KiBreakGoldUnbreak (run time 'nofinunbreak 0|1')
static int g_nf_nonlethal = 1, g_nf_prime = 1, g_nf_hprow_ok;  // g_nf_prime: [Summon] KiBreakHp0Prime / 'nofinprime 0|1' (Ki 0.5 prime at the HP floor)
// #9319 [Summon] KiBreakHp0NonLethal (run time 'nofinnl 0|1'), see NfHpDamage
// #9542 [Summon] KiBreakKneelBlockAll (default 1, run time 'nofinkneelall 0|1'): the native kneel (ctrl+0x994 = 0x27 + 668D74 AI-off + actor+0x91B) is also
// blocked on a watched boss whose Ki is <= 0 / broken at HP > 0 (normal Ki breaks), not only in the HP-0 window. [Summon] KiBreakHp0AiHold (default 1,
// 'nofinaihold 0|1'): the boss AI is held off (668D74, re-applied every 100 ms) for the whole HP-0 window = no Ki-broken moves / dashes there.
static int g_nf_kneelall = 1, g_nf_hp0aihold = 1;
// #9579 [Summon] KiBreakBareFix (default 1, run time 'nofinbare 0|1') / KiBreakBareMs (default 200): a 'bare' Ki break (state 0x23 from ctrl+0x1060 bit 0x3A only,
// none of the stagger action's runtime bits 62/45/33; user log 00:56:24: Ki crossed 0 at -11.2 during a boss attack, no hit reaction, break bit set 670 ms
// later) plays no stagger: the boss stands crouched for the 3.8 s break timer with hit reactions off = the 'death stance' (vanilla: grapple bait, which
// KiBreakNoFinisher blocks). After KiBreakBareMs of bare break at HP > 0 the break is cancelled (bit 0x3A + ctrl+0xA8 bit 41 cleared, timer ctrl+0x1014 0)
// and the Ki is set to 0.5 (raw), so the boss acts again and the next hit that lands breaks it natively with the real stagger.
static int g_nf_barefix = 1, g_nf_bare_ms = 200;
// #9895 [Summon] KiBreakActFix (default 1, run time 'nofinact 0|1'): a NORMAL Ki break (stagger bits set, so not bare) whose boss action swaps mid-break
// (live catch 02:53:59 Yoritomo: break action 0x4E4C at +0/+157/+407 ms, then 0x4E3E at +1000 and 0x4E40 at +3.5 s while 0x23 stayed 1 = crouched
// 'death stance'). The break action is learned in the first KiBreakActLearnMs of the break; if the action then differs for KiBreakActFixMs while the
// boss is still Ki-broken at HP > 0 (inside KiBreakActFixWindowMs from the break start), the learned break action is requested again, at most
// KiBreakActFixMax times per break. KiBreakActFixMode 2 (default) = SetActionID's forced transition 66C4A8(state, id, 0, 0.0) (1C0A41C), 1 = the
// RequestActionTrans pending field state+0x2E4 (9A732C; its consumer is not traced).
// #9937 (03:12 F9 shots): re-requesting the START action was wrong - bad breaks also START on a bad id (0xFA6 / 0x4E3E). Now: while Ki-broken at HP > 0
// (HP-0 window excluded) and the boss action is in KiBreakActBadIds for KiBreakActFixMs, KiBreakActGoodId is requested instead (same mode 2/1 path),
// at most KiBreakActFixMax per break, >= KiBreakActFixGapMs apart, inside KiBreakActFixWindowMs. Defaults seen on Yoritomo (R7B35): bad 0x4E3E/0x4E40
// (hunched, wings folded) /0xFA6 (bare crouch), good 0x4E38 (upright, wings spread; 0x4E37 also good). Other bosses: set the ids in the ini.
static int g_nf_actfix = 1, g_nf_actfix_mode = 2, g_nf_actfix_ms = 100, g_nf_actfix_max = 3, g_nf_actfix_win = 4000, g_nf_actfix_learn = 400, g_nf_actfix_gap = 500;
static uint32_t g_nf_actbad[16], g_nf_actgood; static int g_nf_nactbad;  // ini = optional seed only (default empty); #9946: ids are LEARNED per boss
// #9946/#10069 learned ids per boss (key = training chr id, else gauge row id): good = the action held >= 300 ms in a REAL Ki-break stagger (0x23 + stagger
// bits 62/45/33); bad = the action seen in a bare break (bit 0x3A without stagger bits), log only. The swap fires on bare breaks only (see NfTick).
#include "moves/auto_stagger.h"  // user #23432/#23436: auto fallback stagger (hit-reaction action) when no real stagger was ever learned
// [Summon] KiBreakAutoStagger (default 1, run time 'nofinauto 0|1'): a bare / no-action Ki break with no learned GOOD id gets the boss's learned
// hit-reaction action (auto_stagger.h; saved as 'auto' in Nioh3Training_learned.ini). KiBreakAutoHoldMs (default 2500): while that forced action
// plays the BareFix cancel waits (the break is cancelled after it, as before), so the reaction is seen instead of being cut after 200 ms.
static int g_nf_autostag = 1, g_nf_autohold = 2500;
static struct { uint32_t id, good, bad[8]; int nbad; uint32_t autoId; AstStat st[AST_N]; } g_nf_lrn[8];
static void NfLrnSave(int l);
static int NfLrn(uint32_t id) { int f = -1; for (int i = 0; i < 8; ++i) { if (g_nf_lrn[i].id == id && id) return i; if (f < 0 && !g_nf_lrn[i].id) f = i; } if (f < 0) f = 0; memset(&g_nf_lrn[f], 0, sizeof g_nf_lrn[f]); g_nf_lrn[f].id = id;
    {   // #10069: learned ids persist per boss (g_dir/Nioh3Training_learned.ini [boss <chr id>]) so a new session starts with them
        char fp[MAX_PATH], sec[32], v[96]; TrFilePath(fp, "Nioh3Training_learned.ini"); snprintf(sec, sizeof sec, "boss %X", id);
        GetPrivateProfileStringA(sec, "good", "0", v, sizeof v, fp); g_nf_lrn[f].good = (uint32_t)strtoul(v, 0, 0);
        GetPrivateProfileStringA(sec, "auto", "0", v, sizeof v, fp); g_nf_lrn[f].autoId = (uint32_t)strtoul(v, 0, 0); if (AstSkipId(g_nf_lrn[f].autoId)) g_nf_lrn[f].autoId = 0;
        GetPrivateProfileStringA(sec, "bad", "", v, sizeof v, fp); for (const char* q = v; *q && g_nf_lrn[f].nbad < 8; ) { char* e; unsigned long x = strtoul(q, &e, 0); if (e == q) { ++q; continue; } if (x) g_nf_lrn[f].bad[g_nf_lrn[f].nbad++] = (uint32_t)x; q = e; } }
    return f; }
static void NfLrnSave(int l) { char fp[MAX_PATH], sec[32], v[96] = ""; TrFilePath(fp, "Nioh3Training_learned.ini"); snprintf(sec, sizeof sec, "boss %X", g_nf_lrn[l].id);
    snprintf(v, sizeof v, "0x%X", g_nf_lrn[l].good); WritePrivateProfileStringA(sec, "good", v, fp);
    snprintf(v, sizeof v, "0x%X", g_nf_lrn[l].autoId); WritePrivateProfileStringA(sec, "auto", v, fp);
    v[0] = 0; for (int i = 0; i < g_nf_lrn[l].nbad; ++i) { size_t n = strlen(v); snprintf(v + n, sizeof v - n, "%s0x%X", i ? "," : "", g_nf_lrn[l].bad[i]); } WritePrivateProfileStringA(sec, "bad", v, fp); }
static int NfActBadFor(int l, uint32_t id) { for (int i = 0; i < g_nf_nactbad; ++i) if (g_nf_actbad[i] == id) return 1; for (int i = 0; i < g_nf_lrn[l].nbad; ++i) if (g_nf_lrn[l].bad[i] == id) return 1; return 0; }
static int NfAstBad(void* ctx, uint32_t id) { return NfActBadFor((int)(intptr_t)ctx, id); }  // AstPick filter: the boss's learned bare-crouch ids
static void NfLrnBad(int l, uint32_t id) { if (!id || NfActBadFor(l, id) || g_nf_lrn[l].nbad >= 8) return; g_nf_lrn[l].bad[g_nf_lrn[l].nbad++] = id; NfLrnSave(l); }
static int g_nf_kneel = 0;  // HP-0 window: also the native kneel-down action once ([Summon] KiBreakHp0Kneel, run time 'nofinkneel 0|1'). Default 0 since user play
                            // 2026-10-16 15:41 (boss AI on): ForceKneelDown is the scripted death-blow kneel; 1 s after it the boss was in the finisher/down action
                            // (KIFINISHER 35=1 'HP floor (death blow)', 1078 ms) and the user did the finisher although the grapple target was blocked 67 frames.
static volatile int g_nf_gold;  // GoldWalk: a watched boss is Ki-broken or in its HP-0 window right now -> paint the Ki fill quad gold
// user #9133 'gold Ki bar does not return to normal when the Ki refills': the gold bar (full while broken) snapped to the real (low, refilling) Ki in the
// native colour, and an exhausted field lingering after state 0x23 ended kept it gold + full while the Ki refilled. Now gold ends with 0x23 (the native broken
// layout's own test, A6A34 = StateTest 0x23) / Ki > 0, and the bar blends back over KiBreakGoldFadeMs: tint gold -> native colours, fill full -> real Ki.
static int g_cfg_nf_fade = 350; static volatile float g_nf_goldw;  // [Summon] KiBreakGoldFadeMs (0 = instant); goldw = current blend weight (0 = native)
// user #9133 'at HP 0 the boss plays a death pose and ignores hits': every hit at HP 1 is lethal, so 786C84 takes its cond 0x27 revive branch each hit:
// 78700D SetHP 1, then death-blow pending (ctrl+0xEA0 = 1, or ctrl+0xA8 bit 46 = finisher-down 2C) and at 7870D6 ctrl+0xA8 bit 51 + action request 0x308
// (3F21A4(chr+0x2DC0, 0x308) when the actor has that action = the HP-floor / dying motion) -> the boss re-enters the HP-floor pose on every hit and its
// normal hit reaction (3F21A4 at 329C86 in the hit apply) is overridden. [Summon] KiBreakHp0Stagger = 1 (default): for a watched boss h_cond does SetHP 1
// itself and the stub skips 78700D..78714B (no death-blow pending, no 0x308 motion), so the HP-0 window keeps the native hit reaction + the A4F098 break.
static int g_nf_stagger = 1; static volatile LONG g_nf_n_stag; static int g_db_stub3;  // stub3: the 787004 stub has the 'al == 3 -> 78714B' path (bytes verified)
// #6643 death-blow revive. Logs 18:57 / 19:02: the native kill set the dead flag, then the boss came back at HP 1 (sensor 0->1->0), and a raw HP 0
// write was also undone. Cause (static RE, 786C84 after the damage apply 787268): once hp+0x48 == 1 (dead), unless actor+0x894 != 0,
//   786FFC  mov edx,27h / mov rcx,rdi / call 4893B8   ; CharacterConditionEvaluate(cond 0x27) = byte [chr+0x20D] bit 4 ("needs death blow")
//   787009  test al,al / jz 787058                   ; 0 -> 1FFFEDC(comp, type, drop): the normal death + drop handler
//   78700D  ... call 66C188(hp+0x38, 1)              ; 1 -> HP set to 1, dead flag cleared, +0xEA0 / 0x400000000000 = death-blow-pending state
// So the "HP floor" is a revive-to-1 inside the damage function. Fix: retarget that one call (E8 rel32) to a near stub. For the boss-mode / summoned
// boss with DeathBlowRequired=0, or during our own native force kill, a true cond 0x27 is reported as false, so the game takes its own death path
// in the same call (no timing change, no memory writes to the actor). BL (= 786C84 arg 5, drop) feeds 1FFFEDC and the "no drop" bit 0x8000
// (test bl,bl at 787219); the stub clears BL when the C detour returns 2 (natural kill with BossLoot=0 -> no drop, as before).
typedef uint8_t (*CondFn)(uint64_t, uint32_t);
static CondFn o_cond;
static volatile uint64_t g_db_act, g_kill_act;  // boss-mode boss actor (BossTick), actor being force-killed by ForceKillActor
static volatile LONG g_db_logs;
static volatile uint64_t g_killHideAct;  // #6711: actor killed inside the damage function (h_cond skip); GaugeTick hides its bar on the next pump tick
static void GaugeHideOnKill(uint64_t a, const char* why);
static void BossKilledNow(uint64_t a, const char* why);
static void KillFadeNow(uint64_t a);
static int ActorDeadNow(uint64_t a, int* dead, uint64_t* cur, uint64_t* mx);
static int g_db_done;  // BossTick: the HP-floor / finisher native kill of this boss-mode session was issued
// #7234 'after the kill cutscene the boss should die like in the real mission'. Log 22:52: CutsceneOnKill=1 - the first finisher's lethal hit went through the
// cond 0x27 revive (boss back to HP 1), the force kill at the finisher end did nothing (no 'DEATHBLOW skip' line: 786C84 left early or took the actor+0x894
// revive), the boss stood at HP 1 for 13 s until a 2nd finisher, then the body waited BodyFadeDelayMs (25 s). Now, with CutsceneOnKill / BossLoot, a lethal hit
// while the boss is already at HP 1 AND in the finisher/down state (death sensor 1, sampled every pump frame BEFORE the hit: g_fin_live) skips the revive,
// so the first finisher's own hit kills natively (death animation follows the finisher, drop per BossLoot) = the mission kill. Normal hits at HP 1 still revive.
static volatile uint64_t g_fin_live;  // BossTick: actor at HP <= 1 and in the finisher state right now (CutsceneOnKill / BossLoot with DeathBlowRequired=1)
static volatile uint64_t g_nf_act[4];  // KiBreakNoFinisher watched bosses (defined with the NfTick code)
static __attribute__((noinline)) uint8_t h_cond(uint64_t comp, uint32_t cond) {
    uint8_t r = o_cond(comp, cond);
    if (cond == 0x27 && g_cfg_nofin) {  // #7467 live 04:05: a hit at HP 1 in the HP-0 window killed the boss natively here (cond 0x27 false once its break
        uint64_t a = 0;                  // ended) -> a watched boss always takes the revive-to-HP-1 branch; NfTick clears the death-blow flag and decides
        if (Rd64(comp, &a) && a && a != g_kill_act) for (int i = 0; i < 4; ++i) if (g_nf_act[i] == a) {
            if (!g_nf_stagger || !g_db_stub3) return 1;  // native revive branch (HP 1 + death-blow pending + HP-floor motion)
            uint64_t st = 0; if (!Rd64(a + 0x3A0, &st) || !st) return 1;
            __try { ((void (*)(uint64_t, uint64_t))GrFn(0x66C188))(st + 0x38, 1); } __except (EXCEPTION_EXECUTE_HANDLER) { return 1; }  // = 787010..787020
            { LONG k = InterlockedIncrement(&g_nf_n_stag); if (k <= 10 || k % 50 == 0) Log("NOFIN boss %p lethal hit at HP floor #%ld: HP 1, death-blow pending + HP-floor motion 0x308 skipped (KiBreakHp0Stagger)", (void*)a, k); }
            return 3;  // stub: skip to 78714B (after the 0x308 request)
        }
    }
    if (!r || cond != 0x27) return r;
    uint64_t a = 0; if (!Rd64(comp, &a) || !a) return r;
    int forcing = a == g_kill_act, finisher = g_cfg_deathblow && (g_cfg_cutscene || g_cfg_loot) && a == g_fin_live && a == g_db_act;
    if (!forcing && g_cfg_nofin) return r;  // #7467: KiBreakNoFinisher owns the HP floor (2 s window, then NfTick's force kill)
    if (!forcing && !finisher &&(g_cfg_deathblow || (a != g_db_act && !InSp(a)))) return r;
    g_killHideAct = a;  // #6711: not from inside the damage function, the HUD is touched on the pump tick
    if (finisher) g_db_done = 1;  // BossTick: no extra force kill at the finisher end
    if (InterlockedIncrement(&g_db_logs) <= 20) Log("DEATHBLOW skip: actor %p lethal hit, death-blow revive (cond 0x27) skipped -> native death (%s, drop %s)", (void*)a, forcing ? "force kill" : finisher ? "first finisher, CutsceneOnKill" : "DeathBlowRequired=0", forcing ? "per kill call" : g_cfg_loot ? "game" : "off");
    return (forcing || g_cfg_loot) ? 0 : 2;
}
static int HookDeathBlowCond(void) {
    uint8_t* site = (uint8_t*)(B + Grva(0x787004));
    static const uint8_t pre[8] = {0xBA, 0x27, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xCF};
    if (!Grva(0x787004) || !Grva(0x787219) || memcmp(site - 8, pre, 8) || site[0] != 0xE8 ||
        site[5] != 0x84 || site[6] != 0xC0 || site[7] != 0x74 || (site[8] != 0x4B && site[8] != 0x52) ||
        memcmp(site + 9 + site[8], "\x44\x8A\xC3", 3) || memcmp((void*)(B + Grva(0x787219)), "\x84\xDB\x75\x08", 4)) { Log("DEATHBLOW hook 787004: bytes mismatch, DeathBlowRequired=0 falls back to the native kill only"); PSkip_Off("Training", "DEATHBLOW hook 787004", "DeathBlowRequired");  /* #163749 */ return 0; }
    uintptr_t prev = (uintptr_t)(site + 5) + *(int32_t*)(site + 1);
    uint8_t* stub = 0;
    for (uintptr_t a = ((uintptr_t)site - 0x70000000) & ~0xFFFFull; a < (uintptr_t)site + 0x70000000 && !stub; a += 0x10000)
        stub = (uint8_t*)VirtualAlloc((void*)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) { Log("DEATHBLOW hook: no near stub"); return 0; }
    // sub rsp,28h; mov rax,h_cond; call rax; add rsp,28h;
    // #9133: cmp al,3; jne L; add rsp,8 (drop the return to 787009);
    //   v2.02: mov r12b,1; mov r14d,308h (register state of the native revive path at 78714B); mov rax,78714B; jmp rax
    //   DLC2:  mov r15b,1; mov r9d,1     (register state of the native revive path at 78714B; r14d is zero-reg, r12b is input flag); mov rax,78714B; jmp rax
    // L: cmp al,2; jne ret; xor bl,bl; xor eax,eax; ret
    static const uint8_t code[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x28,
                                   0x3C, 0x03, 0x75, 0x19, 0x48, 0x83, 0xC4, 0x08, 0x41, 0xB4, 0x01, 0x41, 0xBE, 0x08, 0x03, 0x00, 0x00, 0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0,
                                   0x3C, 0x02, 0x75, 0x04, 0x30, 0xDB, 0x31, 0xC0, 0xC3};
    memcpy(stub, code, sizeof code); *(uint64_t*)(stub + 6) = (uint64_t)h_cond; *(uint64_t*)(stub + 39) = B + Grva(0x78714B);
    // 78700D..78714B as expected (v2.02: mov rax,[rdi]; mov edx,1 ... / 7870E4 mov r14d,308h / 78714B call 2086D4;
    // DLC2: mov rax,[rdi]; mov r13d,1 ... mov r15b,r13b / 7870E4 movabs rcx,8000000000000h; mov edx,308h / 78714B-6 mov r9d,1; call 2086D4): else al == 3 is never returned
    {   int s3_v202 = 0, s3_dlc2 = 0;
        if (Grva(0x78700D) && Grva(0x7870E4) && Grva(0x78714B) && Grva(0x2086D4) && Grva(0x66C188)) {
            const uint8_t* r0d = (const uint8_t*)(B + Grva(0x78700D));
            const uint8_t* t = (const uint8_t*)(B + Grva(0x78714B));
            int call_ok = t[0] == 0xE8 && (uintptr_t)(t + 5) + *(int32_t*)(t + 1) == B + Grva(0x2086D4);
            s3_v202 = call_ok && !memcmp(r0d, "\x48\x8B\x07\xBA\x01\x00\x00\x00", 8) && !memcmp((void*)(B + Grva(0x7870E4)), "\x41\xBE\x08\x03\x00\x00", 6);
            s3_dlc2 = call_ok && !memcmp(r0d, "\x48\x8B\x07\x41\xBD\x01\x00\x00\x00", 9) && !memcmp(r0d + 0x1F, "\x45\x8A\xFD", 3) &&
                      !memcmp((void*)(B + Grva(0x7870E4)), "\x48\xB9\x00\x00\x00\x00\x00\x00\x08\x00\xBA\x08\x03\x00\x00", 15) &&
                      !memcmp(t - 6, "\x41\xB9\x01\x00\x00\x00", 6);
            if (s3_dlc2) {
                static const uint8_t dlc2_regs[9] = {0x41, 0xB7, 0x01, 0x41, 0xB9, 0x01, 0x00, 0x00, 0x00};  // mov r15b,1; mov r9d,1
                memcpy(stub + 28, dlc2_regs, 9);
            }
        }
        g_db_stub3 = s3_v202 || s3_dlc2;
        Log("DEATHBLOW hook 787004: HP-floor stagger path (KiBreakHp0Stagger) %s", g_db_stub3 ? (s3_dlc2 ? "available (DLC2)" : "available") : "OFF (bytes differ)"); if (!g_db_stub3) PSkip_Off("Training", "DEATHBLOW HP-floor stagger path 787004", "KiBreakHp0Stagger");  /* #163749 */ }
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof code);
    o_cond = (CondFn)prev;
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(site + 5));
    DWORD old; VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    InterlockedExchange((volatile LONG*)(site + 1), rel);
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("DEATHBLOW hook 787004 ok: cond 0x27 revive call -> stub %p (previous target rva %llX)", stub, (unsigned long long)(prev - B));
    return 1;
}
// #7234: 786C84 leaves at once while [comp+8]+0xEB2 != 0 (786CEC) and revives to HP 1 without cond 0x27 while actor+0x894 != 0 (786F7E): the post-finisher
// force kill of the 22:52 log did nothing. unblock = 1 (BossTick retries only) clears those two bytes for the kill call and puts them back if the boss lived.
static __attribute__((noinline)) int ForceKillActorEx(uint64_t live, int drop, const char* why, int unblock) {
    if (!live) return 0;
    const uint32_t ad = TrIsDlc2() ? 0x10u : 0u, cd = TrIsDlc2() ? 4u : 0u;
    uint32_t flag = 0; uint64_t comp = 0, h = 0, c8 = 0; int dead = 0; uint8_t eb2 = 0xFF, f894 = 0xFF;
    __try { flag = *(uint32_t*)(live + 0xAB84u + ad); comp = *(uint64_t*)(live + 0x3B0); if (Rd64(live + 0x3A0, &h) && h) dead = *(int*)(h + 0x48) == 1;
            if (comp && Rd64(comp + 8, &c8) && c8) eb2 = *(uint8_t*)(c8 + 0xEB2u + cd); f894 = *(uint8_t*)(live + 0x894u + ad); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    if (dead) { Log("KILL %s %p: already dead (hp+48 == 1), nothing to do", why, (void*)live); return 0; }
    if (flag != 0xFFFFFFFFu || !comp) { Log("KILL %s %p: guard refused (+ab84=%08X comp=%p; the script natives need +ab84 == -1)", why, (void*)live, flag, (void*)comp); return 0; }
    int cleared = 0;
    if (unblock) { __try { if (c8 && eb2 && eb2 != 0xFF) { *(uint8_t*)(c8 + 0xEB2u + cd) = 0; cleared |= 1; } if (f894 && f894 != 0xFF) { *(uint8_t*)(live + 0x894u + ad) = 0; cleared |= 2; } } __except (EXCEPTION_EXECUTE_HANDLER) { } }
    g_kill_act = live;  // h_cond: a force kill really kills (no death-blow revive to HP 1)
    __try { ((void (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t))GrFn(0x786C84))(comp, 0, 0, 0xFFFFFFFFull, drop ? 1 : 0, 1, 0, 0, 1); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_kill_act = 0; Log("KILL %s: exception %08lX", why, GetExceptionCode()); return 0; }
    g_kill_act = 0;
    { uint64_t c = 1, m = 0; int dd = 0; int ok = ActorDeadNow(live, &dd, &c, &m);
      if (!ok && cleared) { __try { if (cleared & 1) *(uint8_t*)(c8 + 0xEB2u + cd) = eb2; if (cleared & 2) *(uint8_t*)(live + 0x894u + ad) = f894; } __except (EXCEPTION_EXECUTE_HANDLER) { } }
      Log("KILL %s %p: native EnemyForceKill%s 786C84 called -> %s (hp+48 %d, HP %llu / %llu; gates before: chr+EB2 %u, actor+894 %u%s)", why, (void*)live, drop ? "WithItemDrop" : "", ok ? "dead" : "still alive",
          dd, c, m, eb2, f894, cleared ? (ok ? ", cleared for the kill" : ", cleared for the kill and restored") : ""); }
    BossKilledNow(live, why);  // #6711 / #6774: boss mode end + bar off the moment the kill is applied (pump thread, after 786C84 returned)
    return 1;
}
static int ForceKillActor(uint64_t live, int drop, const char* why) { return ForceKillActorEx(live, drop, why, 0); }

// ---- trace hooks
static DynFn o_dyn;  // DynFn: common/boss_spawn.h
static uint32_t h_dyn(uint32_t a0, const float* p, float yaw, uint32_t a4, uint32_t a5, uint32_t a6) {
    float pp[4] = {0}; if (p) memcpy(pp, p, 16);
    uint32_t r = o_dyn(a0, p, yaw, a4, a5, a6);
    Log("TRACE CreateDynamic a0=%u (0x%X) pos=%.1f %.1f %.1f yaw=%.2f a4=%u a5=%u a6=%u -> %u (0x%X) ret=%p",
        a0, a0, pp[0], pp[1], pp[2], yaw, a4, a5, a6, r, r, (void*)((uintptr_t)__builtin_return_address(0) - B));
    return r;
}
typedef void (*LoadChrFn)(uint64_t, uint32_t);
static LoadChrFn o_lchr;
static volatile uint64_t g_loader;
static void h_lchr(uint64_t loader, uint32_t id) {
    g_loader = loader;
    Log("TRACE Load::Character id=%u (0x%X) loader=%p ret=%p", id, id, (void*)loader, (void*)((uintptr_t)__builtin_return_address(0) - B));
    o_lchr(loader, id);
}

// registry message post 60BE48(reg, &pair{obj, ctrl}): every script->placement message (SetDoorControl*, SetStatusPlacement, ...) goes through it. Log-only trace (bridge 4718): vtable RVA, placement id (+8), dwords +0x10/+0x14.
typedef void (*PostFn)(uint64_t, uint64_t*);
static PostFn o_post; static volatile LONG g_post_trace = 0;  // #106727 (reports #77/#80): off unless [Debug] PostTrace=1; each line is a synchronous file open+write+close on the game thread
static __attribute__((noinline)) void h_post(uint64_t reg, uint64_t* pair) {
    static volatile LONG n; if (g_post_trace && InterlockedIncrement(&n) < 20000) { uint64_t o = pair ? pair[0] : 0; uint64_t vt = 0, v10 = 0; uint32_t id = 0;
        __try { vt = *(uint64_t*)o; id = *(uint32_t*)(o + 8); v10 = *(uint64_t*)(o + 0x10); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        Log("TRACE Post vtbl=+%llX id=%u (0x%X) w10=%08X w14=%04X ret=%p", (unsigned long long)(vt - B), id, id, (uint32_t)v10, (uint32_t)(v10 >> 32) & 0xFFFF, (void*)((uintptr_t)__builtin_return_address(0) - B)); }
    o_post(reg, pair);
}
// ---- command channel: worker thread reads the file, game thread executes
static char g_cmd[4096];
static volatile LONG g_have;

typedef void (*LogFn)(const char*, ...);
typedef void (*PlugFn)(uintptr_t, const char*, LogFn);
static PlugFn g_plug;
// ---- spawn <charId> [dist] : Load::Character request (3F9E58 id,2,0), wait until resource entry +2C8 is ready, then CreateDynamic
static int g_cfg_ownwait;
static void SummonFinish(uint32_t h, uint32_t bgm);
static struct { uint32_t id, owner, bgm; float dist; DWORD t0, tOwn; int active, boss, slot; } g_sp;
