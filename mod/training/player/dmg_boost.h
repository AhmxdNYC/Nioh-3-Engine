// dmg_boost.h - 'Your damage x100' (KeyDamageBoost, Shift + J): to get through a mission quickly. Never saved, off at every game start, offline only, not in a
// Boss Rush or Roguelike run. HP and Ki damage of the player's own hits on others; summons, soul cores and bosses as always. While it is on the hits carry
// N3CB_HIT_NO_SCORE (the Style Meter waits) and records see your damage as changed (assist_ctx_game.h). The key and the once-a-second check:
// boss_ai/boss_hotkeys_game.h. First made by Zack7214 in public v2.0.30. Test: Nioh3Training/tests/dmg_boost_test.c.
#pragma once
static volatile LONG g_dmgx = 1;  // 1 = off, else the multiplier
static inline int DmgxScale(int dmg, int mul, int atkPlayer, int vicPlayer) {
    if (mul <= 1 || !atkPlayer || vicPlayer || dmg <= 0) return dmg;
    const long long r = (long long)dmg * mul;
    return r > 0x3FFFFFFFLL ? 0x3FFFFFFF : (int)r;
}
static inline float DmgxScaleKi(float amt, int mul, int atkPlayer, int vicPlayer) {
    if (mul <= 1 || !atkPlayer || vicPlayer || !(amt > 0.0f)) return amt;
    const float r = amt * (float)mul;
    return r > 1.0e7f ? 1.0e7f : r;
}
