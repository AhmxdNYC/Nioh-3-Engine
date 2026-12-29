// found_groups.h - the groups that are on no list. elites_gen.h holds the camps and pockets, made from the game's placement tables; an enemy that none of them reaches never got any adds, and
// nobody could see why (user 2026-12-23: "some groups weren't on our list at all"). So while you play, every living enemy of the game is asked where the game PLACED him; when no group is
// near that spot, a pocket is made there. It behaves like a pair pocket: it rolls adds, never a human boss.
// Not made: in and near a boss arena, for a wave of a crucible, for characters of the deny list (NPCs, bosses, tutorial). No encounter code can name one; in a world its adds come from the seed and its place (SdLocal, 2026-12-28).
// The pure part is tested in tests/ai/found_groups_test.c.
#pragma once
#define EL_NDYN 64
#include "greater_hand.h"
#define EL_NGH0 (EL_NPOCKET + EL_NDYN)   // from here on: the places of the greater Crucibles, written by hand (greater.h)
#define EL_NPK (EL_NGH0 + GH_N)
static int g_gh_tab = -1;   // the greater Crucible you are in, where the hand-written list decides (GhHere); -1 = none
static const GhRow* GhOf(int owner) { const int i = owner - EL_NCAMP - EL_NGH0; return i >= 0 && i < GH_N ? &kGh[i] : 0; }   // owner as in persist.h
#define GH_R 1400.0f    // so far around the enemy of kGh the game's own belong to his place
#define GH_DY 450.0f    // and so far above and below him: more is another floor
static int GhNear(const GhRow* r, const float at[3]) { const float dx = at[0] - (float)r->x, dz = at[2] - (float)r->z; return dx * dx + dz * dz <= GH_R * GH_R && fabsf(at[1] - (float)r->y) <= GH_DY; }
static int GhFar(const GhRow* r, const float p[3]) { const float dx = p[0] - (float)r->x, dz = p[2] - (float)r->z; return dx * dx + dz * dz > 2000.0f * 2000.0f; }   // ours stand within 20 m of it
static const ElPocket* GhPk(int i) { static ElPocket p[GH_N]; p[i].cx = kGh[i].x; p[i].cz = kGh[i].z; p[i].size = 1; return &p[i]; }
static ElPocket g_dyn[EL_NDYN]; static int g_dyn_w[EL_NDYN], g_dyn_n;   // place and map; kept until the game is closed, so Persist finds them again
static const ElPocket* ElPk(int q) { return q < EL_NPOCKET ? &kElPocket[q] : q < EL_NGH0 ? &g_dyn[q - EL_NPOCKET] : GhPk(q - EL_NGH0); }
static int ElPkHere(int q, int world) { return q < EL_NPOCKET ? g_el_map2 != 1 : q < EL_NGH0 ? q - EL_NPOCKET < g_dyn_n && g_dyn_w[q - EL_NPOCKET] == world && g_gh_tab < 0 : kGh[q - EL_NGH0].tab == g_gh_tab; }
static float FgD2(float x, float z, int cx, int cz) { const float dx = x - (float)cx, dz = z - (float)cz; return dx * dx + dz * dz; }
static int FgCovered(float x, float z, int world) {   // does a group count an enemy who stands there? 30 m around a camp, 25 m around a pocket
    for (int c = 0; c < EL_NCAMP; ++c) if (ElCampHere(c) && FgD2(x, z, kElCamp[c].cx, kElCamp[c].cz) <= 3000.0f * 3000.0f) return 1;
    for (int q = 0; q < EL_NPOCKET + g_dyn_n; ++q) if (ElPkHere(q, world) && FgD2(x, z, ElPk(q)->cx, ElPk(q)->cz) <= 2500.0f * 2500.0f) return 1;
    return 0;
}
static int FgAdd(float x, float z, int human, int world) { if (g_dyn_n >= EL_NDYN) return -1; const int i = g_dyn_n; g_dyn[i].cx = (int)x; g_dyn[i].cz = (int)z; g_dyn[i].size = 1; g_dyn[i].humans = (uint8_t)(human != 0); g_dyn_w[i] = world; ++g_dyn_n; return EL_NPOCKET + i; }
