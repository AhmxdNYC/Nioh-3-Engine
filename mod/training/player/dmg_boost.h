#pragma once
// user 2026-12-25: Shift + J = "Your damage x100" on / off, to speed through a mission.
// Session only (never saved, off at every game start), offline only (the key refuses online / co-op and the tick turns it off if the game goes
// online). Scales the HP damage (PstDmgScale, hit apply 329890) and the Ki damage (PstKiDamage, 329E9D) of hits whose ATTACKER is the player
// (325F40(hit) == the player) and whose victim is not the player. Summons, soul cores, bosses: untouched. Boss stats / AI untouched.
// While it is on, the style meter gets no hit events (no fake scores).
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
