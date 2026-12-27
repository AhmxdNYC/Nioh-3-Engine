// user 2026-12-23 field boss instant reset: pure decisions (no game access). Needs player_hp.h (PhCantDieHit).
// Pure plan (tests/fieldboss_reset_test.c): dmg = the hit, cur / max = player HP before it. Returns the damage to apply, *preset = HP to write
// first (0 = leave it), *lethal = 1 when the hit was a kill that got saved.
static int FbrPlan(uint64_t cur, uint64_t max, int dmg, uint64_t* preset, int* lethal) {
    *preset = 0; *lethal = 0;
    if (dmg <= 0 || !max || (uint64_t)dmg < cur) return dmg;  // not lethal (or a heal): the game's own hit
    *lethal = 1;
    return PhCantDieHit(cur, max, dmg, preset);  // lethal: the Can't die plan (never into the low-HP band, no death reaction)
}
// Pure: armed? (online: 1 online, 0 offline, -1 unknown = treated as online)
static int FbrArmedCalc(int cfg, int session, int nativeSlot, int online, int loading, int player) { return cfg && !session && nativeSlot && online == 0 && !loading && player; }
// user 2026-12-23 fix: pure helpers for the reset start (tests/fieldboss_reset_test.c)
static float FbrDist2(const float* a, const float* b) { const float dx = a[0] - b[0], dz = a[2] - b[2]; return dx * dx + dz * dz; }
// the walked-from point: farther from the boss than the trigger point, within 3000 units of him and 2000 of the trigger point
static int FbrBackOk(float dBoss2, float dTrig2, float dMove2) { return dBoss2 > dTrig2 && dBoss2 <= 3000.0f * 3000.0f && dMove2 <= 2000.0f * 2000.0f; }
// user 2026-12-24 'Boss start: before the gate': the Boss tab's gate point (BossRematch, 3 m outside the trigger box) is the reset start
// when it is farther from the boss than the point the fight started at and within 8000 units of him (a stale point of another arena is not).
static int FbrGateOk(float dBoss2, float dTrig2) { return dBoss2 > dTrig2 && dBoss2 <= 8000.0f * 8000.0f; }
// before the gate with no Boss tab gate point (a field boss you walked up to): the walked-from point, 3000 ms before his bar when
// FieldBossBackMs is 0
static int FbrBackMsFor(int gate, int backMs) { return gate && backMs <= 0 ? 3000 : backMs; }
// a boss-specific entrance action (shared ids below 0x4E20: idle 0x2, 0x3FB, 0x0 ... are never replayed)
static int FbrIntroOk(uint32_t id) { return id >= 0x4E20 && id < 0xFFFF; }
// user 2026-12-23 fix 2: the dormant boss wakes within this radius of his spot: the ini value, else the distance the game itself started the fight
// at (clamped 250..1200; 400 when unknown)
static float FbrWakeRadius(int cfg, float learned) { if (cfg > 0) return (float)cfg; if (!(learned > 0.0f)) return 400.0f; return learned < 250.0f ? 250.0f : learned > 1200.0f ? 1200.0f : learned; }
static int FbrWakeCalc(float dist2, float radius) { return dist2 <= radius * radius; }
// user 2026-12-23 fix 3: the wake radius stays below the player's start distance, so the reset never wakes the boss at once (log 03:57: the
// start was the trigger point, 411 units, radius 410 -> woke after 109 ms). 0.75 x the start distance, at least 150.
static float FbrWakeRadiusFrom(int cfg, float learned, float startDist) {
    float r = FbrWakeRadius(cfg, learned);
    if (startDist > 0.0f && r >= startDist * 0.9f) r = startDist * 0.75f;
    const float lo = startDist > 0.0f && startDist * 0.75f < 150.0f ? startDist * 0.75f : 150.0f;
    return r < lo ? lo : r;
}
// hidden while dormant only when he has an entrance to come back with (a boss with none would stand invisible in his arena)
static int FbrHideWanted(int cfg, uint32_t intro) { return cfg && FbrIntroOk(intro); }
