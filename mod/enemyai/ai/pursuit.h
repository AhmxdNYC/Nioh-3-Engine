// pursuit.h - [Pursuit]: enemies stay on you, and see what is in front of them (user 2026-12-24: "enemies de aggro too easily .. pursue the player aggressively more persistently after they're triggered. Excluding
// open field bosses"; "it feels like the enemy is just blind but we don't want an entire add pack to all agro the second you're in range some 50m away").
// What the game does (FINDINGS "What enemies see"): 15 m of sight, 55 degrees to each side, 25 degrees up. Whom he does not see he forgets in 11 seconds, beyond 33 m at once; then he walks home. Two more rules send him
// home while he sees you: a territory around his place (one in five), and both of you more than 10 m from it for 10 seconds.
// Pure part: tests/ai/pursuit_test.c. Game side: pursuit_tick.h.
#pragma once
#include <stdint.h>
#include <math.h>
#define PQ_FIGHT 1500.0f   // cm: he has you and you are this near = he is after you from now on
#define PQ_LEASH 2000.0f   // his territory grows by this while he is after you
// ---- after you ----
typedef struct { int on, wave, always; uint64_t seen; float x, z; int anchor; } PqHold;   // x, z: where it began; always: a battle scroll or a mission, he never lets go (user 2026-12-28 07:54: "They should never stop chasing the player in battle scrolls. They should never de-aggro")
enum { PQ_NO = 0, PQ_ON = 1, PQ_LOST = 2, PQ_FAR = 3, PQ_HOME = 4, PQ_SAFE = 5 };
// aware: he knows you. sees: nothing between you. d: cm to you. x, z: he. safe: you are at a shrine. PQ_ON = he keeps you in mind, anything else = the game's own rules, and why
static int PqStep(PqHold* h, uint64_t now, int aware, int sees, float d, float x, float z, int safe, int holdMs, float range, float home) {
    if (!aware) { h->on = h->anchor = 0; return PQ_NO; }
    if (h->always) { if (!h->anchor) { h->anchor = 1; h->x = x; h->z = z; } h->seen = now; h->on = 1; return PQ_ON; }   // whom he has noticed once he follows to the end: no distance, no time, no home
    if (safe) { h->on = 0; return PQ_SAFE; }
    if (sees || h->wave) h->seen = now;
    if (!h->on) { if (!(h->wave ? d <= range : sees && d <= PQ_FIGHT)) return PQ_NO; if (!h->anchor) { h->anchor = 1; h->x = x; h->z = z; } }
    int why = PQ_ON; if (d > range) why = PQ_FAR; else if (now - h->seen > (uint64_t)holdMs) why = PQ_LOST; else if (!h->wave && hypotf(x - h->x, z - h->z) > home) why = PQ_HOME;
    h->on = why == PQ_ON; return why; }
static float PqTerritory(float r) { return r <= 0 ? r : r + PQ_LEASH; }   // 0 = he has none
// ---- who has not noticed you ----
// the sight rows of the game that mean an ordinary watchful enemy. Not the rows with no sight at all (they are to be woken by something else) and not the ones that see 360 degrees without a limit
static int PqOrdinary(uint32_t row) { return row <= 3 || row == 6 || row == 7 || row == 0x0C || row == 0x0D || row == 0x12 || row == 0x13; }
// would you notice somebody who runs past there? d: flat distance, up: you above him (cm), off: degrees off his nose, speed: yours (cm/s), stealth: the game's own factor of your gear and arts (1 = none).
// Slowly = the game's own eyes only: sneaking stays what it was
static int PqNear(float d, float up, float off, float speed, float stealth, float reach) {
    if (speed < 250.0f || stealth <= 0 || d > reach * (stealth < 1 ? stealth : 1) || off > (d < 400.0f ? 85.0f : 75.0f)) return 0;
    up = fabsf(up); return up <= 600.0f && up <= (d > 150.0f ? d : 150.0f); }
// the noise of a fight: his friend has been fighting you for a while, right beside him, and you are near. One after the other, and only while few are on you
// So near that nobody can miss it (user 2027-01-01 19:42: "I was <5m away behind 2 ronin and fighting their teammates. They should've aggroed onto me immediately"): a fight of yours within PQ_BESIDE of him, whatever his eyes, his
// post in a base, how well you hide, how many are fighting already
#define PQ_BESIDE 1000.0f
#define PQ_BESIDE_MS 250
static int PqBeside(float toYou, float up, int fighting) { return fighting > 0 && toYou <= PQ_BESIDE && fabsf(up) <= 350.0f; }
static int PqHears(float toFriend, float up, float toYou, int friendMs, int fighting) { return toFriend <= 800.0f && fabsf(up) <= 300.0f && toYou <= 1800.0f && friendMs >= 1200 && fighting < 4; }
