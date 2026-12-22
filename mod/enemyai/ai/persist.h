// persist.h - "Persist Spawns During Session" ([Spawns] PersistSpawns): what every group got is remembered until the game is closed.
//   A group is decided once. After a rest, death, warp, save or a long walk the same enemies come back, or the same nothing.
//   Remembered per group (owner = camp or pocket) and per place (map + mission), in two parts: the adds and the human bosses.
//   The memory is always written, so ticking the box keeps what the groups have right now. Unticked, groups roll again as before.
// Pure logic, no game access; elite.h places the enemies. Tests: tests/ai/persist_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#define PS_N 2048            // groups per session; when it is full, new groups are not remembered
#define PS_ADDS 1
#define PS_BOSS 2
#define PS_MAXA 8
#define PS_MAXB 4
#define PS_NEAR 4000.0f      // cm: a camp and a pocket this close are one group (the same distance as the one-event-per-group rule)
#define PS_AWAY 15000.0f     // cm: this far away for the reset time, a group counts as left
typedef struct {
    uint64_t place, seen, mis; int owner; float x, z;       // seen: last time you were near; mis: since when the group looks different
    uint8_t done, used, fresh, base, kind, na, nb;          // bit masks PS_*: done = decided, used = placed since the last load / return, fresh = decided in this visit; kind 1 human, 2 yokai adds
    uint32_t a[PS_MAXA], b[PS_MAXB], ha[PS_MAXA], hb[PS_MAXB];   // characters and the handles they last had
} PsRec;
static PsRec g_ps[PS_N]; static int g_ps_n, g_ps_on;
static float PsD2(const PsRec* r, float x, float z) { const float dx = r->x - x, dz = r->z - z; return dx * dx + dz * dz; }
static PsRec* PsExact(uint64_t place, int owner) { for (int i = 0; i < g_ps_n; ++i) if (g_ps[i].owner == owner && g_ps[i].place == place) return &g_ps[i]; return 0; }
// the record that answers for one part of a group: its own, else that of the same group under another name (camp / pocket), decided in an earlier visit.
// Bases answer only for themselves: several camps of one base are decided one by one
static PsRec* PsFind(uint64_t place, int owner, float x, float z, int base, int part) {
    PsRec* e = PsExact(place, owner); if (e && (e->done & part)) return e; if (base) return 0;
    PsRec* o = 0; float bd = PS_NEAR * PS_NEAR;
    for (int i = 0; i < g_ps_n; ++i) { PsRec* r = &g_ps[i]; if (r->place != place || r->base || !(r->done & part) || (r->fresh & part)) continue; const float d = PsD2(r, x, z); if (d < bd) { bd = d; o = r; } }
    return o;
}
// write one part. n = 0: decided, nothing. Returns the record, 0 = memory full
static PsRec* PsPut(uint64_t place, int owner, float x, float z, int base, int part, int kind, const uint32_t* chr, int n, uint64_t now) {
    PsRec* r = PsExact(place, owner);
    if (!r) { if (g_ps_n >= PS_N) return 0; r = &g_ps[g_ps_n++]; memset(r, 0, sizeof *r); r->place = place; r->owner = owner; r->x = x; r->z = z; }
    const int max = part == PS_ADDS ? PS_MAXA : PS_MAXB; if (n > max) n = max;
    uint32_t* c = part == PS_ADDS ? r->a : r->b; uint32_t* h = part == PS_ADDS ? r->ha : r->hb;
    memset(c, 0, sizeof *c * (size_t)max); memset(h, 0, sizeof *h * (size_t)max); for (int i = 0; i < n; ++i) c[i] = chr[i];
    if (part == PS_ADDS) { r->na = (uint8_t)n; r->kind = (uint8_t)kind; } else r->nb = (uint8_t)n;
    r->base = (uint8_t)(base != 0); r->done |= (uint8_t)part; r->used |= (uint8_t)part; r->fresh |= (uint8_t)part; r->seen = now; r->mis = 0; return r;
}
// a load took every spawn away: all groups are placed again on the next visit
static void PsLoad(void) { for (int i = 0; i < g_ps_n; ++i) { PsRec* r = &g_ps[i]; r->used = r->fresh = 0; r->mis = 0; memset(r->ha, 0, sizeof r->ha); memset(r->hb, 0, sizeof r->hb); } }
// left without a load: the same after the reset time. The handles stay: whoever is still alive is not placed twice
static void PsTick(uint64_t place, float px, float pz, uint64_t now, uint64_t reset) {
    for (int i = 0; i < g_ps_n; ++i) { PsRec* r = &g_ps[i]; if (!(r->used | r->fresh) || r->place != place) continue;
        if (PsD2(r, px, pz) <= PS_AWAY * PS_AWAY) r->seen = now; else if (now - r->seen > reset) { r->used = r->fresh = 0; r->mis = 0; } }
}
// the game brought the enemies of a group back without a load
static void PsRearm(uint64_t place, float x, float z) { for (int i = 0; i < g_ps_n; ++i) { PsRec* r = &g_ps[i]; if (r->place == place && PsD2(r, x, z) <= PS_NEAR * PS_NEAR) { r->used = r->fresh = 0; r->mis = 0; } } }
// remembered but not standing there yet, within r of a point: they take room from a group that is decided for the first time
static int PsWaiting(uint64_t place, float x, float z, float rad, int part, int baseOnly) {
    int n = 0; if (!g_ps_on) return 0;
    for (int i = 0; i < g_ps_n; ++i) { const PsRec* r = &g_ps[i]; if (r->place != place || !(r->done & part) || (r->used & part) || (baseOnly && !r->base) || PsD2(r, x, z) > rad * rad) continue; n += part == PS_ADDS ? r->na : r->nb; }
    return n;
}
// does the group still look like the one that was decided? Human adds never join yokai and the other way round. While enemies load in it may look different for a moment:
// 1 = go, 0 = wait, -1 = still different after 10 s: nothing this visit (the memory stays)
static int PsFits(PsRec* r, int part, int kindNow, int humans, uint64_t now) {
    const int ok = part == PS_ADDS ? !r->na || !kindNow || kindNow == r->kind : !r->nb || humans >= 1;
    if (ok) { r->mis = 0; return 1; }
    if (!r->mis) r->mis = now ? now : 1;
    return now - r->mis < 10000 ? 0 : -1;
}
// a queue entry points at its place in the memory, so the handle finds its way back
static int PsRef(const PsRec* r, int part, int k) { return 1 + (int)(r - g_ps) * 32 + (part == PS_BOSS ? 16 : 0) + k; }
static void PsHandle(int ref, uint32_t h) { if (ref < 1) return; --ref; PsRec* r = &g_ps[ref / 32]; const int k = ref % 32; if (ref / 32 >= g_ps_n) return; if (k >= 16) { if (k - 16 < PS_MAXB) r->hb[k - 16] = h; } else if (k < PS_MAXA) r->ha[k] = h; }
