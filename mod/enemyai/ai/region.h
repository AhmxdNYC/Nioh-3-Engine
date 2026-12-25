// region.h - who belongs WHERE (user 2026-12-24 19:26: "it still feels like enemies are just randomly placed. One encounter will have a snowclops and then I just never see him again .. there should
// be some sort of gradual transition in the variety between spawns as I travel"). Until then every group picked its guests on its own, and who had come lately was even made less likely.
// Now every kind of enemy has a smooth field over the map: strong in some stretches, gone in others, never a border. A guest is weighted with the field at the place of the group, so neighbours draw from the same few
// kinds, and on the way the cast changes one by one. Two layers: the family (water, undead, oni ..) in wide stretches, the kind in narrower ones. Whom the game itself puts there within RG_NATIVE counts more.
// What a group needs (spawn_plan.h) and who fits to it (family, faction) is asked first, as before: the region only says who of those.
// Measured over 30 worlds (tests/ai/region_test.c): a new kind that joins a group is met again within 250 m in 71 % of the cases, 3 times on average (before: 54 %, 1.7 times); two groups 60 m
// apart share one in 20 % of the cases, 200 m apart in 13 %, 450 m in 8 %, 1.2 km in 4 % (before: 9 %, then 6 to 7 % at any distance = nothing but chance). As many kinds of enemies in all as before.
// The fields come from one number: the world code, else one per game session, so a stretch keeps its face when you rest. Pure logic; tests: tests/ai/region_test.c
#pragma once
#include <stdint.h>
#include <math.h>
#include <string.h>
#define RG_FAM 42000.0f      // cm: how wide the stretch of a family is
#define RG_NAME 35000.0f     // ... and of a kind
#define RG_NATIVE 20000.0f   // the game's own enemies of so far around count
#define RG_TOP 180           // weight at the heart of a stretch, against 1 outside of it
#define RG_NAT 12.0f         // on top for a kind the game itself puts near by
#define RG_HOME 12           // from this weight on a kind is at home here
#define RG_LOW 0.55f         // below this value of its field a kind is not there at all
#define RG_HIGH 0.80f        // from this value on it is at its strongest
static uint32_t RgHash(uint64_t s, uint32_t what, int x, int z) { uint64_t h = s ^ (uint64_t)what * 0x9E3779B97F4A7C15ull ^ (uint64_t)(uint32_t)x * 0xBF58476D1CE4E5B9ull ^ (uint64_t)(uint32_t)z * 0x94D049BB133111EBull; h = (h ^ h >> 30) * 0xBF58476D1CE4E5B9ull; h = (h ^ h >> 27) * 0x94D049BB133111EBull; return (uint32_t)((h ^ h >> 31) >> 32); }
static float RgStep(float t) { return t * t * (3.0f - 2.0f * t); }
// 0 .. 1, smooth, about even: value noise on a grid of `cell`, every field with its own offset so that no two change at the same line
static float RgField(uint64_t s, uint32_t what, float x, float z, float cell) {
    const uint32_t o = RgHash(s, what, 0x7FFFFFF1, 3); const float u = x / cell + (float)(o & 1023u) / 1024.0f, v = z / cell + (float)(o >> 10 & 1023u) / 1024.0f; const int i = (int)floorf(u), j = (int)floorf(v); const float a = RgStep(u - (float)i), b = RgStep(v - (float)j);
#define RG_V(di, dj) ((float)(RgHash(s, what, i + (di), j + (dj)) >> 8) / 16777216.0f)
    const float p = RG_V(0, 0) * (1 - a) + RG_V(1, 0) * a, q = RG_V(0, 1) * (1 - a) + RG_V(1, 1) * a;
#undef RG_V
    return p * (1 - b) + q * b; }
// the weight of every kind at (x, z): 1 .. 180. fam = the families of each kind (bits), native = the kinds the game itself puts near by (bits)
static void RgWeights(uint64_t seed, int map, float x, float z, const uint16_t* fam, int nfam, int n, const uint64_t* native, uint8_t* w) {
    const uint64_t s = seed ^ (uint64_t)(uint32_t)(map + 1) * 0xD6E8FEB86659FD93ull; float f[16]; for (int k = 0; k < nfam && k < 16; ++k) f[k] = RgField(s, 1000u + (uint32_t)k, x, z, RG_FAM);
    for (int i = 0; i < n; ++i) { float g = 0; int k_ = 0; for (int k = 0; k < nfam && k < 16; ++k) if (fam[i] >> k & 1u) { if (!k_ || f[k] > g) g = f[k]; k_ = 1; }
        const float m = RgField(s, (uint32_t)i, x, z, RG_NAME), v = k_ ? 0.35f * g + 0.65f * m : m; float t = (v - RG_LOW) / (RG_HIGH - RG_LOW); t = t < 0 ? 0 : t > 1 ? 1 : t; float r = 1.0f + (float)(RG_TOP - 1) * t * t * t; if (native && native[i >> 6] >> (i & 63) & 1u) r = r * 2.0f + RG_NAT;
        w[i] = (uint8_t)(r > 180.0f ? 180.0f : r); } }
