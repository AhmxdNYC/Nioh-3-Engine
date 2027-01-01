// ambush_place.h - in a fixed world the same ambush meets you at the same place (user 2026-12-28 21:30: "Spawns still don't feel static .. I swear some changed", "different ambush swaps every time I rested"). Part of ambush.h.
// The set of ambushes was the same after every rest, but one reaches you from up to 120 m and the nearest one starts: two that are equally far took turns, a few steps decided (20:55-21:15: Hired Blades 5 times and
// Turncoats 6 times on one road). So where a fight started first is written down, per world: there it is the one that starts, and it starts nowhere else while another one could.
// The list lives next to the DLL (Nioh3EnemyAI_ambush_places.tsv), so it is the same tomorrow. Random spawns do not use it.
#pragma once
#define AP_N 512
// 2027-01-01 (user: the Takeda soldiers came at 14:49, 14:50 and 14:51 and not at 14:54 and 14:57: "The point of the master seed is its consistent, nothing is random"): that road is narrow, and whether the fight began hung on the spot he
// happened to stand on when the ground was tested. Now a place where one began is proved ground: within AP_AT of it that fight starts, every time, nothing is tested again (ambush.h AbTick). And no other one starts nearer than
// g_ap_apart to such a place (22:00: a second one 41 m from the first, 4 s after it: "they were literally back to back .. shouldn't be so close together anywhere in the game"); two in the list that are too near: the older one stays.
#define AP_SAME 6000.0f   // cm: the same stretch of road: his turn, nobody else's
#define AP_AT 2000.0f     // and here he comes
static float g_ap_apart = 7000.0f;
typedef struct { uint64_t seed; int map, zone; float x, z; } AbPlace;
static AbPlace g_ap[AP_N]; static int g_ap_n, g_ap_w;
static void ApPut(uint64_t seed, int map, int zone, float x, float z) { AbPlace* a = &g_ap[g_ap_w]; a->seed = seed; a->map = map; a->zone = zone; a->x = x; a->z = z; g_ap_w = (g_ap_w + 1) % AP_N; if (g_ap_n < AP_N) ++g_ap_n; }
static int ApNear(uint64_t seed, int map, float x, float z, float r, const uint8_t* st) {   // a place of this world within r, st: only of a zone that is part of it (not one that makes room, or was never chosen). -1 = none
    for (int i = 0; i < g_ap_n; ++i) { const AbPlace* a = &g_ap[i]; if (a->seed != seed || a->map != map || a->zone < 0 || a->zone >= AB_NZ || (st && st[a->zone] != AB_ARMED && st[a->zone] != AB_SPENT)) continue; const float dx = a->x - x, dz = a->z - z; if (dx * dx + dz * dz < r * r) return i; } return -1; }
static int ApHas(uint64_t seed, int map, int zone) { for (int i = 0; i < g_ap_n; ++i) if (g_ap[i].zone == zone && g_ap[i].map == map && g_ap[i].seed == seed) return i; return -1; }
// the armed zone whose turn it is at (x, z): the one that started here before; else the nearest one that never started anywhere; else the nearest one
static int AbWho(uint64_t seed, int m, const uint8_t* st, float x, float z, float r) {
    if (m < 0 || !seed || !g_ap_n) return AbNear(m, st, x, z, r);
    int b = -1; float bd = AP_SAME * AP_SAME;
    for (int i = 0; i < g_ap_n; ++i) { const AbPlace* a = &g_ap[i]; if (a->seed != seed || a->map != m || a->zone < 0 || a->zone >= AB_NZ || st[a->zone] != AB_ARMED) continue; const float dx = a->x - x, dz = a->z - z, d = dx * dx + dz * dz; if (d < bd) { bd = d; b = a->zone; } }
    if (b >= 0) return b; if (ApNear(seed, m, x, z, g_ap_apart, st) >= 0) return -1; bd = r * r;   // too near to the place of another one, fought or not
    for (int i = kAbMap[m].first, e = i + kAbMap[m].n; i < e; ++i) { if (st[i] != AB_ARMED) continue; const float dx = kAbZone[i][0] * 10.0f - x, dz = kAbZone[i][1] * 10.0f - z, d = dx * dx + dz * dz; if (d < bd && ApHas(seed, m, i) < 0) { bd = d; b = i; } }
    return b; }   // one that has its place comes there and nowhere else
#ifndef RX_PURE_ONLY
static void ApPath(char* p, size_t n) { AiPath(p, n, "Nioh3EnemyAI_ambush_places.tsv"); }
static void ApLoad(void) { static int once; if (once) return; once = 1; char p[MAX_PATH], l[120]; ApPath(p, sizeof p); FILE* f = fopen(p, "r"); if (!f) return;
    while (fgets(l, sizeof l, f)) { unsigned long long s; int m, z; float x, y; if (sscanf(l, "%llx %d %d %f %f", &s, &m, &z, &x, &y) == 5 && m >= 0 && m < AB_NMAP && z >= 0 && z < AB_NZ && ApNear(s, m, x, y, 5900.0f, 0) < 0) ApPut(s, m, z, x, y); }
    fclose(f); Log("AMBUSH places: %d remembered", g_ap_n); }
static void ApNote(uint64_t seed, int m, int zone, float x, float z, int keep) { if (!seed || ApHas(seed, m, zone) >= 0) return; ApPut(seed, m, zone, x, z); if (!keep) return;
    char p[MAX_PATH]; ApPath(p, sizeof p); FILE* f = fopen(p, "a"); if (!f) return; fprintf(f, "%llx\t%d\t%d\t%.0f\t%.0f\n", (unsigned long long)seed, m, zone, x, z); fclose(f); }
#endif
