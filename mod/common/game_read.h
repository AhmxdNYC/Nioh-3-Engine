// Fault-safe reads of game memory shared by the boss-logic headers (rewrite M8, docs/dev/rewrite-m8.md).
// Needs Rd64 from training.c (or the test stub) before it is included.
#pragma once
// Copy n bytes from game address a; 0 when the range faults (out may then hold a partial copy).
static __attribute__((noinline)) int GameRead(uint64_t a, void* out, size_t n) {
    __try { memcpy(out, (const void*)(uintptr_t)a, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// Typed fault-safe loads (one volatile load each); *o is written only when the load succeeds (rewrite M8 problem 5).
static __attribute__((noinline)) int GameRead32(uint64_t a, uint32_t* o) { __try { *o = *(volatile uint32_t*)(uintptr_t)a; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) int GameRead16(uint64_t a, uint16_t* o) { __try { *o = *(volatile uint16_t*)(uintptr_t)a; return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
// The actor's action controller ctrl = [[actor+0x3B0]+8] (AI component +8); 0 when either link is missing or unreadable.
// ai = [actor+0x3B0] (the actor's AI block), ctrl = [ai+8]; *aiOut gets ai when the caller needs it too (ActLogTick -> AlActorChr).
static uint64_t ActorCtrlAi(uint64_t actor, uint64_t* aiOut) {
    uint64_t ai = 0, ctrl = 0;
    if (aiOut) *aiOut = 0;
    if (!actor || !Rd64(actor + 0x3B0, &ai) || !ai) return 0;
    if (aiOut) *aiOut = ai;
    if (!Rd64(ai + 8, &ctrl)) return 0;
    return ctrl;
}
static uint64_t ActorCtrl(uint64_t actor) { return ActorCtrlAi(actor, 0); }
// Per-spawn poll record shared by AutoBind and AutoMoves: a metadata spawn slot is watched every SPAWN_POLL_MS until its result is stable
// (no news for SPAWN_STABLE_MS, after SPAWN_MIN_MS) or SPAWN_MAX_MS passed; a despawned / replaced actor restarts the record.
enum { SPAWN_POLL_MS = 250, SPAWN_STABLE_MS = 6000, SPAWN_MIN_MS = 8000, SPAWN_MAX_MS = 30000 };
typedef struct { uint64_t a; uint32_t chr; DWORD t0, tNext, tLast; int done; } SpawnWatch;
static int SpawnChanged(const SpawnWatch* w, uint64_t a, uint32_t chr) { return a != w->a || (a && chr != w->chr); }
static void SpawnStart(SpawnWatch* w, uint64_t a, uint32_t chr, DWORD now) { w->a = a; w->t0 = w->tLast = now; w->chr = a ? chr : 0; }
// 1 = poll this slot now (and schedule the next poll).
static int SpawnDue(SpawnWatch* w, DWORD now) { if (!w->a || w->done || now < w->tNext) return 0; w->tNext = now + SPAWN_POLL_MS; return 1; }
// "timeout" / "stable" when the record should be finalised now, else 0. seen = something was found.
static const char* SpawnVerdict(const SpawnWatch* w, DWORD now, int seen) {
    const DWORD age = now - w->t0;
    if (age > SPAWN_MAX_MS) return "timeout";
    if (age > SPAWN_MIN_MS && seen && now - w->tLast > SPAWN_STABLE_MS) return "stable";
    return 0;
}
