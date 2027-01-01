// map_travel.h - [Spawns] BossTravel: go to the bosses of field_boss.h and boss_swap.h at once, for testing (user 2026-12-29, local only). 0 (default) = off.
// A boss (his mark on the map, or his row in F10 > Enemy Encounters > Advanced > Travel to a boss): straight to him, 11-20 m away, in the open field and in the mission he belongs to (user 2026-12-30: "teleport directly to the new yellow map
// markers both open field and in missions"). The map's own confirm button on a mark does it (MtBoss), or the key [Spawns] BossTravelKey (Insert). He comes at once although you are nearer than he otherwise comes (g_fb_call).
// Another place: the key takes you there in the open field; in a main mission to the shrine nearest to it, one of the mission's own, reached or not, mission cleared or not (user 2026-12-29: "just let me do it regardless").
// Either way it can pass by gates and steps of a mission you have not cleared. No ground there (not loaded, or a part of the mission that is not there yet) = back to where you were, with a word on the screen.
// The game's own map: its confirm button on a shrine the game would not take you to (locked, or no travel from where you are) goes there too (user 2026-12-29: "make it work on just selecting locked shrines on the map"). The two calls
// its confirm makes for a shrine are ours first (MtPick); a shrine the game travels to itself goes the game's way, with its question. The way out of the map (fade, close) is the game's, only the request at its end is ours, without a
// number: so the shrine stays locked, and is no last shrine. Shrines you have not found yet are shown on that map while the row is on; nothing notes them as found.
// How: the game's own fast travel (FastTravelSeqRequest 22395AC, the request its map makes) with a place in it and NO shrine number: fade, load what is round the place, put you on the ground (its own line test over 1000 m),
// fade in. Without a number it notes no last shrine, unlocks nothing and marks nothing. At its end the game saves by itself, as after every journey.
// Then, still under the cover, the ground is looked at with the game's line test (scatter.h): beside a boss a spot 11-20 m away from which one can walk to him; elsewhere dry ground that is no roof. A better spot than the one
// the game took = a second journey there. Nothing to stand on = back to where you came from.
// Only reads the keyboard; no input of the game is used, changed or held back. Off in co-op, in a mode of ours, while a boss has a health bar, during loads and scenes, when you are dead. Part of elite.h's world (after
// field_map.h). Pure part: tests/ai/map_travel_test.c.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "hazard_gen.h"
#define MT_SNAP 30.0f       // so near a mark (map units, the picture is 1080 high) the cursor means the boss
#define MT_POINT 20.0f      // the same for the map's confirm button: tighter, it also puts pins
#define MT_AWAY 1500.0f     // from the boss (user 2026-12-30: right to him). Enemies see 15 m at most
#define MT_LEVEL 1500.0f    // farther above or below him is another floor
typedef struct { uint32_t id; float at[3]; uint8_t open; } MtShrine;   // open: you have prayed there
// the place under a spot of the map: field_map.h FmSpot backwards
static int MtPlace(const FmView* w, float u, float v, float* x, float* z) { if (!FmSane(w)) return 0; const float a = (u - w->ox) / w->kx + 0.5f, b = (v - w->oy) / w->ky + 0.5f; *x = a * w->sx + (float)w->mx; *z = (1.0f - b) * w->sz + (float)w->mz; return a > 0 && a < 1 && b > 0 && b < 1; }
static int MtNear(const float (*spot)[2], int n, float u, float v, float snap) { int k = -1; float d = snap * snap; for (int i = 0; i < n; ++i) { const float a = spot[i][0] - u, b = spot[i][1] - v, q = a * a + b * b; if (q < d) { d = q; k = i; } } return k; }
// "north-east" (from the shrine, north = -z) -> the angle from him back to the shrine, degrees, 0 = +z. That is the way one comes
static float MtBack(const char* dir) { const int n = strstr(dir, "north") != 0, s = strstr(dir, "south") != 0, e = strstr(dir, "east") != 0, w = strstr(dir, "west") != 0; const float x = (float)(w - e), z = (float)(n - s); return x || z ? atan2f(x, z) * 57.29578f : 0; }
// the confirm button on the map: does the mark mean it? shrine = the game has a shrine under the cursor, mark and icon = how far the cursor is from ours and from the game's nearest icon. The shrine when it is nearer
static int MtMeans(int shrine, float mark, float icon) { return mark < MT_POINT && !(shrine && icon < mark); }
static float MtYaw(const float* a, const float* b) { return atan2f(b[0] - a[0], b[2] - a[2]) * 57.29578f; }   // from a one looks at b
// the shrine for a place: the nearest one, height counts three times (another floor). The ones you have not reached count too. level 0 = the height of the place is not known
static int MtShrineOf(const MtShrine* s, int n, const float* at, int level) {
    int k = -1; float d = 1e30f; for (int i = 0; i < n; ++i) { const float x = s[i].at[0] - at[0], y = level ? 3.0f * (s[i].at[1] - at[1]) : 0, z = s[i].at[2] - at[2], q = x * x + y * y + z * z; if (q < d) { d = q; k = i; } } return k; }
enum { MT_COOP = 1, MT_MODE = 2, MT_BAR = 4, MT_LOAD = 8, MT_DEAD = 16, MT_SCENE = 32, MT_SHUT = 64, MT_BUSY = 128, MT_BLIND = 256 };
static const char* MtNo(int f) {   // why not, 0 = you may
    return f & MT_BLIND ? "the map or the mission cannot be read" : f & MT_LOAD ? "the game is loading" : f & MT_DEAD ? "you are dead" : f & MT_COOP ? "not in co-op" : f & MT_MODE ? "not in a Boss Match, a run or another mode" : f & MT_SCENE ? "not in a scene" :
        f & MT_BAR ? "not while a boss fights you" : f & MT_BUSY ? "you are on the way already" : f & MT_SHUT ? "the game allows no travel right now" : 0; }
// the map's confirm on a shrine. 0 = the game's own way, 1 = ours, 2 = other region or Journey, 3 = not now
static int MtOurs(int on, int game, int why, int same) { return !on || game ? 0 : why ? 3 : same ? 1 : 2; }
static int g_mt_map; static uint32_t g_mt_ms;   // where you are, for the ground that hurts
#define MT_HURT 300.0f
static int MtHurts(const float p[3]) { return HzNear(g_mt_map, g_mt_ms, p, 1e9f) < MT_HURT; }   // lava and the like: never put you there (user 2026-12-31: "Mezuki spawned in lava")
static int MtStand(ScRay ray, const float p[3]) { return ScRoom(ray, p) && !AsWet(p) && !MtHurts(p); }
static int MtRoof(ScRay ray, const float p[3]) { static ScIsle j; ScIsleStart(&j, p); return ScIsleStep(&j, ray, SI_BIG + 4) == 1; }
// a spot beside him: first those from which one can walk to him, then any on his level. prefer = the way one comes from
static int MtBeside(ScRay ray, const float at[3], float prefer, float out[3]) {
    static const float R[5] = {MT_AWAY, 1700.0f, 1300.0f, 2000.0f, 1100.0f};
    for (int pass = 0; pass < 2; ++pass) for (int r = 0; r < 5; ++r) for (int k = 0; k < 18; ++k) { const float a = (prefer + (float)((k + 1) / 2) * (k & 1 ? 20.0f : -20.0f)) / 57.29578f; float p[3] = {at[0] + sinf(a) * R[r], at[1], at[2] + cosf(a) * R[r]};
        if (!pass) { if (!ScTrace(ray, at, p[0], p[2], &p[1])) continue; } else { int ok = 0; for (int h = 0; h < 7 && !ok; ++h) { static const float H[7] = {0, 200.0f, -200.0f, 400.0f, -400.0f, 600.0f, -600.0f}; ok = ScGround(ray, p[0], at[1] + H[h], p[2], &p[1]); } if (!ok) continue; }
        if (!MtStand(ray, p) || (pass && MtRoof(ray, p))) continue; memcpy(out, p, 12); return pass ? 2 : 1; }
    return 0; }
// the spots the walk map of the game gives for him (kFbLand), best first: the ground must be there now and dry
static int MtLand(ScRay ray, int i, float out[3]) { for (int k = 0; k < kFbLand[i].n; ++k) { float p[3]; memcpy(p, kFbLand[i].at[k], 12); int ok = 0; for (int h = 0; h < 3 && !ok; ++h) { static const float H[3] = {0, 150.0f, -150.0f}; ok = ScGround(ray, p[0], kFbLand[i].at[k][1] + H[h], p[2], &p[1]); } if (!ok || fabsf(p[1] - kFbLand[i].at[k][1]) > 300.0f || !MtStand(ray, p)) continue; memcpy(out, p, 12); return k + 1; } return 0; }
// ground for a place chosen on the map: here, else the floor under a roof, else round it, 60 m at the most. from = the height the game found
static int MtDry(ScRay ray, const float from[3], float out[3]) {
    static const float R[7] = {0, 500.0f, 1000.0f, 1800.0f, 2800.0f, 4200.0f, 6000.0f};
    for (int r = 0; r < 7; ++r) for (int k = 0; k < (r ? 10 : 1); ++k) { const float a = (float)k * 0.6283185f, x = from[0] + sinf(a) * R[r], z = from[2] + cosf(a) * R[r]; float top = from[1] + (r ? 1500.0f : 170.0f);
        for (int f = 0; f < 5; ++f) { const float s[3] = {x, top, z}, e[3] = {x, from[1] - 6000.0f, z}; float h[3], n[3]; if (!ray(s, e, 0, h, n)) break; top = h[1] - 60.0f; const float p[3] = {x, h[1], z}; if (n[1] < 0.82f || !MtStand(ray, p) || MtRoof(ray, p)) continue; memcpy(out, p, 12); return r ? 2 : f ? 3 : 1; } }
    return 0; }
static int MtFeet(ScRay ray, const float p[3]) { const float a[3] = {p[0], p[1] + 100.0f, p[2]}, b[3] = {p[0], p[1] - 300.0f, p[2]}; float h[3], n[3]; return ray(a, b, 0, h, n) && n[1] > 0.3f; }   // something to stand on
#ifndef RX_PURE_ONLY
// the request, 80h bytes: +0 place, +10 yaw, +20 / +21 ground within 1000 m / 1 m, +24 number of the shrine (0 = none is noted), +28..2C flags as the game's own request without a number has them (1E468B0), 2C = never the last shrine instead
typedef struct { __attribute__((aligned(16))) float at[4]; float yaw; uint8_t cam; uint8_t p0[3]; float cam2[2]; uint8_t far_, near_; uint8_t p1[2]; uint32_t point; uint8_t f28, f29, f2a, f2b, f2c; uint8_t p2[3]; uint32_t wait; uint32_t p3; uint8_t call[0x48]; } MtReq;
_Static_assert(sizeof(MtReq) == 0x80 && offsetof(MtReq, far_) == 0x20 && offsetof(MtReq, point) == 0x24 && offsetof(MtReq, f2c) == 0x2C && offsetof(MtReq, call) == 0x38, "request");
#define MT_POST "48 83 EC 28 48 8B D1 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 05 E8 ?? ?? ?? ?? 48 83 C4 28 C3 CC CC CC 40 53 48 83 EC 40 48 8B D9 E8 ?? ??"
#define MT_FILL "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 20 57 41 56 41 57 48 83 EC 30 48 8B F1 44"
#define MT_CAN "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 12 80 B8 D0 02 00 00 00 75 09 80 B8 DC 01 00 00 00 75 03 B0 01 C3 32 C0 C3"
#define MT_OPEN "48 89 5C 24 18 48 89 74 24 20 55 57 41 54 41 56 41 57 48 8B EC 48 83 EC 70 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 F8 45 33 E4 89 55 B0"
#define MT_STOP "83 21 00 48 8B D9 83 61 04 00 33 D2 48 8D 4D C7 41 B8 80 00 00 00 E8"
#define MT_CURSOR "40 53 48 81 EC B0 00 00 00 48 8B DA 48 81 C1 40 01 00 00 48 8D 54 24 78 41 B8 21 00 00 00 E8"
#define MT_CONF "48 C1 E2 08 48 03 D1 48 8D 4C 24 20 E8 ?? ?? ?? ?? 83 BC 24 08 01 00 00 01 74 ?? 83 BC 24 08 01 00 00 05 75 ?? 80 BB EC 2C 00 00 01 74 ?? 48 8B CB E8 ?? ?? ?? ?? EB ?? 48 8B CB E8"
#define MT_GO "48 89 5C 24 08 57 48 83 EC 20 80 B9 18 22 00 00 04 48 8B D9 0F 85 ?? ?? ?? ?? 48 8B 89 50 25 00 00 48 8B 83 58 25 00 00 8B BB C4 21 00 00 48 2B C1 48 C1 F8 08 48 3B F8 0F 87 ?? ?? ?? ?? 48 C1 E7 08 48 03 F9 80 BF F8 00 00 00 00 75 ?? B9 ?? ?? ?? ?? 33 D2 E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 8A 93 BA 20 00 00 8A 8F F0 00 00 00 E8 ?? ?? ?? ?? 84 C0 74 ?? 8B 87 C0 00 00 00"
#define MT_OUT "40 53 48 83 EC 40 8A 81 BA 20 00 00 48 8B D9 38 81 34 2D 00 00 74 ?? E8"
#define MT_MAY "44 8D 77 01 84 C0 75 17 E8 ?? ?? ?? ?? 84 C0 74 09 E8 ?? ?? ?? ?? 84 C0 75 05 40 8A DF EB 03 41 8A DE 48 8B CE E8 ?? ?? ?? ?? 22 D8 40 38 BD F8 00 00 00"
#define MT_SEEN "F3 0F 7F 45 C0 F3 0F 7F 4D D0 F3 0F 7F 45 E0 F3 0F 7F 4D F0 E8 ?? ?? ?? ?? 44 0F B6 F0 48 85 F6 74 08 48 8B CE E8 ?? ?? ?? ?? 45 84 F6 0F 84"
static int g_mt_on, g_mt_key; static uint64_t g_mt_seq, g_mt_reg; static void (*g_mt_post)(void*); static uint8_t (*g_mt_fill)(void*, uint32_t); static uint8_t (*g_mt_can)(void); static uint8_t (*g_mt_open)(uint64_t, uint32_t); static void (*g_mt_stop)(uint64_t); static void* (*g_mt_cur)(uint64_t, float*);
static volatile LONG g_mt_want; static volatile LONG64 g_mt_looked;   // from the page: 1 + the row; when it was drawn last
typedef struct { const char *name, *place, *dir; int m; uint32_t mission; uint8_t map, st; } MtRow; static MtRow g_mt_row[FM_N]; static volatile LONG g_mt_here, g_mt_mis;   // st: 0 not there, 1 there, 2 beaten. here = the map, mis = the mission
enum { MT_IDLE, MT_FIELD, MT_BOSS, MT_SHRINE, MT_BACK };
static struct { int st, old, saw, tries, mark;   // old: the journey before this one still ends
    float at[3], from[3], yaw, prefer; ULONGLONG t, idle; char what[96]; } g_mt;
static void MtMapInstall(void);
static void MtInstall(void) {
    AiPat P[6] = {{MT_POST}, {MT_FILL}, {MT_CAN}, {MT_OPEN}, {MT_STOP}, {MT_CURSOR}}; if (!g_mt_on) return; ScInstall(); AiFind(P, 6); int ok = 1; for (int i = 0; i < 5; ++i) ok &= P[i].hits == 1;
    if (ok) { const uint8_t *q = P[0].at, *f = P[1].at + 0x20, *w = f[0] == 0xE8 ? (const uint8_t*)AiRel(f) : 0; g_mt_seq = (uint64_t)(q + 14) + (int64_t)*(const int32_t*)(q + 10); ok = w && !memcmp(w, "\x48\x89\x5C\x24\x08\x48\x89\x74\x24\x10\x57\x48\x83\xEC\x20\x48\x8B\x05", 18) && !memcmp(P[4].at - 0x20, "\x48\x89\x5C\x24\x10\x55\x48\x8D\x6C\x24\xA9", 11);
        if (ok) { g_mt_reg = (uint64_t)(w + 22) + (int64_t)*(const int32_t*)(w + 18); g_mt_post = (void (*)(void*))q; g_mt_fill = (uint8_t (*)(void*, uint32_t))P[1].at; g_mt_can = (uint8_t (*)(void))P[2].at; g_mt_open = (uint8_t (*)(uint64_t, uint32_t))P[3].at; g_mt_stop = (void (*)(uint64_t))(P[4].at - 0x20); } }
    if (ok && P[5].hits == 1) g_mt_cur = (void* (*)(uint64_t, float*))P[5].at;
    if (!ok || !g_sc_fn) { g_mt_on = 0; Log("BOSS TRAVEL off: %s", ok ? "the game's line test was not found" : "the game's fast travel is not as known on this version"); } else Log("BOSS TRAVEL on: key 0x%X while the map is open%s", g_mt_key, g_mt_cur ? "" : " (the map's cursor was not found: only the list in the menu)"); if (g_mt_on) MtMapInstall(); }
static void MtSay(int bad, const char* fmt, ...) { char m[200]; va_list a; va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a); Log("BOSS TRAVEL: %s", m); const N3OverlayApi* o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, "Nioh3Menu"); if (o && o->toast) o->toast(m, bad ? 0x60C0FF : 0xB8C4CE, bad ? 7000 : 4000); }
static int MtSeq(void) { uint64_t s = 0; uint32_t v = 0; return Rd64(g_mt_seq, &s) && s && RxRd32(s, &v) && v < 64 ? (int)v : -1; }
static int MtMayNow(void) {
    uint64_t c = 0, m = 0; const uint64_t me = PlayerChar(); int f = 0; if (AiLoading() || AiStop() < 0 || !me) return MT_LOAD; if (CurWorld() <= 0 || !g_ps_known) f |= MT_BLIND; if (g_on.on) f |= MT_COOP; if (AiSession() || ElNoAddMode()) f |= MT_MODE;
    if (g_rx_nbar > 0) f |= MT_BAR; if (!ActorHp(me, &c, &m) || !m || (int64_t)c <= 0) f |= MT_DEAD; if (N3EventSceneCheck() == 1 && N3EventScene()) f |= MT_SCENE; if (g_mt.st || MtSeq() != 0) f |= MT_BUSY; if (!f && !g_mt_can()) f |= MT_SHUT; return f; }
static int MtSend(const float* at, float yaw, uint32_t shrine, int far_) {   // shrine: its own place and facing
    MtReq q; memset(&q, 0, sizeof q); if (shrine) { if (!g_mt_fill(&q, shrine)) return 0; memcpy(g_mt.at, q.at, 12); } else { memcpy(q.at, at, 12); q.at[3] = 1.0f; q.yaw = yaw; }
    q.far_ = (uint8_t)far_; q.near_ = !far_; q.point = 0; q.f28 = q.f29 = q.f2a = 0; q.f2b = q.f2c = 1; q.wait = 0; memset(q.call, 0, sizeof q.call); g_mt.old = MtSeq() > 0; g_mt_post(&q); g_mt.saw = 0; g_mt.t = GetTickCount64(); g_mt.idle = 0; return 1; }
static int MtBegin(int st) { float p[4]; if (!PlayerPos(p)) return 0; memcpy(g_mt.from, p, 12); g_mt.st = st; g_mt.tries = 0; return 1; }
static uint32_t MtNumber(void) { uint64_t mm = 0, ms = 0; uint32_t v = 0; return GrRd64(Grva(0x47514D0), &mm) && mm && Rd64(mm + 8, &ms) && ms && RxRd32(ms + 0x14, &v) ? v : 0; }   // the retry point: one of the mission's own
static int MtShrines(MtShrine* out, int cap) {   // the shrines of the mission you are in: the set of points its retry point belongs to
    uint64_t reg = 0, a = 0, e = 0, db = 0; const uint32_t me = MtNumber(); if (!me || !Rd64(g_mt_reg, &reg) || !reg || !Rd64(reg + 0x18, &a) || !Rd64(reg + 0x20, &e) || e < a || e - a > 16 * 4096 || !GrRd64(Grva(0x4751848), &db) || !db) return 0;
    for (; a < e; a += 16) { uint64_t o = 0, d = 0, t = 0; uint32_t live = 0, n = 0; if (!Rd64(a, &o) || !o || !Rd64(o + 0x10, &d) || !d || !RxRd32(d + 0x460, &live) || !live || !Rd64(d + 0x418, &t) || !t || !RxRd32(t + 4, &n) || n > 4096) continue;
        int mine = 0, k = 0; for (uint32_t i = 0; i < n && !mine; ++i) { uint32_t id = 0; mine = RxRd32(t + 8 + i * 0xA8ull, &id) && id == me; } if (!mine) continue;
        for (uint32_t i = 0; i < n && k < cap; ++i) { const uint64_t r = t + 8 + i * 0xA8ull; uint32_t id = 0, map = 0; if (!RxRd32(r, &id) || !id || !RxRd32(r + 0xC, &map) || !map || !RxRdF(r + 0x40, &out[k].at[0]) || !RxRdF(r + 0x44, &out[k].at[1]) || !RxRdF(r + 0x48, &out[k].at[2])) continue; out[k].id = id; out[k].open = g_mt_open(db, id) != 0; ++k; }
        return k; }
    return 0; }
static void MtMission(const float* at, int level, const char* who) {   // to the nearest shrine of the mission
    static MtShrine s[64]; const int n = MtShrines(s, 64); uint64_t db = 0; const uint32_t mis = (uint32_t)g_ps_place; const int clear = GrRd64(Grva(0x4751848), &db) && db && ((uint8_t (*)(uint64_t, int))GrFn(0x702B64))(db, (int)mis) != 0;
    const int k = MtShrineOf(s, n, at, level); Log("BOSS TRAVEL: mission 0x%X %s, %d shrines, nearest %u%s", mis, clear ? "cleared" : "not cleared", n, k >= 0 ? s[k].id : 0, k < 0 ? "" : s[k].open ? " (reached)" : " (not reached)");
    if (k < 0) { MtSay(1, "The shrines of this mission are not known: nothing done"); return; }
    if (!MtBegin(MT_SHRINE)) return; snprintf(g_mt.what, sizeof g_mt.what, "%.0f m to %s", ScD2(s[k].at, at) > 0 ? sqrtf(ScD2(s[k].at, at)) / 100.0f : 0, who); if (!MtSend(0, 0, s[k].id, 0)) { g_mt.st = MT_IDLE; MtSay(1, "The game does not know that shrine: nothing done"); } }
static int MtTo(int i) {   // row i of the list, mark i of the map; 1 = you are on the way
    const FmMark* m = &g_fm[i]; const uint32_t mis = (uint32_t)g_ps_place; const MbSwap* q = i >= FB_ALL + FB_NSWAP ? &kMbSwap[i - FB_ALL - FB_NSWAP] : 0; const FbRow* r = i < FB_ALL ? FbR(i) : 0; const FbSwap* s = !r && !q ? &kFbSwap[i - FB_ALL] : 0;
    const float* at = r ? r->at[0] : q ? q->at : s->at; const uint32_t need = r ? r->mission : q ? q->mission : 0; const int map = need ? 0 : r ? r->map : s->map; const char* nm = m->name ? m->name : g_mt_row[i].name ? g_mt_row[i].name : "the boss";
    if (need != mis) { if (need) MtSay(1, "First start the mission %s", r ? r->where : q->where); else MtSay(1, "First leave the mission: he is in the open field"); return 0; } if (map && map != CurWorld()) { MtSay(1, "He is in %s: go to that region first", r ? r->where : s->where); return 0; }
    g_mt_map = CurWorld(); g_mt_ms = mis; if (!kFbLand[i].n && MtHurts(at)) { MtSay(1, "%s stands in lava: travel to the nearest shrine instead", nm); return 0; }   // no safe spot near him: do not even load it
    if (!MtBegin(MT_BOSS)) return 0; g_mt.mark = i; memcpy(g_mt.at, at, 12); g_mt.prefer = r ? r->yaw : s ? MtBack(s->dir) : 0; snprintf(g_mt.what, sizeof g_mt.what, "%s", nm); const float a = g_mt.prefer / 57.29578f; float p[3] = {at[0] + sinf(a) * MT_AWAY, at[1], at[2] + cosf(a) * MT_AWAY}; if (kFbLand[i].n) memcpy(p, kFbLand[i].at[0], 12);
    Log("BOSS TRAVEL: to %s at %.0f %.0f %.0f, from %.0f %.0f %.0f", nm, at[0], at[1], at[2], g_mt.from[0], g_mt.from[1], g_mt.from[2]); if (!MtSend(p, MtYaw(p, at), 0, 1)) { g_mt.st = MT_IDLE; return 0; } return 1; }
static void MtCursor(uint64_t w) {   // the key, with the map open
    FmView v; int region = 0; static FmIcon ic[256]; float c[4] = {0}; uint64_t mg = 0, cw = 0; if (!g_mt_cur || !FmRead(w, &v, &region) || !FmProven(&v, ic, FmOwn(w, ic, 256))) { MtSay(1, "The place on the map cannot be read: use F10 > Enemy Encounters > Advanced > Travel to a boss"); return; }
    if (!GrRd64(Grva(0x45C84A8), &mg) || !mg || !Rd64(mg + 0x238, &cw) || !cw) { MtSay(1, "The map shows no cursor right now"); return; } g_mt_cur(cw, c); if (!isfinite(c[0]) || !isfinite(c[1]) || fabsf(c[0]) > 3000 || fabsf(c[1]) > 1000) { MtSay(1, "The map's cursor cannot be read"); return; }
    const uint32_t mis = (uint32_t)g_ps_place; FmWho(region); float at[FM_N][2]; for (int i = 0; i < FM_N; ++i) { at[i][0] = at[i][1] = 1e6f; if (g_fm[i].on && g_fm[i].map == region) FmSpot(&v, g_fm[i].x, g_fm[i].z, &at[i][0], &at[i][1]); }
    float p[3] = {0}; const int k = MtNear((const float (*)[2])at, FM_N, c[0], c[1], MT_SNAP), in = MtPlace(&v, c[0], c[1], &p[0], &p[2]); Log("BOSS TRAVEL: cursor %.1f %.1f = %.0f %.0f on map %02X, mark %d%s%s", c[0], c[1], p[0], p[2], region, k, k >= 0 ? " " : "", k >= 0 ? g_fm[k].name : "");
    if (!FmHere(region)) { MtSay(1, "That is another region: go there first with the game's own map"); return; } if (k >= 0) { MtTo(k); return; } if (!in) { MtSay(1, "There is nothing under the cursor"); return; } if (mis) { MtMission(p, 0, "that place"); return; }
    if (!MtBegin(MT_FIELD)) return; p[1] = g_mt.from[1]; memcpy(g_mt.at, p, 12); snprintf(g_mt.what, sizeof g_mt.what, "the place on the map"); if (!MtSend(p, MtYaw(g_mt.from, p), 0, 1)) g_mt.st = MT_IDLE; }
// ---- the confirm button of the game's own map on a shrine (3.1.1: 1F41BFC; icons 100h bytes from +2550 on, the one under the cursor +21C4: +C0 shrine, +F0 region, +F8 the game travels there)
static void (*o_mt_ask)(uint64_t); static void (*o_mt_pin)(uint64_t); static void (*o_mt_out)(uint64_t); static uint8_t (*o_mt_seen)(uint64_t, uint32_t);   // its question / its pin / the end of its way out / is a shrine shown
static void (*g_mt_go)(uint64_t); static uint8_t (*g_mt_same)(uint8_t, uint8_t); static uint8_t (*g_mt_free)(void); static uint8_t (*g_mt_by)(void); static uint8_t (*g_mt_let)(void); static uint8_t (*g_mt_all)(uint64_t);
static volatile LONG g_mt_why = MT_BLIND, g_mt_show, g_mt_shown; static volatile LONG64 g_mt_asked; static volatile LONG g_mt_out_id, g_mt_out_boss; static volatile LONG64 g_mt_out_t;   // why: MtMayNow of the last tick
static int MtJourney(uint64_t w) { uint64_t mm = 0, ms = 0; uint8_t a = 0, b = 0; __try { if (!GrRd64(Grva(0x47514D0), &mm) || !mm || !Rd64(mm + 8, &ms) || !ms) return 0; a = *(volatile uint8_t*)(ms + 0x10); b = *(volatile uint8_t*)(w + 0x2CEC); return a == b; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static int MtPick(uint64_t w) {   // 1 = we have taken it
    int r = 0; uint32_t id = 0; __try {
        uint64_t a = *(volatile uint64_t*)(w + 0x2550), e = *(volatile uint64_t*)(w + 0x2558); const uint32_t i = *(volatile uint32_t*)(w + 0x21C4); if (!a || e < a || i >= (e - a) >> 8 || *(volatile uint8_t*)(w + 0x2218) != 4) return 0;
        volatile uint8_t* c = (volatile uint8_t*)(a + ((uint64_t)i << 8)); id = *(volatile uint32_t*)(c + 0xC0); if (!id) return 0; const uint8_t was = c[0xF8];
        const int game = was && (g_mt_free() || (g_mt_by() && g_mt_let())) && g_mt_all(w), fresh = GetTickCount64() - (ULONGLONG)g_mt_asked < 2000, why = fresh ? (int)g_mt_why | (g_mt.st ? MT_BUSY : 0) : MT_BLIND;
        r = MtOurs(g_mt_on && lg_on(), game, why, g_mt_same(c[0xF0], *(volatile uint8_t*)(w + 0x20BA)) && MtJourney(w)); if (!r) return 0;
        if (r == 3) { MtSay(1, "No travel: %s", MtNo(why)); return 0; } if (r == 2) { MtSay(1, "That shrine is in another region: go to a shrine there first that you have reached"); return 0; }
        MtReq q; memset(&q, 0, sizeof q); if (!g_mt_fill(&q, id)) { MtSay(1, "The game does not know that shrine: nothing done"); return 0; }
        g_mt_out_id = (LONG)id; g_mt_out_t = (LONG64)GetTickCount64(); c[0xF8] = 1; g_mt_go(w); c[0xF8] = was;
        if (*(volatile uint8_t*)(w + 0x20B9) != 0xE) { g_mt_out_id = 0; MtSay(1, "The map did not let you go: nothing done"); return 1; }
        Log("BOSS TRAVEL: shrine %u chosen on the map, the game would not travel there (icon %d)", id, was); return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_mt_out_id = 0; Log("BOSS TRAVEL: the map's shrine could not be read"); return 0; } }
// the confirm button on one of our marks (they must be shown): the map goes out by the same way as for a shrine. That way wants a shrine: one of this region is lent to it, its end (h_mt_out) sends you to the boss instead. 1 = we have taken it
static int MtBoss(uint64_t w) {
    if (!g_mt_on || !lg_on() || !g_fm_on || !g_mt_cur || !o_mt_out) return 0; __try {
        static FmIcon ic[256]; FmView v; int region = 0; float c[4] = {0}, at[FM_N][2], di = 1e6f; uint64_t mg = 0, cw = 0; const int n = FmOwn(w, ic, 256); if (!FmRead(w, &v, &region) || !FmProven(&v, ic, n) || !GrRd64(Grva(0x45C84A8), &mg) || !mg || !Rd64(mg + 0x238, &cw) || !cw) return 0;
        g_mt_cur(cw, c); if (!isfinite(c[0]) || !isfinite(c[1]) || fabsf(c[0]) > 3000 || fabsf(c[1]) > 1000) return 0; for (int i = 0; i < FM_N; ++i) { at[i][0] = at[i][1] = 1e6f; if (g_fm[i].on && g_fm[i].map == region) FmSpot(&v, g_fm[i].x, g_fm[i].z, &at[i][0], &at[i][1]); }
        const int k = MtNear((const float (*)[2])at, FM_N, c[0], c[1], MT_POINT); if (k < 0) return 0; for (int i = 0; i < n; ++i) { const float d = hypotf(ic[i].u - c[0], ic[i].v - c[1]); if (d < di) di = d; }
        volatile uint8_t* const kind = (volatile uint8_t*)(w + 0x2218); volatile uint32_t* const sel = (volatile uint32_t*)(w + 0x21C4); if (!MtMeans(*kind == 4, hypotf(at[k][0] - c[0], at[k][1] - c[1]), di)) return 0;
        Log("BOSS TRAVEL: mark %d %s chosen on the map (cursor %.1f %.1f, region %02X, kind %d)", k, g_fm[k].name, c[0], c[1], region, *kind);
        const int why = GetTickCount64() - (ULONGLONG)g_mt_asked < 2000 ? (int)g_mt_why | (g_mt.st ? MT_BUSY : 0) : MT_BLIND; if (why) { MtSay(1, "No travel: %s", MtNo(why)); return 1; } if (!FmHere(region) || !MtJourney(w)) { MtSay(1, "That is another region or Journey: go there first with the game's own map"); return 1; }
        const uint64_t a = *(volatile uint64_t*)(w + 0x2550), e = *(volatile uint64_t*)(w + 0x2558); int s = -1; for (uint64_t i = 0; a && e > a && i < (e - a) >> 8 && i < 1024; ++i) { volatile uint8_t* q = (volatile uint8_t*)(a + (i << 8)); if (*(volatile uint32_t*)(q + 0xC0) && g_mt_same(q[0xF0], *(volatile uint8_t*)(w + 0x20BA)) && (s < 0 || q[0xF8])) { s = (int)i; if (q[0xF8]) break; } }
        if (s < 0) { InterlockedExchange(&g_mt_want, k + 1); MtSay(0, "No shrine on this map to leave by: close the map and you go to %s", g_fm[k].name ? g_fm[k].name : "the boss"); return 1; }   // the way of the list in the menu: the game takes it as soon as it runs again
        volatile uint8_t* q = (volatile uint8_t*)(a + ((uint64_t)s << 8)); const uint8_t was = q[0xF8], wk = *kind; const uint32_t ws = *sel; g_mt_out_id = (LONG)*(volatile uint32_t*)(q + 0xC0); g_mt_out_boss = k + 1; g_mt_out_t = (LONG64)GetTickCount64();
        *kind = 4; *sel = (uint32_t)s; q[0xF8] = 1; g_mt_go(w); q[0xF8] = was; *sel = ws; *kind = wk; if (*(volatile uint8_t*)(w + 0x20B9) != 0xE) { g_mt_out_id = g_mt_out_boss = 0; MtSay(1, "The map did not let you go: nothing done"); } return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_mt_out_id = g_mt_out_boss = 0; Log("BOSS TRAVEL: the mark could not be read"); return 0; } }
static void h_mt_ask(uint64_t w) { if (!MtBoss(w) && !MtPick(w)) o_mt_ask(w); }
static void h_mt_pin(uint64_t w) { if (!MtBoss(w) && !MtPick(w)) o_mt_pin(w); }
static void (*o_mt_k[4])(uint64_t);   // the confirm on anything that is no shrine: bare ground, and three kinds of icons (B, 15, 20)
static void h_mt_k0(uint64_t w) { if (!MtBoss(w)) o_mt_k[0](w); }
static void h_mt_k1(uint64_t w) { if (!MtBoss(w)) o_mt_k[1](w); }
static void h_mt_k2(uint64_t w) { if (!MtBoss(w)) o_mt_k[2](w); }
static void h_mt_k3(uint64_t w) { if (!MtBoss(w)) o_mt_k[3](w); }
static void h_mt_out(uint64_t w) {   // the picture is dark, the map closes after this. The game's own way sends the shrine's number and makes it the last shrine: not for ours
    const uint32_t id = (uint32_t)InterlockedExchange(&g_mt_out_id, 0); const int boss = (int)InterlockedExchange(&g_mt_out_boss, 0); int ours = 0; __try { ours = id && GetTickCount64() - (ULONGLONG)g_mt_out_t < 60000 && *(volatile uint32_t*)(w + 0x2D30) == id && MtJourney(w); } __except (EXCEPTION_EXECUTE_HANDLER) { ours = 0; }
    if (ours && boss && !g_mt.st && MtTo(boss - 1)) { *(volatile uint32_t*)(w + 0x2D38) = 0; *(volatile uint8_t*)(w + 0x2D20) = 1; return; }
    if (ours && !g_mt.st && MtBegin(MT_SHRINE)) { snprintf(g_mt.what, sizeof g_mt.what, "You are at the shrine. It stays as it was"); if (MtSend(0, 0, id, 0)) { *(volatile uint32_t*)(w + 0x2D38) = 0; *(volatile uint8_t*)(w + 0x2D20) = 1; Log("BOSS TRAVEL: on the way to shrine %u", id); return; } g_mt.st = MT_IDLE; }
    if (id) Log("BOSS TRAVEL: shrine %u goes the game's own way (it becomes the last shrine)", id); o_mt_out(w); }
static uint8_t h_mt_seen(uint64_t db, uint32_t id) { const uint8_t r = o_mt_seen(db, id); if (r || !g_mt_show) return r; InterlockedIncrement(&g_mt_shown); return 1; }   // only for the list of icons of that map
static void MtMapInstall(void) {
    AiPat P[5] = {{MT_CONF}, {MT_GO}, {MT_OUT}, {MT_MAY}, {MT_SEEN}}; AiFind(P, 5); int ok = 1; for (int i = 0; i < 5; ++i) ok &= P[i].hits == 1; uint8_t *ask = 0, *pin = 0, *seen = 0; static const uint8_t pro[21] = {0x40,0x53,0x48,0x83,0xEC,0x40,0x8A,0x81,0xBA,0x20,0,0,0x48,0x8B,0xD9,0x38,0x81,0x34,0x2D,0,0};
    if (ok) { ask = (uint8_t*)P[0].at + 0x31; pin = (uint8_t*)P[0].at + 0x3B; seen = (uint8_t*)P[4].at + 0x14; const uint8_t* m = P[3].at; ok = AiRel(ask) + 0x96 == (uint64_t)m && m[-5] == 0xE8 && !memcmp((const void*)AiRel(seen), "\x89\x54\x24\x10\x53\x48\x83\xEC\x20\x48\x8B\x59\x08", 13);
        g_mt_go = (void (*)(uint64_t))P[1].at; g_mt_same = (uint8_t (*)(uint8_t, uint8_t))AiRel(P[1].at + 0x6B); g_mt_free = (uint8_t (*)(void))AiRel(m - 5); g_mt_by = (uint8_t (*)(void))AiRel(m + 8); g_mt_let = (uint8_t (*)(void))AiRel(m + 0x11); g_mt_all = (uint8_t (*)(uint64_t))AiRel(m + 0x25); }
    if (!ok) { Log("BOSS TRAVEL: the map's confirm button is not as known on this version (%d %d %d %d %d): locked shrines stay as in the game", P[0].hits, P[1].hits, P[2].hits, P[3].hits, P[4].hits); return; }
    // the end first: without it a trip would unlock
    if (!AI_HOOK(o_mt_out, P[2].at, pro, 6, h_mt_out, "BOSS TRAVEL map way out")) return; const int a = AiHookCall((void**)&o_mt_ask, ask, (void*)h_mt_ask, "BOSS TRAVEL map question"), b = AiHookCall((void**)&o_mt_pin, pin, (void*)h_mt_pin, "BOSS TRAVEL map pin"), c = AiHookCall((void**)&o_mt_seen, seen, (void*)h_mt_seen, "BOSS TRAVEL map icons");
    { static const uint8_t sel[16] = {0x3C,4,0x74,0x2E,0x3C,0xB,0x74,0x23,0x3C,0x15,0x74,0x18,0x3C,0x20,0x74,0xA}; uint8_t* const q = (uint8_t*)P[0].at; static void (*const h[4])(uint64_t) = {h_mt_k0, h_mt_k1, h_mt_k2, h_mt_k3}; static const int at[4] = {-0x42, -0x38, -0x2E, -0x27}; int n = 0;
      if (!memcmp(q - 0x52, sel, 16) && AiRel(q - 0x42) == (uint64_t)o_mt_pin) for (int i = 0; i < 4; ++i) n += AiHookCall((void**)&o_mt_k[i], q + at[i], (void*)h[i], "BOSS TRAVEL map confirm"); Log("BOSS TRAVEL: the map's confirm on a boss mark goes to him: %d of 4 places", n); }
    Log("BOSS TRAVEL: the map's confirm goes to every shrine%s%s", a && b ? "" : " (not for all: a place was taken)", c ? ", unfound ones are shown" : ""); }
static void MtMapTick(ULONGLONG now) {   // what the hooks need to know, never older than a moment
    static ULONGLONG t; static LONG told; if (!o_mt_out || now - t < 100) return; t = now; const int f = MtMayNow(); g_mt_why = f; g_mt_asked = (LONG64)now; g_mt_show = !(f & (MT_COOP | MT_MODE));
    const LONG n = g_mt_shown; if (n && !told) { told = 1; Log("BOSS TRAVEL: shrines you have not found are shown on the map"); } }
static void MtBackHome(const char* why) { if (g_mt.st == MT_BACK || g_mt.tries > 2) { g_mt.st = MT_IDLE; MtSay(1, "%s", why); return; } char m[96]; snprintf(m, sizeof m, "%s: back to where you were", why); snprintf(g_mt.what, sizeof g_mt.what, "%s", m); g_mt.st = MT_BACK; g_mt.tries = 3; if (!MtSend(g_mt.from, 0, 0, 0)) g_mt.st = MT_IDLE; }
static void MtArrived(void) {   // the game has put you there and the ground is loaded, mostly still under the cover
    float p[4], q[3]; if (!PlayerPos(p)) return; g_mt_map = CurWorld(); g_mt_ms = (uint32_t)g_ps_place; const ScRay ray = ScGameRay; const int feet = MtFeet(ray, p), was = g_mt.st;
    if (was == MT_BACK) { g_mt.st = MT_IDLE; MtSay(1, "%s", g_mt.what); return; }
    if (was == MT_SHRINE) { if (!feet) { MtBackHome("No ground at the shrine"); return; } g_mt.st = MT_IDLE; MtSay(0, "%s", g_mt.what); return; }
    if (g_mt.tries) { if (!feet) { MtBackHome("No ground there"); return; } g_mt.st = MT_IDLE; if (was == MT_BOSS) MtSay(0, "%s: %.0f m in front of you", g_mt.what, sqrtf(ScD2(p, g_mt.at)) / 100.0f); else MtSay(0, "You are there"); if (was == MT_BOSS) { g_fb_call = g_mt.mark; g_fb_call_t = GetTickCount64(); } return; }
    int k; if (was == MT_BOSS) { float b[3] = {g_mt.at[0], g_mt.at[1], g_mt.at[2]}; const int l = MtLand(ray, g_mt.mark, q); k = l ? 1 : FbGround(b, &b[1]) ? MtBeside(ray, b, g_mt.prefer, q) : 0; Log("BOSS TRAVEL: you are at %.0f %.0f %.0f (%s), spot of the walk map %d, spot beside him: %d", p[0], p[1], p[2], feet ? "ground" : "no ground", l, k); if (!k && feet && fabsf(p[1] - b[1]) < MT_LEVEL && !AsWet(p) && !MtHurts(p)) { k = 1; memcpy(q, p, 12); } }
    else { k = MtDry(ray, p, q); Log("BOSS TRAVEL: you are at %.0f %.0f %.0f (%s), dry ground: %d", p[0], p[1], p[2], feet ? "ground" : "no ground", k); }
    if (!k) { MtBackHome(was == MT_BOSS ? "There is no safe ground beside him yet" : "No safe ground there"); return; } g_mt.tries = 1; if (feet && ScD2(p, q) < 300.0f * 300.0f && fabsf(p[1] - q[1]) < 150.0f) { MtArrived(); return; }
    Log("BOSS TRAVEL: better at %.0f %.0f %.0f", q[0], q[1], q[2]); if (!MtSend(q, was == MT_BOSS ? MtYaw(q, g_mt.at) : MtYaw(g_mt.from, q), 0, 0)) g_mt.st = MT_IDLE; }
static void MtRows(void) {   // for the page
    const uint32_t owned = FbOwned(); InterlockedExchange(&g_mt_here, CurWorld()); InterlockedExchange(&g_mt_mis, g_ps_known ? (LONG)(uint32_t)g_ps_place : -1);
    for (int i = 0; i < FM_N; ++i) { MtRow o; memset(&o, 0, sizeof o); if (i < FB_ALL) { const FbRow* r = FbR(i); const int w = (r->mission ? g_mb_on : g_fb_on) ? FbWhoOf(r) : -1; if (w >= 0) { o.name = r->who[w].name; o.st = g_fb[i].beaten ? 2 : 1; } o.place = r->mission ? r->where : r->shrine; o.dir = r->dir; o.m = r->m; o.mission = r->mission; o.map = r->map; }
        else { const int j = i - FB_ALL; const MbSwap* q = j >= FB_NSWAP ? &kMbSwap[j - FB_NSWAP] : 0; const FbSwap* s = q ? 0 : &kFbSwap[j]; const int b = BsFind(q ? q->pid : s->pid); int why; const uint32_t c = g_bs_on && b >= 0 ? BsWant(&kBs[b], 1, owned, g_bs_has(kBs[b].now), g_bs_has(kBs[b].alt), &why) : 0; if (c) { o.name = BsName(&kBs[b], c); o.st = 1; } o.place = q ? q->where : s->shrine; o.dir = q ? "" : s->dir; o.m = q ? 0 : s->m; o.mission = q ? q->mission : 0; o.map = q ? 0 : s->map; }
        g_mt_row[i] = o; } }
static __attribute__((noinline)) void MtTick(void) {   // every frame, after FmTick
    static int down; static ULONGLONG tr; if (!g_mt_on || !lg_on()) return; const ULONGLONG now = GetTickCount64(); const LONG want = InterlockedExchange(&g_mt_want, 0); if (now - (ULONGLONG)g_mt_looked < 3000 && now - tr > 1000 && !AiLoading()) { tr = now; MtRows(); }
    MtMapTick(now);
    if (g_mt.st) { const int s = MtSeq(); if (s < 0) { g_mt.st = MT_IDLE; return; } if (g_mt.old) { if (s >= 6) { g_mt.t = now; return; } g_mt.old = 0; } if (s >= 2) g_mt.saw = 1;   // the game keeps one more request and takes it when the first is through
        if (g_mt.saw && (s >= 6 || !s)) { MtArrived(); return; }
        if (!g_mt.saw) { const int still = AiStop() == 0 ? 1 : 0; if (!g_mt.idle || !still) g_mt.idle = now; if (now - g_mt.idle > 4000 || now - g_mt.t > 60000) { if (s == 1) g_mt_stop(*(uint64_t*)g_mt_seq); g_mt.st = MT_IDLE; MtSay(1, "The game did not let you travel: nothing done"); } }
        else if (now - g_mt.t > 180000) g_mt.st = MT_IDLE; return; }
    const int k = g_mt_key && (GetAsyncKeyState(g_mt_key) & 0x8000) != 0, hit = k && !down; down = k; if (!hit && !want) return;
    if (hit && !want) { DWORD pid = 0; const HWND h = GetForegroundWindow(); if (!h || !GetWindowThreadProcessId(h, &pid) || pid != GetCurrentProcessId()) return; Log("BOSS TRAVEL: the key was pressed"); }
    const uint64_t w = want ? 0 : FmMap(); if (!want && !w) { MtSay(1, "Open the game's map first, or use F10 > Enemy Encounters > Advanced > Travel to a boss"); return; } const char* no = MtNo(MtMayNow()); if (no) { MtSay(1, "No travel: %s", no); return; }
    if (want) { if (want > 0 && want <= FM_N) MtTo((int)want - 1); } else MtCursor(w); }
#endif
