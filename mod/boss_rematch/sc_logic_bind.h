// BossRematch side of the soul-core logic table (TASK #195806).
// Same names as soul_core_api.h. Bodies live in Nioh3SoulCores.dll. This header is not named soul_core*.h.
// A shared header: a TU that calls only one of these still compiles the rest (C4505).
#pragma warning(disable: 4505)
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "../shared/sc_abi.h"
#include <windows.h>

static SoulCoresApi* ScLogic(void) {
    static SoulCoresApi* p;
    if (p) return p;
    HMODULE m = GetModuleHandleW(L"Nioh3SoulCores.dll");
    if (!m) return 0;
    SoulCoresApi* (*get)(void) = (SoulCoresApi* (*)(void))GetProcAddress(m, "Nioh3SoulCores_GetApi");
    SoulCoresApi* a = get ? get() : 0;
    if (a && a->abi == SC_API_VERSION) p = a;
    return p;
}

static __declspec(noinline) const char* sc_call_name(int c) {
    SoulCoresApi* a = ScLogic();
    return a && a->call_name ? a->call_name(c) : 0;
}
static __declspec(noinline) int sc_move_sens_clamp(int x) {
    SoulCoresApi* a = ScLogic();
    if (a && a->move_sens_clamp) return a->move_sens_clamp(x);
    return x < SC_MOVE_SENS_MIN ? SC_MOVE_SENS_MIN : x > SC_MOVE_SENS_MAX ? SC_MOVE_SENS_MAX : x;
}
static __declspec(noinline) bool sc_call_valid(int c) {
    SoulCoresApi* a = ScLogic();
    return a && a->call_valid ? a->call_valid(c) != 0 : false;
}
static __declspec(noinline) bool sc_call_forms(int c) {
    SoulCoresApi* a = ScLogic();
    return a && a->call_forms ? a->call_forms(c) != 0 : false;
}
static __declspec(noinline) int sc_call_norm(int c) {
    SoulCoresApi* a = ScLogic();
    return a && a->call_norm ? a->call_norm(c) : c;
}
static __declspec(noinline) bool sc_call_game_path(int c) {
    SoulCoresApi* a = ScLogic();
    return a && a->call_game_path ? a->call_game_path(c) != 0 : false;
}
static __declspec(noinline) int sc_fast_speed_clamp(int x10) {
    SoulCoresApi* a = ScLogic();
    if (a && a->fast_speed_clamp) return a->fast_speed_clamp(x10);
    return x10 <= 0 ? 0 : x10 < SC_FAST_SPEED_MIN ? SC_FAST_SPEED_MIN : x10 > SC_FAST_SPEED_MAX ? SC_FAST_SPEED_MAX : x10;
}
static __declspec(noinline) float sc_fast_speed_mul(int x10, float sealMul) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_speed_mul ? a->fast_speed_mul(x10, sealMul) : 1.f;
}
static __declspec(noinline) const char* sc_fast_phase_name(int p) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_phase_name ? a->fast_phase_name(p) : "attack";
}
static __declspec(noinline) float sc_fast_edge_clamp(float v) {
    SoulCoresApi* a = ScLogic();
    if (a && a->fast_edge_clamp) return a->fast_edge_clamp(v);
    return !(v > 1.f) ? 1.f : v > SC_FAST_EDGE_MAX ? SC_FAST_EDGE_MAX : v;
}
static __declspec(noinline) int sc_fast_pose_ms_clamp(int v) {
    SoulCoresApi* a = ScLogic();
    if (a && a->fast_pose_ms_clamp) return a->fast_pose_ms_clamp(v);
    return v <= 0 ? 0 : v > SC_FAST_POSE_MS_MAX ? SC_FAST_POSE_MS_MAX : v;
}
static __declspec(noinline) float sc_fast_pose_mul(int wantMs, double naturalMs) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_pose_mul ? a->fast_pose_mul(wantMs, naturalMs) : 1.f;
}
static __declspec(noinline) double sc_fast_pose_learn(double learnedMs, double durMs, float mul) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_pose_learn ? a->fast_pose_learn(learnedMs, durMs, mul) : learnedMs;
}
static __declspec(noinline) float sc_fast_pose_tail_rate(int wantMs, double lenMs, double progMs, double heldMs = 0.0) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_pose_tail_rate ? a->fast_pose_tail_rate(wantMs, lenMs, progMs, heldMs) : 0.f;
}
static __declspec(noinline) float sc_fast_phase_mul(int phase, float attackMul, float startMul, float endMul) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_phase_mul ? a->fast_phase_mul(phase, attackMul, startMul, endMul) : attackMul;
}
static __declspec(noinline) bool sc_fast_at_first(int actPos, int firstIdx, float frame, int firstStart, int leadFrames) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_at_first ? a->fast_at_first(actPos, firstIdx, frame, firstStart, leadFrames) != 0 : false;
}
static __declspec(noinline) bool sc_fast_past_last(int actPos, int lastIdx, float frame, int lastEnd) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_past_last ? a->fast_past_last(actPos, lastIdx, frame, lastEnd) != 0 : false;
}
static __declspec(noinline) int sc_fast_chr_end(bool dataOk, int bursts, int untimed, int spawns, bool chainCut, bool everHit, int liveBursts, bool openNow, bool pastLast) {
    SoulCoresApi* a = ScLogic();
    if (a && a->fast_chr_end) return a->fast_chr_end(dataOk ? 1 : 0, bursts, untimed, spawns, chainCut ? 1 : 0, everHit ? 1 : 0, liveBursts, openNow ? 1 : 0, pastLast ? 1 : 0);
    return SC_FAST_CHR_BLOCK;
}
static __declspec(noinline) bool sc_fast_start_arm(bool certain, int actPos, int firstIdx, float frame, int firstStart, int leadFrames, int ageMs, int minAgeMs, float startMul) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_start_arm ? a->fast_start_arm(certain ? 1 : 0, actPos, firstIdx, frame, firstStart, leadFrames, ageMs, minAgeMs, startMul) != 0 : false;
}
static __declspec(noinline) bool sc_fast_hit_counts(bool usable, int actPos, int firstIdx, float frame, int firstStart, int leadFrames) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_hit_counts ? a->fast_hit_counts(usable ? 1 : 0, actPos, firstIdx, frame, firstStart, leadFrames) != 0 : false;
}
static __declspec(noinline) int sc_fast_group_phase(bool startOn, int msSinceArm, int startCapMs, int nDone, int nBlock, bool openAny, int msSinceLastClose, int graceMs) {
    SoulCoresApi* a = ScLogic();
    if (a && a->fast_group_phase) return a->fast_group_phase(startOn ? 1 : 0, msSinceArm, startCapMs, nDone, nBlock, openAny ? 1 : 0, msSinceLastClose, graceMs);
    return SC_FAST_PH_ATTACK;
}
static __declspec(noinline) bool sc_fast_spawn_moving(float fFirst, float fNow, int msSinceAdvance, float minLead, int holdMs) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_spawn_moving ? a->fast_spawn_moving(fFirst, fNow, msSinceAdvance, minLead, holdMs) != 0 : false;
}
static __declspec(noinline) bool sc_fast_hit_tail(int actKind, bool everHitAct, int lastEnd, float frame, bool colliderOpen) {
    SoulCoresApi* a = ScLogic();
    return a && a->fast_hit_tail ? a->fast_hit_tail(actKind, everHitAct ? 1 : 0, lastEnd, frame, colliderOpen ? 1 : 0) != 0 : false;
}
static __declspec(noinline) int sc_fast_chr_phase(bool dataOk, int actKind, bool inSpawnAct, bool everHitAct, bool colliderOpen, int ageMs, int minAgeMs, int capMs, float startMul, float endMul, bool holdEnd = false) {
    SoulCoresApi* a = ScLogic();
    if (a && a->fast_chr_phase) return a->fast_chr_phase(dataOk ? 1 : 0, actKind, inSpawnAct ? 1 : 0, everHitAct ? 1 : 0, colliderOpen ? 1 : 0, ageMs, minAgeMs, capMs, startMul, endMul, holdEnd ? 1 : 0);
    return SC_FAST_PH_ATTACK;
}
static __declspec(noinline) int sc_call_step(int c, int dir) {
    SoulCoresApi* a = ScLogic();
    return a && a->call_step ? a->call_step(c, dir) : c;
}
static __declspec(noinline) bool sc_call_moveable(int explicitCall, bool globalSteer) {
    SoulCoresApi* a = ScLogic();
    return a && a->call_moveable ? a->call_moveable(explicitCall, globalSteer ? 1 : 0) != 0 : false;
}
static __declspec(noinline) void sc_table_clear(ScCallTable* t) {
    SoulCoresApi* a = ScLogic();
    if (a && a->table_clear) a->table_clear(t);
    else if (t) t->n = 0;
}
static __declspec(noinline) int sc_table_get(const ScCallTable* t, uint32_t id) {
    SoulCoresApi* a = ScLogic();
    return a && a->table_get ? a->table_get(t, id) : -1;
}
static __declspec(noinline) bool sc_table_set(ScCallTable* t, uint32_t id, int call) {
    SoulCoresApi* a = ScLogic();
    return a && a->table_set ? a->table_set(t, id, call) != 0 : false;
}
static __declspec(noinline) int sc_table_parse(ScCallTable* t, const wchar_t* s) {
    SoulCoresApi* a = ScLogic();
    return a && a->table_parse ? a->table_parse(t, s) : 0;
}
static __declspec(noinline) void sc_vtab_clear(ScValTable* t) {
    SoulCoresApi* a = ScLogic();
    if (a && a->vtab_clear) a->vtab_clear(t);
    else if (t) t->n = 0;
}
static __declspec(noinline) int sc_vtab_get(const ScValTable* t, uint32_t id, int def) {
    SoulCoresApi* a = ScLogic();
    return a && a->vtab_get ? a->vtab_get(t, id, def) : def;
}
static __declspec(noinline) bool sc_vtab_set(ScValTable* t, uint32_t id, int v, int lo, int hi) {
    SoulCoresApi* a = ScLogic();
    return a && a->vtab_set ? a->vtab_set(t, id, v, lo, hi) != 0 : false;
}
static __declspec(noinline) int sc_vtab_parse(ScValTable* t, const wchar_t* s, int lo, int hi) {
    SoulCoresApi* a = ScLogic();
    return a && a->vtab_parse ? a->vtab_parse(t, s, lo, hi) : 0;
}
static __declspec(noinline) int sc_vtab_format(const ScValTable* t, wchar_t* b, size_t cap) {
    SoulCoresApi* a = ScLogic();
    if (a && a->vtab_format) return a->vtab_format(t, b, cap);
    if (b && cap) b[0] = 0;
    return 0;
}
static __declspec(noinline) float sc_core_speed(int x10, float universal) {
    SoulCoresApi* a = ScLogic();
    return a && a->core_speed ? a->core_speed(x10, universal) : universal;
}
static __declspec(noinline) int sc_table_format(const ScCallTable* t, wchar_t* b, size_t cap) {
    SoulCoresApi* a = ScLogic();
    if (a && a->table_format) return a->table_format(t, b, cap);
    if (b && cap) b[0] = 0;
    return 0;
}
