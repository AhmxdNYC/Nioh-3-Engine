// persist.h - "Persist Spawns During Session" ([Spawns] PersistSpawns): what every group got is remembered until the game is closed.
//   A group is decided once. After a rest, death, warp, save or a long walk the same enemies come back. A group that got no adds rolls
//   its adds again on the next visit (user 2026-12-23: with the box on, "nothing" stayed nothing however often he rested); "no human boss" is kept.
//   Remembered per group (owner = camp or pocket) and per place (map + mission), in two parts: the adds and the human bosses.
//   The memory is always written, so ticking the box keeps what the groups have right now. Unticked, groups roll again as before.
// Pure logic, no game access; elite.h places the enemies. Tests: tests/ai/persist_test.c.
#pragma once
#define SD_SRC_PIN 2
#include <stdint.h>
#include <string.h>
#define PS_N 2048            // groups per session; when it is full, new groups are not remembered
#define PS_ADDS 1
#define PS_BOSS 2
#define PS_MAXA 8
#define PS_MAXB 4
#define PS_HOMES (PS_MAXA + PS_MAXB)
#define PS_NEAR 4000.0f      // cm: a camp and a pocket this close are one group for the human bosses
// adds: one event per group. A group that got some speaks for everybody within 30 m, one whose roll failed only for its own other name (15 m): before 2026-12-23 one failed
// roll silenced 40 m around it, half of all the groups never rolled
// 2026-12-28: 20 m for one that got some (30 before): where the game's own groups stand 25 m apart, as on the maps after the first one, every second group got nothing (his log: Bakumatsu 60 left out, 29 with adds)
static float PsSame(int adds) { return adds > 0 ? 2000.0f : 1500.0f; }
#define PS_AWAY 15000.0f     // cm: this far away for the reset time, a group counts as left
typedef struct {
    uint64_t place, seen, mis[2]; int owner; float x, z;       // seen: last time you were near; mis: since when the group looks different, adds / bosses
    uint8_t done, used, fresh, base, kind, na, nb, nl;          // bit masks PS_*: done = decided, used = placed since the last load / return, fresh = decided in this visit; kind 1 human, 2 yokai adds
    uint8_t src, ok, tab;                                    // spawn codes (spawn_seed_game.h): who decided (0 a roll, 1 world code, 2 saved encounter); one of its own enemies of that kind lives; placement table
    uint32_t a[PS_MAXA], b[PS_MAXB], ha[PS_MAXA], hb[PS_MAXB];   // characters and the handles they last had
    uint16_t ym; float yw[PS_HOMES];                         // which way he looks there, bit k of ym = known (fixed_tick.h)
    uint16_t hm; float hp[PS_HOMES][3];                      // the place each of them has, bit k = known (adds first, then the bosses); PsHomeOf
} PsRec;
static PsRec g_ps[PS_N]; static int g_ps_n, g_ps_on;
static int PsUse(const PsRec* r) { return g_ps_on || r->src; }   // what a spawn code decided counts with the box off too
static float PsD2(const PsRec* r, float x, float z) { const float dx = r->x - x, dz = r->z - z; return dx * dx + dz * dz; }
static PsRec* PsExact(uint64_t place, int owner) { for (int i = 0; i < g_ps_n; ++i) if (g_ps[i].owner == owner && g_ps[i].place == place) return &g_ps[i]; return 0; }
// the record that answers for one part of a group: its own, else that of the same group under another name (camp / pocket), decided in an earlier visit.
// Bases answer only for themselves: several camps of one base are decided one by one
static PsRec* PsFind(uint64_t place, int owner, float x, float z, int base, int part) {
    PsRec* e = PsExact(place, owner); if (e && (e->done & part) && PsUse(e)) return e; if (base) return 0;
    PsRec* o = 0; float bd = PS_NEAR * PS_NEAR;
    for (int i = 0; i < g_ps_n; ++i) { PsRec* r = &g_ps[i]; if (r->place != place || r->base || !(r->done & part) || (r->fresh & part) || !g_ps_on || r->src) continue; const float d = PsD2(r, x, z), m = part == PS_ADDS ? PsSame(r->na) : PS_NEAR; if (d < bd && d < m * m) { bd = d; o = r; } }
    return o;
}
// write one part. n = 0: decided, nothing. Returns the record, 0 = memory full
static PsRec* PsPut(uint64_t place, int owner, float x, float z, int base, int part, int kind, const uint32_t* chr, int n, uint64_t now) {
    PsRec* r = PsExact(place, owner);
    if (!r) { for (int i = 0; i < g_ps_n && !r; ++i) if (!g_ps[i].place) r = &g_ps[i]; if (!r) { if (g_ps_n >= PS_N) return 0; r = &g_ps[g_ps_n++]; } memset(r, 0, sizeof *r); r->place = place; r->owner = owner; r->x = x; r->z = z; }
    r->src = r->ok = 0; const int max = part == PS_ADDS ? PS_MAXA : PS_MAXB; if (n > max) n = max;
    uint32_t* c = part == PS_ADDS ? r->a : r->b; uint32_t* h = part == PS_ADDS ? r->ha : r->hb;
    memset(c, 0, sizeof *c * (size_t)max); memset(h, 0, sizeof *h * (size_t)max); for (int i = 0; i < n; ++i) c[i] = chr[i];
    if (part == PS_ADDS) { r->na = (uint8_t)n; r->nl = 0; r->kind = (uint8_t)kind; } else r->nb = (uint8_t)n;
    r->base = (uint8_t)(base != 0); r->done |= (uint8_t)part; r->used |= (uint8_t)part; r->fresh |= (uint8_t)part; r->seen = now; r->mis[part == PS_BOSS] = 0; return r;
}
// the late ones of a group (late_wave.h): nl = so many of the last a[] come when half of the fight is dead. Returns the place of the first one
static int PsLate(PsRec* r, const uint32_t* chr, int n) { const int k = r->na; for (int i = 0; i < n && r->na < PS_MAXA; ++i) { r->a[r->na] = chr[i]; r->ha[r->na++] = 0; ++r->nl; } return k; }
// a load took every spawn away: all groups are placed again on the next visit
static void PsEmpty(PsRec* r) { if ((r->done & PS_ADDS) && !r->na && !r->src && !r->base) r->done &= (uint8_t)~PS_ADDS; }
static void PsLoad(void) { for (int i = 0; i < g_ps_n; ++i) { PsRec* r = &g_ps[i]; PsEmpty(r); r->used = r->fresh = 0; r->mis[0] = r->mis[1] = 0; memset(r->ha, 0, sizeof r->ha); memset(r->hb, 0, sizeof r->hb); } }
// left without a load: the same after the reset time. The handles stay: whoever is still alive is not placed twice
static void PsTick(uint64_t place, float px, float pz, uint64_t now, uint64_t reset) {
    for (int i = 0; i < g_ps_n; ++i) { PsRec* r = &g_ps[i]; if (!(r->used | r->fresh) || r->place != place) continue;
        if (PsD2(r, px, pz) <= PS_AWAY * PS_AWAY) r->seen = now; else if (now - r->seen > reset) { PsEmpty(r); r->used = r->fresh = 0; r->mis[0] = r->mis[1] = 0; } }
}
// remembered but not standing there yet, within r of a point: they take room from a group that is decided for the first time
static int PsWaiting(uint64_t place, float x, float z, float rad, int part, int baseOnly) {
    int n = 0;
    for (int i = 0; i < g_ps_n; ++i) { const PsRec* r = &g_ps[i]; if (r->place != place || !PsUse(r) || !(r->done & part) || (r->used & part) || (baseOnly && !r->base) || PsD2(r, x, z) > rad * rad) continue; n += part == PS_ADDS ? r->na : r->nb; }
    return n;
}
// does the group still look like the one that was decided? Human adds never join yokai and the other way round. While enemies load in it may look different for a moment:
// 1 = go, 0 = wait, -1 = still different after 10 s: nothing this visit (the memory stays)
static int PsFits(PsRec* r, int part, int kindNow, int humans, uint64_t now) {
    const int ok = r->src && r->ok ? 1 : part == PS_ADDS ? !r->na || !kindNow || kindNow == r->kind : !r->nb || humans >= 1;
    uint64_t* mis = &r->mis[part == PS_BOSS]; if (ok) { *mis = 0; return 1; }
    if (!*mis) *mis = now ? now : 1;
    return now - *mis < 10000 ? 0 : -1;
}
// a queue entry points at its place in the memory, so the handle finds its way back
static int PsRef(const PsRec* r, int part, int k) { return 1 + (int)(r - g_ps) * 32 + (part == PS_BOSS ? 16 : 0) + k; }
// the place of one of them, found once and kept until the game is closed: he comes back where he stood (user 2026-12-29: "Again, keep spawns consistent". In his session of that day 43 enemies of ours came more than once, always
// the same ones, but 13 m from the last time on average and up to 65 m: the place was looked for anew at every visit, away from wherever he came from)
static PsRec* PsRefRec(int ref, int* k) { if (ref < 1) return 0; --ref; const int q = ref % 32; if (ref / 32 >= g_ps_n) return 0; *k = q >= 16 ? PS_MAXA + q - 16 : q; return *k < PS_HOMES && (q >= 16 || q < PS_MAXA) ? &g_ps[ref / 32] : 0; }
static const float* PsHomeOf(int ref) { int k = 0; const PsRec* r = PsRefRec(ref, &k); return r && (r->hm >> k & 1) ? r->hp[k] : 0; }
static void PsHomeSet(int ref, const float* p) { int k = 0; PsRec* r = PsRefRec(ref, &k); if (!r) return; if (!p) { r->hm &= (uint16_t)~(1u << k); return; } memcpy(r->hp[k], p, 12); r->hm |= (uint16_t)(1u << k); }
// the places others have within r: nobody else gets one there, also while their owner is not there yet
static int PsHomesNear(uint64_t place, float x, float z, float r, float (*out)[3], int max) { int n = 0; for (int i = 0; i < g_ps_n; ++i) { const PsRec* e = &g_ps[i]; if (!e->hm || e->place != place || PsD2(e, x, z) > (r + 4500.0f) * (r + 4500.0f)) continue; for (int k = 0; k < PS_HOMES && n < max; ++k) { if (!(e->hm >> k & 1)) continue; const float dx = e->hp[k][0] - x, dz = e->hp[k][2] - z; if (dx * dx + dz * dz <= r * r) memcpy(out[n++], e->hp[k], 12); } } return n; }
static void PsHandle(int ref, uint32_t h) { if (ref < 1) return; --ref; PsRec* r = &g_ps[ref / 32]; const int k = ref % 32; if (ref / 32 >= g_ps_n) return; if (k >= 16) { if (k - 16 < PS_MAXB) r->hb[k - 16] = h; } else if (k < PS_MAXA) r->ha[k] = h; }
