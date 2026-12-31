// boss_reset_hit.h - 'Boss instant reset', the hit: one that would kill the player lands as PhSurviveHit plans it (player_hp.h) and asks the game thread to start
// the fight again. Every other hit is the game's. Falls and other deadly places stay the game's own death. Asked at both places a hit passes: the Combat
// tool's lethal decision (TrHpJudge) and the HP damage entry (player_hp_entry.h). First made by Zack7214 in public v2.0.29.
#pragma once
#include "../boss_reset_calc.h"
static volatile LONG g_brs_live;    // boss_reset.h BrsTick: a fight is there and the reset is ready
static volatile LONG g_brs_beaten;  // hit -> game thread
static int PlayerNativeHazard(uint64_t a);
static int PhSurviveApply(uint64_t hp, int dmg);
// dmg = what is written if the hit goes on, lands = what it takes in the end. Returns the damage to go on with.
static int BrsHit(uint64_t player, uint64_t hp, int dmg, int lands, const char* where) {
    uint64_t cur = 0;
    if (!g_brs_live || g_cfg_normal_death || dmg <= 0 || !Rd64(hp + 0x20, &cur) || !BrsLethal(cur, lands) || PlayerNativeHazard(player)) return dmg;
    const int d = PhSurviveApply(hp, lands);
    if (d < 0) return dmg;  // already dead
    InterlockedExchange(&g_brs_beaten, 1);
    static volatile LONG n; const LONG k = InterlockedIncrement(&n);
    if (k <= 40 || k % 50 == 0) Log("BOSS RESET hit #%ld (%s): %d on HP %llu would kill, lands as %d, the fight starts again", k, where, lands, (unsigned long long)cur, d);
    return d;
}
