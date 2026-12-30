// graves.h - red graves (user 2026-12-22): a log of the graves the game has loaded, our own Biwa Boku-boku at groups of red graves, and at most 2 revenants per Biwa.
//   A group = red graves (server slots 1-20): GraveBiwaMin (2) or more within a circle of GraveZoneM (10 m), else GraveBiwaMinWide (5) or more within GraveZoneWideM (20 m); whichever
//   comes first (user 2026-12-23). It rolls ONCE per visit: 15 % for the smallest number, 10 % more for every grave above it, 65 % at the most
//   (user 2026-12-30: from 2 graves on, and 45 of the 96 rolls in his log instead of 33; until then from 4 on, +17 %).
//   Before it was 5 within 10 m only: the server hands out about 20 red graves at a time, and in a session of 1 h 46 min no group in reach had more than 4 of them, so nothing ever rolled.
//   No Biwa within GraveBiwaGapM (60 m) of another one, the game's own included. His spot is among the graves, on ground tested by the stage line test (scatter.h); no tested spot = no Biwa.
//   Never in or near a boss arena of the story, a side mission or a duel (user 2026-12-22 11:11: "no chance of spawning in story boss arenas"): GraveArenaM (40 m) around every box of arena_zones_gen.h.
//   RevenantWaitS (5, stock 15) = seconds between two revenants of one Biwa (user 2026-12-22 10:56).
//   BiwaRevenants (2, stock 4) = how many revenants one Biwa raises in all: the game's own number (param 0E8C), so it holds for every Biwa. RevenantsAtOnce (2, stock 1) = how many live at the same time.
// How graves, Biwa and revenants work: FINDINGS 2026-12-22 09:35 and 10:00.
#ifndef GRAVES_H
#define GRAVES_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "scatter.h"
#include "arena_zones_gen.h"
#define GV_MAX 64
#define GV_DY 400.0f          // graves further apart in height are not one group
static const uint32_t kGvBiwa[5] = {492917, 58874, 443553, 580129, 837962};
static int GvBiwaKey(uint32_t k) { for (int i = 0; i < 5; ++i) if (kGvBiwa[i] == k) return 1; return 0; }
static int GvRed(uint32_t slot) { return slot >= 1 && slot <= 20; }
static int GvChance(int n, int mn, int base, int step, int max) { if (n < mn || mn < 1) return 0; const int p = base + (n - mn) * step; return p > max ? max : p; }
// the largest group among the graves not used yet = the 10 m circle that holds the most of them, wherever its middle is (2026-12-22 10:32: counted from a grave in the middle,
// 6 graves in one circle were taken for 5). Tried: every grave, and both circles through every pair. Returns its size, mid = its middle (most graves, then the shortest total distance)
// index of a boss arena whose box is less than m (cm) away from p, -1 = none. The box is tried turned both ways (which way the game turns it is not proven), so a doubtful spot counts as inside.
static int GvArena(const float p[3], float m, int world) {   // world = the map (CurWorld), <= 0 = unknown: every arena counts
    for (int i = 0; i < AZ_N; ++i) { const ArenaZone* z = &kArenaZone[i]; if (world > 0 && z->world && z->world != world) continue; const float dx = p[0] - z->x, dz = p[2] - z->z, far_ = z->hx + z->hz + m;
        if (fabsf(dx) > far_ || fabsf(dz) > far_ || fabsf(p[1] - z->y) > z->hy + 2000.0f) continue;
        const float ca = cosf(z->yaw * 0.01745329f), sn = sinf(z->yaw * 0.01745329f);
        for (int k = -1; k <= 1; k += 2) { const float sa = sn * (float)k; float ox = fabsf(dx * ca - dz * sa) - z->hx, oz = fabsf(dx * sa + dz * ca) - z->hz; if (ox < 0) ox = 0; if (oz < 0) oz = 0; if (ox * ox + oz * oz <= m * m) return i; } }
    return -1;
}
static int GvIn(const float p[3], const float mid[3], float r) { return ScD2(p, mid) <= r * r * 1.0001f && fabsf(p[1] - mid[1]) <= GV_DY; }
static void GvTry(const float (*p)[3], const uint8_t* used, int n, float r, const float c[3], int* best, float* bs, float mid[3]) {
    int m = 0; float s = 0; for (int j = 0; j < n; ++j) if (!used[j] && GvIn(p[j], c, r)) { ++m; s += sqrtf(ScD2(p[j], c)); }
    if (m > *best || (m && m == *best && s < *bs)) { *best = m; *bs = s; memcpy(mid, c, 12); }
}
static int GvGroup(const float (*p)[3], const uint8_t* used, int n, float r, float mid[3]) {
    int best = 0; float bs = 0;
    for (int i = 0; i < n; ++i) { if (used[i]) continue; GvTry(p, used, n, r, p[i], &best, &bs, mid);
        for (int j = i + 1; j < n; ++j) { const float d2 = ScD2(p[i], p[j]); if (used[j] || d2 < 1.0f || d2 > 4.0f * r * r || fabsf(p[i][1] - p[j][1]) > GV_DY) continue;
            const float d = sqrtf(d2), h = sqrtf(r * r - d2 * 0.25f), ux = (p[j][0] - p[i][0]) / d, uz = (p[j][2] - p[i][2]) / d;
            for (int k = -1; k < 2; ++k) { const float c[3] = {(p[i][0] + p[j][0]) * 0.5f - uz * h * (float)k, (p[i][1] + p[j][1]) * 0.5f, (p[i][2] + p[j][2]) * 0.5f + ux * h * (float)k}; GvTry(p, used, n, r, c, &best, &bs, mid); } } }
    return best;
}
// the next group: 1 = the close kind (min graves in r), 2 = the wide kind (min2 in r2), 0 = none. mid, *cnt = where, how many
static int GvNextGroup(const float (*p)[3], const uint8_t* used, int n, int mn, float r, int mn2, float r2, float mid[3], int* cnt) {
    *cnt = GvGroup(p, used, n, r, mid); if (mn > 0 && *cnt >= mn) return 1;
    *cnt = GvGroup(p, used, n, r2, mid); return mn2 > 0 && *cnt >= mn2 ? 2 : 0;
}
// how many graves must be within 9 m of him: two graves of one 10 m circle can stand 20 m apart, so of a pair one is enough and of three two (2026-12-30)
static int GvNeed(int kind, int n) { return kind == 2 || n < 3 ? 1 : n < 4 ? 2 : 3; }
// a spot for him among the graves g[0..n-1] of one group: only ground the line test has passed, not on a grave, need graves within 9 m (GvNeed). 1 = found
static int GvSpot(ScRay ray, const float (*g)[3], int n, const float (*busy)[3], int nbusy, const float pl[3], uint32_t seed, int need, float out[3]) {
    if (!ray || n < 1) return 0;
    float w[3] = {0, 0, 0}, lo = 1e30f, hi = -1e30f; for (int i = 0; i < n; ++i) { for (int k = 0; k < 3; ++k) w[k] += g[i][k] / (float)n; if (g[i][1] < lo) lo = g[i][1]; if (g[i][1] > hi) hi = g[i][1]; }
    for (int t = 0; t < 3; ++t) { float o[3];
        if (ScPick(ray, g, n, busy, nbusy, pl, w, SC_GAP, lo - 150.0f, hi + 150.0f, seed * 2654435761u + (uint32_t)t * 40503u, o) != 2) continue;
        int near_ = 0, on = 0; for (int i = 0; i < n; ++i) { const float d = ScD2(o, g[i]); near_ += d <= 900.0f * 900.0f; on |= d < 120.0f * 120.0f; }
        if (on || near_ < (n < need ? n : need)) continue;
        memcpy(out, o, 12); return 1; }
    return 0;
}
#ifndef RX_PURE_ONLY
// ---- game side ----
// decided from here on, and put there from here on. Until 2026-12-25 both 70 m: deciding takes 5 s, and since popin.h he may appear only 50 m and more from you (his log 21:27: won, and nobody came)
#define GV_LOOK 14500.0f   // 5 s until the number of graves stands still and 3 s of loading, both at a run of 8 m/s: from 120 m he came only 45 m ahead (2026-12-26)
#define GV_PUT 9000.0f
enum { GV_WAIT = 0, GV_NO, GV_PLACE, GV_SENT };   // a group: still loading / decided, none / won, looking for a spot / spawned
typedef struct { float p[3]; uint32_t slot, state; uint8_t skip; uint64_t comp, actor; uint32_t cstate; } Grave;
static struct { float p[3]; int n, st, tries; ULONGLONG t, seen; } g_gv[16];
static struct { float x, z; ULONGLONG seen; } g_gvb[16];   // where we put one: nobody else within the gap for the rest of the visit, alive or not
static int g_gv_on = 1, g_gv_min = 2, g_gv_min2 = 5, g_gv_zone2 = 2000, g_gv_base = 15, g_gv_step = 10, g_gv_max = 65, g_gv_zone = 1000, g_gv_gap = 6000, g_gv_arena = 4000, g_gv_rev = 2, g_gv_two = 2, g_gv_wait = 5, g_gv_log = 1, g_gv_cur = -1;
static float g_gv_curp[2];
static void GvLoadIni(const char* ini) {
    g_gv_on = GetPrivateProfileIntA("Spawns", "GraveBiwa", 1, ini) != 0; g_gv_min = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveBiwaMin", 2, ini), 2, 20); g_gv_min2 = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveBiwaMinWide", 5, ini), 0, 20); g_gv_zone2 = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveZoneWideM", 20, ini), 5, 40) * 100;
    g_gv_base = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveBiwaChance", 15, ini), 0, 100); g_gv_step = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveBiwaStep", 10, ini), 0, 100);
    g_gv_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveBiwaMaxPct", 65, ini), 0, 100); g_gv_zone = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveZoneM", 10, ini), 3, 30) * 100;
    g_gv_gap = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveBiwaGapM", 60, ini), 0, 200) * 100; g_gv_arena = EcClamp((int)GetPrivateProfileIntA("Spawns", "GraveArenaM", 40, ini), 0, 200) * 100; g_gv_rev = EcClamp((int)GetPrivateProfileIntA("Spawns", "BiwaRevenants", 2, ini), 0, 10);
    g_gv_log = GetPrivateProfileIntA("Spawns", "GraveLog", 1, ini) != 0; g_gv_two = EcClamp((int)GetPrivateProfileIntA("Spawns", "RevenantsAtOnce", 2, ini), 1, 2); g_gv_wait = EcClamp((int)GetPrivateProfileIntA("Spawns", "RevenantWaitS", 5, ini), 0, 120);
    Log("GRAVES ini: Biwa Boku-boku at grave groups %s: from %d red graves within %d m or %d within %d m, %d%% +%d%% per grave (max %d%%), none within %d m of another, never within %d m of the %d boss arenas; revenants per Biwa %d (0 = stock 4), alive at once %d (stock 1), wait between them %d s (0 = stock 15); log %d", g_gv_on ? "ON" : "off", g_gv_min,
        g_gv_zone / 100, g_gv_min2, g_gv_zone2 / 100, g_gv_base, g_gv_step, g_gv_max, g_gv_gap / 100, g_gv_arena / 100, AZ_N, g_gv_rev, g_gv_two, g_gv_wait, g_gv_log);
}
// persist.h for grave groups: the answer of the first roll within 20 m of here
static struct { uint64_t place; float p[3]; int yes; } g_gvm[64]; static int g_gvm_n;
static int GvFindMem(const float p[3]) { for (int i = 0; i < g_gvm_n; ++i) if (g_gvm[i].place == g_ps_place && ScD2(g_gvm[i].p, p) < 2000.0f * 2000.0f && fabsf(g_gvm[i].p[1] - p[1]) < 2.0f * GV_DY) return i; return -1; }
static int GvRecall(const float p[3]) { const int i = g_ps_on ? GvFindMem(p) : -1; return i < 0 ? -1 : g_gvm[i].yes; }
static void GvKeep(const float p[3], int yes) { int i = GvFindMem(p); if (i < 0) { if (g_gvm_n >= 64) return; i = g_gvm_n++; g_gvm[i].place = g_ps_place; memcpy(g_gvm[i].p, p, 12); } g_gvm[i].yes = yes; }
static void GvReset(void) { memset(g_gv, 0, sizeof g_gv); memset(g_gvb, 0, sizeof g_gvb); g_gv_cur = -1; }
// the live list: reg = [[exe+48EC650]]+48 (the placement registry BaseHold reads too), {key, record*} rows at [reg+88], count [reg+90]
static __attribute__((noinline)) int GvRead(Grave* o, int cap) {
    int n = 0;
    __try {
        uint64_t cm = 0, c0 = 0; Rd64(B + Grva(0x45B9E40), &cm); if (!cm) return 0; Rd64(cm, &c0); if (!c0) return 0;
        const uint64_t reg = *(uint64_t*)(c0 + 0x48); if (!reg) return 0;
        const uint64_t arr = *(uint64_t*)(reg + 0x88), cnt = *(uint64_t*)(reg + 0x90); if (!arr || cnt > 512) return 0;
        for (uint64_t i = 0; i < cnt && n < cap; ++i) {
            const uint64_t r = *(uint64_t*)(arr + i * 16 + 8); if (!r) continue; const uint64_t gad = *(uint64_t*)r; if (!gad) continue;
            Grave* g = &o[n]; memset(g, 0, sizeof *g); memcpy(g->p, (void*)(r + 0x30), 12); g->slot = *(uint32_t*)(r + 0x18); g->state = *(uint32_t*)(r + 0x1C); g->skip = *(uint8_t*)(r + 0x8C);
            if ((*(uint32_t*)gad & 0xFFFFFFF0u) == 0x80u) { g->comp = *(uint64_t*)(gad + 0x150); if (g->comp) { g->cstate = *(uint32_t*)(g->comp + 0x20); g->actor = *(uint64_t*)(g->comp + 0x40); } }
            ++n; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { static int nf; if (nf++ < 3) Log("GRAVES list read faulted"); return 0; }
    return n;
}
// two numbers in the game's number table ([exe+48EC640]+230 -> table, rows of 32 bytes from +8: +10 int, +14 key, +18 factor), read only by the Biwa code: 0E8C = revenants one Biwa raises
// in all (4), FE73 = his wait between two of them (900 = 15 s, 60 a second). The stock values go back in when the AI switch is off
static __attribute__((noinline)) void GvParam(int on) {
    static const struct { uint32_t key; int stock; const char* what; } K[2] = {{0xE8C, 4, "revenants per Biwa Boku-boku"}, {0xFE73, 900, "wait between his revenants (60 = 1 s)"}};
    static uint64_t row[2], tab0; static int bad, was[2] = {-1, -1}; static ULONGLONG t; const ULONGLONG now = GetTickCount64(); if (bad || now - t < 1000) return; t = now;
    __try {
        uint64_t p = 0, o = 0, tab = 0; Rd64(B + Grva(0x45B9E30), &p); if (!p) return; Rd64(p + 0x230, &o); if (!o) return; Rd64(o, &tab); if (!tab) return;
        if (tab != tab0) { tab0 = tab; row[0] = row[1] = 0; const uint32_t n = *(uint32_t*)(tab + 4); if (n < 100 || n > 20000) { bad = 1; Log("GRAVES number table not recognised (%u rows): Biwa keeps his stock numbers", n); return; }
            for (uint32_t i = 0; i < n; ++i) { const uint64_t r = tab + 8 + 32ull * i; for (int k = 0; k < 2; ++k) if (!row[k] && *(uint32_t*)(r + 0x14) == K[k].key) row[k] = r; }
            for (int k = 0; k < 2; ++k) if (!row[k] || *(float*)(row[k] + 0x18) != 1.0f || (was[k] < 0 && *(int32_t*)(row[k] + 0x10) != K[k].stock)) { bad = 1; Log("GRAVES %s: number not found or not %d, both left alone", K[k].what, K[k].stock); return; } }
        for (int k = 0; k < 2; ++k) { if (!row[k] || *(uint32_t*)(row[k] + 0x14) != K[k].key) { tab0 = 0; return; }
            const int mine = k ? g_gv_wait * 60 : g_gv_rev, want = on && mine > 0 ? mine : K[k].stock, v = *(int32_t*)(row[k] + 0x10);
            if (v != want) { *(volatile int32_t*)(row[k] + 0x10) = want; Log("GRAVES %s: %d -> %d", K[k].what, v, want); } was[k] = want; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { bad = 1; Log("GRAVES number table faulted: Biwa keeps his stock numbers"); }
}
// ---- two revenants at once. The game counts them ([ctr]: +1 on a summon, -1 when one is gone) and raises one only while the count is 0. While a Biwa acts and exactly one lives, he
// is shown one less, so the game's own summon runs unchanged; the count itself stays right and a third is never raised.
// TRAP: every revenant is created as character id 3A, and the character list refuses a second (key, id) pair with 0, which the grave then writes through = crash. A refused revenant is
// created again as 3D ("Mujina's revenant": the same placement row but for its name), else 3C. The grave keeps the id at param - 0x10 for its placement lookup: it gets the same one.
static volatile LONG* g_gv_ctr; static void (*o_gv_tick)(uint64_t, float); static void (*g_gv_event)(uint64_t); static uint64_t (*g_gv_create)(uint32_t*); static volatile LONG g_gv_live, g_gv_nswap;
static int GvLift(void) { return g_gv_live && g_gv_ctr && InterlockedCompareExchange(g_gv_ctr, 0, 1) == 1; }
static uint8_t (*g_gv_local)(void); static void (*g_gv_summon)(uint64_t);
// the next revenant for certain (user 10:51: "still only 1"): the stock game needs his song running and you within 5 m of an unused grave. Once he has raised one, the next comes when his own
// wait is over, from the unused grave nearest to you in his range, as long as he lives and you are within 25 m of him. The game's own summon does it; count and cooldown are kept as the game keeps them
static __attribute__((noinline)) void GvNext(uint64_t comp) {
    if (!g_gv_live || !g_gv_ctr || *g_gv_ctr != 0 || !g_gv_summon || !g_gv_local) return;
    __try {
        const uint32_t cnt = *(uint32_t*)(comp + 0xC); if (cnt < 1 || (int)cnt >= (g_gv_rev > 0 ? g_gv_rev : 4) || *(float*)(comp + 8) > 0.0f) return;
        const uint64_t c = *(uint64_t*)comp, pl = PlayerChar(); uint64_t st = 0, hp = 0, mx = 0; if (!c || !pl || *(uint32_t*)(c + OFF_ENEMYFLAG) != 0xFFFFFFFFu || !Rd64(c + 0x3A0, &st) || !st || *(uint32_t*)(st + 0x48) == 1) return;
        if (!ActorHp(c, &hp, &mx) || !hp || !g_gv_local()) return;
        float a[3], p[3]; memcpy(a, (void*)(c + 0x110), 12); memcpy(p, (void*)(pl + 0x110), 12); if (ScD2(a, p) > 2500.0f * 2500.0f) return;
        Grave g[GV_MAX]; const int n = GvRead(g, GV_MAX); int b = -1; float bd = 1e30f;
        for (int i = 0; i < n; ++i) { if (g[i].skip || g[i].state != 1 || !g[i].comp || ScD2(g[i].p, a) > 3000.0f * 3000.0f || fabsf(g[i].p[1] - a[1]) > 900.0f) continue; const float d = ScD2(g[i].p, p); if (d < bd) { bd = d; b = i; } }
        if (b < 0) return;
        g_gv_summon(g[b].comp); if (*g_gv_ctr != 1) return;   // refused by the game: tried again next frame
        *(uint32_t*)(comp + 0xC) = cnt + 1; *(float*)(comp + 8) = g_gv_wait > 0 ? g_gv_wait * 60.0f : 900.0f; Log("REVENANT next one: grave in slot %u, %.1f m from you (Biwa Boku-boku %p, number %u)", g[b].slot, sqrtf(bd) / 100.0f, (void*)c, cnt + 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) { static volatile LONG nf; if (InterlockedIncrement(&nf) < 4) Log("REVENANT next one: read faulted"); }
}
static void h_gv_tick(uint64_t comp, float dt) { const int l = GvLift(); o_gv_tick(comp, dt); GvNext(comp); if (l) InterlockedIncrement(g_gv_ctr); }
static void h_gv_event(uint64_t comp) { const int l = GvLift(); g_gv_event(comp); if (l) InterlockedIncrement(g_gv_ctr); }
static uint64_t h_gv_create(uint32_t* p) {
    uint64_t r = g_gv_create(p); if (r || p[1] != 0x3A) return r;
    static const uint32_t alt[2] = {0x3D, 0x3C};
    for (int i = 0; i < 2 && !r; ++i) { p[1] = alt[i]; r = g_gv_create(p); }
    if (r) { if (p[-4] == 0x3A) p[-4] = p[1]; InterlockedIncrement(&g_gv_nswap); Log("REVENANT second one: id 3A is taken by the first, created as %X (%p)", p[1], (void*)r); }
    else { p[1] = 0x3A; Log("REVENANT could not be created under any id (key %u)", p[0]); }
    return r;
}
static void GvInstall(void) {
    static int tried; if (tried) return; tried = 1; if (g_gv_two < 2) { Log("REVENANT one at a time (stock)"); return; }
    static AiPat P[4] = {
        {"48 8D 4C 24 70 E8 ?? ?? ?? ?? 48 8B F0 48 89 44 24 50 44 38 67 60 74"},                                                       // the grave creates its revenant: call CREATE(param)
        {"48 8B C4 48 89 58 10 55 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 A0 48 81 EC 60 01 00 00 0F 29 70 B8 48 8B F9 0F 29 78 A8"},   // Biwa's tick(component, dt)
        {"49 8B 86 E0 00 00 00 48 8B 88 A0 05 00 00 48 85 C9 0F 84 ?? ?? ?? ?? E8 ?? ?? ?? ?? E9"},                                     // his play action: call EVENT(component)
        {"84 C0 0F 85 ?? ?? ?? ?? 4C 8D 3D ?? ?? ?? ?? 45 39 34 AF 0F 85"}};                                                            // summon: the count table
    AiFind(P, 4);
    if (P[0].hits != 1 || P[1].hits != 1 || P[2].hits != 1 || P[3].hits != 1) { Log("REVENANT two at once off: code patterns found %d / %d / %d / %d times (need 1 each)", P[0].hits, P[1].hits, P[2].hits, P[3].hits); return; }
    uint8_t* c0 = (uint8_t*)P[0].at + 5; uint8_t* c2 = (uint8_t*)P[2].at + 23;
    g_gv_create = (__typeof__(g_gv_create))AiRel(c0); g_gv_event = (__typeof__(g_gv_event))AiRel(c2); g_gv_ctr = (volatile LONG*)((uint64_t)(P[3].at + 15) + (int64_t)*(const int32_t*)(P[3].at + 11));
    { const uint8_t* e = (const uint8_t*)g_gv_event; if (e[9] == 0xE8 && e[0x3A] == 0xE8 && (uint64_t)P[3].at - AiRel(e + 0x3A) < 0x100) { g_gv_local = (uint8_t (*)(void))AiRel(e + 9); g_gv_summon = (void (*)(uint64_t))AiRel(e + 0x3A); } }
    // the id swap goes in first: without it nothing may ever be lifted
    if (!AiHookCall((void**)&g_gv_create, c0, (void*)h_gv_create, "REVENANT create") || !AiHookCall((void**)&g_gv_event, c2, (void*)h_gv_event, "REVENANT Biwa play action")) { g_gv_ctr = 0; return; }
    { static const uint8_t pro[14] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55}; if (!AI_HOOK(o_gv_tick, P[1].at, pro, 7, h_gv_tick, "REVENANT Biwa tick")) { g_gv_ctr = 0; return; } }
    Log("REVENANT two at once ON%s: count exe+%llX, create exe+%llX, Biwa tick exe+%llX, play action exe+%llX", g_gv_summon ? "" : " (no certain second one: summon not found)", (unsigned long long)((uint64_t)g_gv_ctr - B), (unsigned long long)((uint64_t)g_gv_create - B), (unsigned long long)((uint64_t)P[1].at - B), (unsigned long long)((uint64_t)g_gv_event - B));
}
static uint32_t GvKey(uint64_t c) { uint32_t k = 0; return RxRd32(c, &k) ? k >> 4 : 0; }   // [chr+0] = character key * 16
static int GvIsBiwa(uint64_t c) { return GvBiwaKey(GvKey(c)); }   // by key: his move file is not the one of the 2026-12-03 census (D7A5E1C4, seen live 2026-12-22)
static int GvPos(uint64_t c, float p[3]) { int ok = 1; for (int k = 0; k < 3; ++k) ok &= RxRdF(c + 0x110 + 4 * k, &p[k]); return ok; }
// a Biwa (ours or the game's) alive, waiting in the spawn queue or put down by us this visit within the gap of (x, z)
static int GvBiwaNear(float x, float z) {
    const float g2 = (float)g_gv_gap * (float)g_gv_gap; const float at[3] = {x, 0, z}; if (g_gv_gap <= 0) return 0;
    for (int i = 0; i < 16; ++i) if (g_gvb[i].seen) { const float b[3] = {g_gvb[i].x, 0, g_gvb[i].z}; if (ScD2(b, at) < g2) return 1; }
    for (int q = 0; q < g_elq_n; ++q) if (GvBiwaKey(g_elqa[q].chr) && ScD2(g_elqa[q].p, at) < g2) return 1;
    const uint64_t pl = PlayerChar(); if (!pl) return 0; uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float p[3]; if (RxAliveEnemy(list[i], pl) && GvIsBiwa(list[i]) && GvPos(list[i], p) && ScD2(p, at) < g2) return 1; }
    return 0;
}
static void GvNote(float x, float z) { const ULONGLONG now = GetTickCount64(); int o = 0; for (int i = 0; i < 16; ++i) { if (!g_gvb[i].seen) { o = i; break; } if (g_gvb[i].seen < g_gvb[o].seen) o = i; } g_gvb[o].x = x; g_gvb[o].z = z; g_gvb[o].seen = now; }
static void GvUnnote(float x, float z) { for (int i = 0; i < 16; ++i) if (g_gvb[i].seen && g_gvb[i].x == x && g_gvb[i].z == z) g_gvb[i].seen = 0; }
// the spawn did not work (refused, or he fell through the floor and is deleted): another spot, three times at most
static void GvAgain(const char* why) {
    GvUnnote(g_gv_curp[0], g_gv_curp[1]); const int i = g_gv_cur; g_gv_cur = -1; if (i < 0 || g_gv[i].st != GV_SENT) return;
    g_gv[i].st = ++g_gv[i].tries < 3 ? GV_PLACE : GV_NO; Log("GRAVES Biwa Boku-boku at %.0f %.0f: %s -> %s", g_gv[i].p[0], g_gv[i].p[2], why, g_gv[i].st == GV_PLACE ? "another spot" : "given up");
}
static void GvDone(uint32_t h) { if (!h) GvAgain("spawn refused"); else Log("GRAVES Biwa Boku-boku spawned: handle 0x%X", h); }
// revenants and Biwas, log only: who is raised, what our code sees in him, and how many a Biwa has raised
static void GvWatch(const Grave* g, int n, uint64_t pl, ULONGLONG now) {
    static struct { uint64_t comp, chr; ULONGLONG t; int told; } R[8]; static struct { uint64_t c; uint32_t n; ULONGLONG t; } W[8]; static int nl;
    for (int i = 0; i < 8; ++i) { if (!R[i].chr) continue; int k = 0; while (k < n && g[k].comp != R[i].comp) ++k;
        if (k == n || g[k].actor != R[i].chr) { Log("REVENANT %p gone after %.1f s", (void*)R[i].chr, (double)(now - R[i].t) / 1000.0); R[i].chr = 0; continue; }
        if (R[i].told < 2 && now - R[i].t >= (R[i].told ? 6000u : 1500u)) { ++R[i].told; const uint64_t c = R[i].chr; const uint32_t f = ElFileKeyOf(c); const int fi = f ? RxFileByKey(f) : -1; uint32_t id0 = 0, id1 = 0, st = 0; uint64_t row = 0, hp = 0, mx = 0;
            RxRd32(c, &id0); RxRd32(c + 4, &id1); RxRd32(c + OFF_ENEMYFLAG, &st); Rd64(c + 0xF8, &row); ActorHp(c, &hp, &mx);
            Log("REVENANT %p: key %u (0x%X) id 0x%X team %d (player %d) enemy flag 0x%X brain %d hostile %d move file %08X flags 0x%X boss bar %d hp %llu/%llu placement row %p grave state %u", (void*)c, id0 >> 4, id0, id1, ActorTeam(c), ActorTeam(pl), st,
                RxBrain(c) != 0, RxAliveEnemy(c, pl), f, fi >= 0 && fi < RX_NFILES ? (unsigned)kSqFlags[fi] : 0u, RxHasBossBar(c), hp, mx, (void*)row, g[k].cstate); } }
    for (int k = 0; k < n; ++k) { if (!g[k].actor) continue; int have = 0, fr = -1; for (int i = 0; i < 8; ++i) { have |= R[i].chr && R[i].comp == g[k].comp; if (!R[i].chr && fr < 0) fr = i; } if (have || fr < 0 || nl++ > 300) continue;
        R[fr].comp = g[k].comp; R[fr].chr = g[k].actor; R[fr].t = now; R[fr].told = 0; { int al = 0; for (int i = 0; i < 8; ++i) al += R[i].chr != 0; Log("REVENANT %p raised from the grave in slot %u at %.0f %.0f %.0f: %d alive now (game count %ld)", (void*)g[k].actor, g[k].slot, g[k].p[0], g[k].p[1], g[k].p[2], al, g_gv_ctr ? (long)*g_gv_ctr : -1L); } }
    uint64_t list[RX_LIST_GUARD]; const int m = RxList(list, RX_LIST_GUARD);
    for (int i = 0; i < m; ++i) { if (!RxAliveEnemy(list[i], pl) || !GvIsBiwa(list[i])) continue; uint64_t cp = 0; uint32_t c = 0, cd = 0; if (!Rd64(list[i] + 0x5A0, &cp) || !cp || !RxRd32(cp + 0xC, &c) || !RxRd32(cp + 8, &cd)) continue;
        int k = -1, fr = -1; for (int q = 0; q < 8; ++q) { if (W[q].c == list[i]) k = q; else if (fr < 0) { int live = 0; for (int z = 0; z < m; ++z) live |= W[q].c && list[z] == W[q].c; if (!live) fr = q; } }
        float p[3] = {0, 0, 0}; GvPos(list[i], p); float cf; memcpy(&cf, &cd, 4);
        if (k < 0 && fr >= 0) { W[fr].c = list[i]; W[fr].n = c; if (nl++ <= 300) Log("BIWA %p at %.0f %.0f %.0f, raised %u so far", (void*)list[i], p[0], p[1], p[2], c); }
        if (k >= 0 && now - W[k].t >= 5000 && nl < 300) { ++nl; W[k].t = now; uint64_t st = 0, hp = 0, mx = 0; uint32_t s48 = 0, fl = 0; Rd64(list[i] + 0x3A0, &st); RxRd32(st + 0x48, &s48); RxRd32(cp + 0x10, &fl); ActorHp(list[i], &hp, &mx);
            Log("BIWA %p raised %u, cooldown %.0f, playing %u, state %u, hp %llu/%llu, game count %ld, you %.0f m away", (void*)list[i], c, cf, fl & 255u, s48, hp, mx, g_gv_ctr ? (long)*g_gv_ctr : -1L, sqrtf(ScD2(p, g_trl_pp)) / 100.0f); }
        if (k >= 0 && W[k].n != c) { W[k].n = c; if (nl++ <= 300) Log("BIWA %p has raised %u revenant(s), cooldown %.0f", (void*)list[i], c, cf); } }
}
// every 500 ms from ElTick, in the world only
static void GvTick(const float* pp, uint64_t me, ULONGLONG now) {
    static Grave g[GV_MAX]; const int n = GvRead(g, GV_MAX);
    float p[GV_MAX][3]; uint8_t used[GV_MAX] = {0}; int m = 0, k2 = 0, k3 = 0, ko = 0, taken = 0;
    for (int i = 0; i < n; ++i) { if (g[i].skip || g[i].state != 1) { ++taken; continue; } if (GvRed(g[i].slot)) memcpy(p[m++], g[i].p, 12); else if (g[i].slot >= 21 && g[i].slot <= 30) ++k2; else if (g[i].slot >= 31 && g[i].slot <= 35) ++k3; else ++ko; }
    GvWatch(g, n, me, now);
    float mid[3] = {0, 0, 0}, midw[3]; const int big2 = GvGroup((const float (*)[3])p, used, m, (float)g_gv_zone2, midw), big = GvGroup((const float (*)[3])p, used, m, (float)g_gv_zone, mid);
    if (g_gv_log) { static int sig = -1, nl; static ULONGLONG tl; const int s = m * 1000003 + big * 10007 + k2 * 521 + k3 * 37 + ko + (int)mid[0] / 1000;
        if (s != sig && now - tl >= 5000 && nl < 500) { ++nl; sig = s; tl = now; float nd = 1e30f; for (int i = 0; i < m; ++i) { const float d = ScD2(p[i], pp); if (d < nd) nd = d; }
            Log("GRAVES red %d (nearest %.0f m), slots 21-30: %d, 31-35: %d, other: %d, not ready %d | biggest group %d within %d m, %.0f m away, %d within %d m%s", m, m ? sqrtf(nd) / 100.0f : -1.0f, k2, k3, ko, taken, big, g_gv_zone / 100, big ? sqrtf(ScD2(mid, pp)) / 100.0f : -1.0f, big2, g_gv_zone2 / 100, big >= g_gv_min || big2 >= g_gv_min2 ? " <- enough for a Biwa" : "");
            char b[900]; int bn = 0;   // the game's own fixed graves (big slot numbers) are only counted; the log line holds about 1000 characters
            for (int i = 0; i <= n; ++i) { if (i == n || bn > 840) { if (bn) Log("GRAVES list (slot:x,y,z, = ready, * = not ready, then the state, s = skipped)%s", b); bn = 0; if (i == n) break; } if (g[i].slot > 35) continue;
                bn += snprintf(b + bn, sizeof b - (size_t)bn, " %u:%.0f,%.0f,%.0f%s%u%s", g[i].slot, g[i].p[0], g[i].p[1], g[i].p[2], g[i].skip || g[i].state != 1 ? "*" : "=", g[i].state, g[i].skip ? "s" : ""); } } }
    if (!g_gv_on || g_el_dry) return;
    for (int i = 0; i < 16; ++i) { const float a[3] = {g_gvb[i].x, 0, g_gvb[i].z}; if (g_gvb[i].seen) { if (ScD2(a, pp) <= 15000.0f * 15000.0f) g_gvb[i].seen = now; else if (now - g_gvb[i].seen > (ULONGLONG)g_el_reset) g_gvb[i].seen = 0; }
        if (g_gv[i].seen) { if (ScD2(g_gv[i].p, pp) <= 15000.0f * 15000.0f) g_gv[i].seen = now; else if (now - g_gv[i].seen > (ULONGLONG)g_el_reset) memset(&g_gv[i], 0, sizeof g_gv[i]); } }
    for (int round = 0; round < GV_MAX; ++round) {   // the groups, biggest first; all of them: with pairs there are up to ten in the land, and one out of reach used up one of only 4 rounds
        int cnt = 0; const int gk = GvNextGroup((const float (*)[3])p, used, m, g_gv_min, (float)g_gv_zone, g_gv_min2, (float)g_gv_zone2, mid, &cnt); if (!gk) break; const float gr = (float)(gk == 2 ? g_gv_zone2 : g_gv_zone); const int gmin = gk == 2 ? g_gv_min2 : g_gv_min;
        float q[GV_MAX][3]; int nq = 0;
        for (int i = 0; i < m; ++i) if (!used[i] && GvIn(p[i], mid, gr)) { used[i] = 1; memcpy(q[nq++], p[i], 12); }
        const float d2 = ScD2(mid, pp); (void)cnt; if (d2 > GV_LOOK * GV_LOOK) continue;
        int s = -1, o = 0; for (int i = 0; i < 16; ++i) { if (g_gv[i].seen && ScD2(g_gv[i].p, mid) < 2000.0f * 2000.0f && fabsf(g_gv[i].p[1] - mid[1]) < 2.0f * GV_DY) { s = i; break; } if (g_gv[i].seen < g_gv[o].seen) o = i; }
        if (s < 0) { s = o; memset(&g_gv[s], 0, sizeof g_gv[s]); memcpy(g_gv[s].p, mid, 12); g_gv[s].n = nq; g_gv[s].t = g_gv[s].seen = now; continue; }
        if (g_gv[s].st == GV_WAIT) {   // graves arrive a few at a time: decide when the number has stood still for 5 s
            if (nq != g_gv[s].n) { g_gv[s].n = nq; g_gv[s].t = now; memcpy(g_gv[s].p, mid, 12); }
            if (now - g_gv[s].t < 5000 || d2 < 1500.0f * 1500.0f) continue;   // and never in front of your nose
            const int wo = CurWorld(), az = GvArena(mid, (float)g_gv_arena, wo);
            if (az >= 0) { g_gv[s].st = GV_NO; Log("GRAVES group of %d at %.0f %.0f %.0f: boss arena (map 0x%X, number %d, centre %.0f %.0f %.0f) within %d m -> never a Biwa Boku-boku here", nq, mid[0], mid[1], mid[2], (unsigned)wo & 255u, az, kArenaZone[az].x, kArenaZone[az].y, kArenaZone[az].z, g_gv_arena / 100); continue; }
            const int pct = GvChance(nq, gmin, g_gv_base, g_gv_step, g_gv_max), near_ = GvBiwaNear(mid[0], mid[2]), roll = (int)((g_sd_on ? (uint32_t)(SdMix(g_sd_seed ^ (uint64_t)(uint32_t)(int)(mid[0] / 1000.0f) << 32 ^ (uint32_t)(int)(mid[2] / 1000.0f)) >> 20) : ElRnd()) % 100u);   // from the world, as everybody else (2026-12-29)
            const int mem = GvRecall(mid); g_gv[s].st = !near_ && (mem < 0 ? roll < pct : mem) ? GV_PLACE : GV_NO; if (!near_) GvKeep(mid, g_gv[s].st == GV_PLACE);
            if (!near_ && mem >= 0) { Log("GRAVES group of %d at %.0f %.0f %.0f: PERSIST, as before -> %s", nq, mid[0], mid[1], mid[2], mem ? "Biwa Boku-boku" : "none"); continue; }
            if (near_) Log("GRAVES group of %d at %.0f %.0f %.0f, %.0f m away: another Biwa Boku-boku within %d m -> none", nq, mid[0], mid[1], mid[2], sqrtf(d2) / 100.0f, g_gv_gap / 100);
            else Log("GRAVES group of %d at %.0f %.0f %.0f, %.0f m away: roll %d against %d%% -> %s", nq, mid[0], mid[1], mid[2], sqrtf(d2) / 100.0f, roll, pct, g_gv[s].st == GV_PLACE ? "Biwa Boku-boku" : "none this visit");
            continue; }
        if (g_gv[s].st != GV_PLACE || d2 < 1500.0f * 1500.0f || d2 > GV_PUT * GV_PUT || now - g_gv[s].t < 1000 || !ElQueueFor(GV_CAMP, 1)) continue;
        g_gv[s].t = now; ScInstall(); float busy[RX_LIST_GUARD + EL_USED_N][3], at[3]; int nb = g_el_usedn; memcpy(busy, g_el_used, sizeof g_el_used[0] * (size_t)nb);
        { uint64_t list[RX_LIST_GUARD]; const int ln = RxList(list, RX_LIST_GUARD); for (int i = 0; i < ln; ++i) if (RxAliveEnemy(list[i], me) && GvPos(list[i], busy[nb])) ++nb; }
        if (GvBiwaNear(mid[0], mid[2])) { g_gv[s].st = GV_NO; Log("GRAVES another Biwa Boku-boku came within the gap -> none"); continue; }
        if (!g_sc_on || !g_sc_fn || !GvSpot(ScGameRay, (const float (*)[3])q, nq, (const float (*)[3])busy, nb, pp, ElRnd(), GvNeed(gk, nq), at)) { static int nf; if (nf++ % 20 == 0 && nf < 400) Log("GRAVES no clean ground among the %d graves at %.0f %.0f yet: waiting", nq, mid[0], mid[2]); continue; }
        { float d_; const char* h_; if (!PpOk(at, me, &d_, &h_)) continue; }   // not before your eyes (popin.h): he waits
        uint32_t pool[64], ty = kGvBiwa[0]; { const int gap = g_gv_gap; g_gv_gap = 0; const int np = ElHumPool(at[0], at[2], pool, 64, 0); g_gv_gap = gap; for (int i = 0; i < np; ++i) if (GvBiwaKey(pool[i])) { ty = pool[i]; break; } }   // the area's own variant when it has one
        { const int bl = NbClose(at); if (bl >= 0) { g_gv[s].st = GV_NO; NbSay(bl, 1, "the Biwa Boku-boku of red graves"); continue; } }   // boss_limit.h: graves come and go
        ElUsed(at); GvNote(at[0], at[2]); g_gv[s].st = GV_SENT; g_gv_cur = s; g_gv_curp[0] = at[0]; g_gv_curp[1] = at[2];
        g_elqa[g_elq_n].chr = ty; memcpy(g_elqa[g_elq_n].p, at, 12); g_elqa[g_elq_n].yaw = atan2f(pp[0] - at[0], pp[2] - at[2]) * 57.2957795f; g_elqa[g_elq_n].camp = GV_CAMP; g_elqa[g_elq_n].hp = 0; g_elqa[g_elq_n].add = 2; g_elqa[g_elq_n].ps = g_elqa[g_elq_n].bl = 0; ++g_elq_n;
        float gd = 1e30f; for (int i = 0; i < nq; ++i) { const float d = ScD2(q[i], at); if (d < gd) gd = d; }
        Log("GRAVES Biwa Boku-boku (type %u) goes to %.0f %.0f %.0f: tested ground, nearest grave %.1f m, you %.0f m away", ty, at[0], at[1], at[2], sqrtf(gd) / 100.0f, sqrtf(ScD2(at, pp)) / 100.0f);
    }
}
#endif  // RX_PURE_ONLY
#endif  // GRAVES_H
