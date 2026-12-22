// boss_gauge_calc.h - the boss HP bar rules, pure (no game access). One copy for every user:
//   Nioh3Bosses.dll (tools/bosses: the boss HP bar tool), BossInsert's own logic (bossinsert/boss_insert.h) and
//   Training's no-BossInsert fallback (training/bi_access.h). Moved here from those two headers (tools plan S8 / batch A2): they
//   used to carry the same rows twice and tests/bi_fallback_test.c had to prove the copies equal.
// Tests: mod/tools/bosses/tests/bosses_calc_test.c, mod/bossinsert/tests/boss_insert_test.c.
#pragma once
#include <stdint.h>

// #153920: CreateDynamic 1C0C5E0 keys its actor by the OWNER placement: handle = 0x10000000 | owner id. A second call with an owner
// whose dynamic actor is still alive returns the same handle and spawns nothing.
#define N3_DYN_HANDLE(owner) (0x10000000u | (uint32_t)(owner))
// Owner rule: needFree = take only an owner with no live dynamic actor; otherwise skip only `reserved` while its actor lives.
// dynAlive = ActorByHandle(N3_DYN_HANDLE(id)) != 0.
static inline int N3OwnerBusy(uint32_t id, uint32_t reserved, int needFree, int dynAlive) {
    if (!dynAlive) return 0;
    return needFree || (reserved && id == reserved);
}

// TASK #154174: ShowBossGauge 1D115D4(id0, id1, id2) rebuilds every row; a lone bar always goes in slot 0, fight bar first.
static inline void N3GaugeIds(int mainShown, uint32_t mainId, int insShown, uint32_t insId, uint32_t out[3]) {
    out[0] = mainShown ? mainId : 0; out[1] = insShown ? insId : 0; out[2] = 0;
    if (!out[0]) { out[0] = out[1]; out[1] = 0; }
}
// Hiding one of two bars: the other still up = rebuild with it only (a native / force hide takes the whole HUD); last one = full hide.
enum { BH_NONE = 0, BH_REBUILD = 1, BH_FULL = 2 };
static inline int N3BarHideKind(int hidingShown, int otherShown) { return !hidingShown ? BH_NONE : otherShown ? BH_REBUILD : BH_FULL; }

// Private FindWrapper ids (a dynamic boss has no placement row, so the HUD is handed a fake id). Three disjoint ranges, n <= 0xFFF:
//   Training's fight bar 0x7FFF0001 + n, BossInsert's insert bar 0x7FFF2000 + n, the Bosses tool's bar 0x7FFE0000 + n.
#define N3_FIGHT_ID0 0x7FFF0001u
#define N3_BAR2_ID0 0x7FFF2000u
#define N3_TOOL_ID0 0x7FFE0000u
static inline uint32_t N3Bar2Id(uint32_t n) { return N3_BAR2_ID0 + (n & 0xFFFu); }
static inline uint32_t N3ToolBarId(uint32_t n) { return N3_TOOL_ID0 + (n & 0xFFFu); }
static inline int N3IsToolBarId(uint32_t id) { return (id & 0xFFFFF000u) == N3_TOOL_ID0; }
// Training's own ranges (its FindWrapper resolver answers only these)
static inline int N3IsTrainingBarId(uint32_t id) { return (id & 0xFFFF0000u) == 0x7FFF0000u; }
