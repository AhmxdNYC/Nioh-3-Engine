// boss_limit.h - [Spawns] NearBossRadiusM (NearBossM, 50, until 2027-01-01) / NearBossMax / NearBossMorePct: near a boss of the game two added enemies at most, three at about one boss in three, and always the same ones (user 2026-12-28: "let's limit the adds to
// 2-3 at most if there's a boss nearby, sometimes 2 is fine"; "all these new boss adds should be static, unlike the randomized stuff in general in the open field").
// Near = within NearBossRadiusM (35 m; 50 until 2027-01-01: in Bakumatsu 37 enemies of ours were held back by it, in the whole of Warring States 27, and a tester found the land round Matsuo Taisha empty) of the place where he stands, on the same level. The place and not the man: he walks about, and the groups around him are decided before the game has built him.
// Which places: boss_places_gen.h. One counts while its placement is in the list of the map and he is not beaten; a quest boss only once he stands there. Two or three comes from the placement id.
// Who: the groups near him answer from the master world, whatever RandomSpawns, KeepFixed and the world code say (spawn_seed_game.h SdPrime0), and share his number, the nearest group first (NbShare). Each gets a place of his
// own beside his group (NbSpot) that does not depend on where you come from; until he can appear there unseen he waits. Everything that is rolled stays away: red graves, groups no table knows, ambushes (ambush.h AbForbid).
// NOT for the new bosses (user 2026-12-29 16:26: "treated as regular enemies by game logic (minus adds). So no real exclusion zones"): the places of boss_swap.h while the row is on, and field_boss.h, are nothing special here.
// The one exception: a swapped boss with company of his own (kFbWith: Nue on the bridge in Heian; user 2026-12-31: "I specifically told you only 2 adds with him"): while he is to be fought nobody else of ours comes within NearBossRadiusM of him, no ambush, no red grave.
// The groups and ambushes round the others come as everywhere; the boss himself is no member of a group, so nobody comes because of him (elite.h ElNewBoss). Until then nobody of ours came within 50 m of them.
// Counted together at the queue (NbGate) and when a spot is known (NbAtSpot): everybody the mod sent there until the next rest or load, the dead too. The waves of crucibles, scrolls and missions (crucible.h) are left alone,
// and nobody who stands there is ever taken away. Part of elite.h. Pure part: tests/ai/boss_limit_test.c.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "boss_places_gen.h"
#include "field_boss_gen.h"
#define NB_DY 2500.0f   // more than that above or below him is another floor
#define NB_LOG 128
typedef struct { uint8_t on; float a[3], b[3]; } NbOne;   // one we sent: where he was wanted, where he came out
#define NB_ALL (NB_N + FB_ALL)   // from NB_N on: the bosses of field_boss_gen.h, without a placement
static const NbRow* NbR(int row) { static NbRow x[FB_ALL]; if (row < NB_N) return &kNb[row]; const FbRow* f = FbR(row - NB_N); NbRow* n = &x[row - NB_N]; if (!n->who) { n->x = (int32_t)f->at[0][0]; n->y = (int32_t)f->at[0][1]; n->z = (int32_t)f->at[0][2]; n->where = f->where; n->who = f->who[0].name; } return n; }
static int NbFind(uint32_t pid) { int a = 0, b = NB_N - 1; while (a <= b) { const int m = (a + b) / 2; if (kNb[m].pid == pid) return m; if (kNb[m].pid < pid) a = m + 1; else b = m - 1; } return -1; }
static uint32_t NbMix(uint32_t h) { h *= 2654435761u; h ^= h >> 15; h *= 2246822519u; return h ^ h >> 13; }
static int NbCompany(uint32_t pid, uint32_t chr) { for (int i = 0; i < FB_NWITH; ++i) if (kFbWith[i].pid == pid && kFbWith[i].r.who[0].chr == chr) return 1; return 0; }   // he brings his own: nobody else
static int NbAllow(uint32_t pid, int max, int morePct) { return max + ((int)(NbMix(pid) % 100u) < morePct); }
static float NbD2(int row, float x, float z) { const float dx = x - (float)NbR(row)->x, dz = z - (float)NbR(row)->z; return dx * dx + dz * dz; }
static int NbNear(int row, const float* p, float r) { const float dy = p[1] - (float)NbR(row)->y; return r > 0 && NbD2(row, p[0], p[2]) <= r * r && dy <= NB_DY && dy >= -NB_DY; }
static int NbSent(const NbOne* l, int n, int row, float r) { int k = 0; for (int i = 0; i < n; ++i) k += l[i].on && (NbNear(row, l[i].a, r) || NbNear(row, l[i].b, r)); return k; }
// sent: all we sent since the rest; live: those of ours who stand there now (some may be from before a warp); queued: let in, not sent yet
static int NbRoom(int allow, int sent, int live, int queued) { const int r = allow - (sent > live ? sent : live) - queued; return r > 0 ? r : 0; }
static int NbFirst(float da, int a, float db, int b) { return da < db || (da == db && a < b); }   // the nearest group is served first, always in this order
static void NbTrim(int room, int* na, int* nb) { if (*na > room) *na = room; room -= *na; if (*nb > room) *nb = room; }   // ordinary ones before a human boss of ours
// the place of the k-th one of a group at (x, z): 4.5 to 7.5 m from its middle, the golden angle apart
static void NbSpot(int owner, int k, float x, float z, float* ox, float* oz) { const uint32_t h = NbMix((uint32_t)owner + 0xB055u); const float a = ((float)(h % 360u) + 137.5f * (float)k) / 57.2957795f, r = 450.0f + (float)(NbMix(h + (uint32_t)k) % 300u); *ox = x + sinf(a) * r; *oz = z + cosf(a) * r; }
#ifndef RX_PURE_ONLY
static int g_fb_on, g_mb_on;   // field_boss.h
static int g_nb_max = 2, g_nb_more = 33; static float g_nb_r = 3500.0f;
static struct { int row, allow; uint32_t chr; } g_nb[NB_ALL]; static int g_nb_n; static ULONGLONG g_nb_t;   // the bosses who count right now
static NbOne g_nb_sent[NB_LOG]; static int g_nb_w, g_nb_last = -1, g_nb_held;
static void NbLoadIni(const char* ini) { g_nb_r = 100.0f * (float)EcClamp((int)GetPrivateProfileIntA("Spawns", "NearBossRadiusM", 35, ini), 0, 150); g_nb_max = EcClamp((int)GetPrivateProfileIntA("Spawns", "NearBossMax", 2, ini), 0, 20); g_nb_more = EcClamp((int)GetPrivateProfileIntA("Spawns", "NearBossMorePct", 33, ini), 0, 100);
    if (g_nb_r > 0) Log("BOSS LIMIT: at most %d of ours within %.0f m of a boss, %d at %d%% of them, always the same ones", g_nb_max, g_nb_r / 100, g_nb_max + 1, g_nb_more); else Log("BOSS LIMIT off"); }
static void NbReset(void) { memset(g_nb_sent, 0, sizeof g_nb_sent); g_nb_w = 0; g_nb_last = -1; g_nb_n = 0; g_nb_t = 0; }   // a rest or a load
static __attribute__((noinline)) int NbThere(uint64_t w, int row, uint32_t* chr) {   // is this boss still to be fought?
    __try { if (*(volatile uint32_t*)(w + 0x20) != kNb[row].pid) return 0; *chr = *(volatile uint32_t*)(w + 0x28); if (*(volatile uint8_t*)(w + 0x11A)) return 0;   // he died since the last rest (field_return.h)
        const uint64_t man = *(volatile uint64_t*)w; if (man) { uint64_t c = 0, m = 0; return !(ActorHp(man, &c, &m) && m && (int64_t)c <= 0); }
        if (kNb[row].quest) return 0; return !(g_fr_at && ((uint8_t (*)(uint64_t))g_fr_at)(w));   // the game's own "is he beaten for good?", with our answer for those who come back
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static void NbPlaces(void) {   // once a second at most, and only when somebody asks
    const ULONGLONG now = GetTickCount64(); if (g_nb_t && now - g_nb_t < 1000) return; g_nb_t = now; g_nb_n = 0; if (g_nb_r <= 0) return;
    uint64_t cnt = 0; const uint64_t arr = BsList(&cnt); if (!arr) return;
    for (uint64_t k = 0; k < cnt && g_nb_n < NB_ALL; ++k) { uint32_t id = 0, c = 0; uint64_t w = 0; if (!RxRd32(arr + k * 16, &id)) return; const int sw = id && g_bs_on && BsFind(id) >= 0, i = id ? NbFind(id) : -1; if (i < 0 || !Rd64(arr + k * 16 + 8, &w) || !w || !NbThere(w, i, &c)) continue; const int own = sw && NbCompany(id, c); if (sw && !own) continue;
        g_nb[g_nb_n].row = i; g_nb[g_nb_n].chr = c; g_nb[g_nb_n++].allow = own ? 0 : NbAllow(id, g_nb_max, g_nb_more); } }
// the nearest boss a group at (x, z) belongs to, as a place of g_nb; -1 = none
static int NbAt(float x, float z) { NbPlaces(); int b = -1; float bd = g_nb_r * g_nb_r; for (int i = 0; i < g_nb_n; ++i) { const float d = NbD2(g_nb[i].row, x, z); if (d <= bd) { bd = d; b = i; } } return b; }
static int NbClose(const float* p) { NbPlaces(); for (int i = 0; i < g_nb_n; ++i) if (NbNear(g_nb[i].row, p, g_nb_r)) return i; return -1; }
static int NbOwner(int camp) { if (camp < 0 || camp >= GV_CAMP) return -1; float x, z; PsPos(camp, &x, &z); return NbAt(x, z); }
// what the groups nearer to the boss leave for this one, by the master world and the table of placements they are all from
static int NbShare(int owner, int tab) {
    float x, z; PsPos(owner, &x, &z); int room = 99; NbPlaces();
    for (int i = 0; i < g_nb_n; ++i) { const float d = NbD2(g_nb[i].row, x, z); if (d > g_nb_r * g_nb_r) continue; int r = g_nb[i].allow;
        for (int j = 0; j < SD_NGROUP; ++j) { const SdGroup* g = &kSdGroup[j]; if (g->tab != tab || g->owner == owner) continue; float a, b; SdPos(g->owner, &a, &b); const float e = NbD2(g_nb[i].row, a, b); if (e > g_nb_r * g_nb_r || !NbFirst(e, g->owner, d, owner)) continue;
            const SdAns* q = &g_sd_mas[j]; const int h = q->na[1] + q->nb; r -= h > q->na[0] ? h : q->na[0]; }
        if (r < room) room = r; }
    return room > 0 ? room : 0; }
static int NbMine(int camp) { return camp != GV_CAMP + 1 && camp != CR_CAMP; }   // the groups, bases, our bosses and red graves; not a running ambush (or its test), not the wave fights
static int NbLive(int row) {
    uint64_t l[RX_LIST_GUARD]; const uint64_t me = PlayerChar(); int k = 0; if (!me) return 0; const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float p[3]; uint32_t h = 0; int ok = RxRd32(l[i] + 4, &h) && h, ours = 0; for (int j = 0; j < 3 && ok; ++j) ok = RxRdF(l[i] + 0x110 + 4 * j, &p[j]); if (!ok || !NbNear(row, p, g_nb_r)) continue;
        for (int q = 0; q < g_ours_n && !ours; ++q) ours = g_ours_h[q] == h; if (!ours || !BxExtraAlive(l[i], me)) continue; const struct ElLast* o = ElLastOf(h); k += !o || o->camp != CR_CAMP; }
    return k; }
// the boss near p whose place is full, as a place of g_nb; -1 = there is room, or no boss. skip: this one of the queue does not count
static int NbFull(const float* p, int skip) {
    NbPlaces();
    for (int i = 0; i < g_nb_n; ++i) { const int row = g_nb[i].row; if (!NbNear(row, p, g_nb_r)) continue; int wait = 0;
        for (int q = 0; q < g_elq_n; ++q) wait += q != skip && g_elqa[q].bl == 1 && NbMine(g_elqa[q].camp) && NbNear(row, g_elqa[q].bp, g_nb_r);
        if (!NbRoom(g_nb[i].allow, NbSent(g_nb_sent, NB_LOG, row, g_nb_r), NbLive(row), wait)) return i; }
    return -1; }
static void NbSay(int i, int n, const char* what) {
    const NbRow* r = NbR(g_nb[i].row); const int s = BsFind(r->pid); g_nb_held += n;
    Log("BOSS LIMIT %s, placement %u (%s): %d of ours at most within %.0f m -> %d held back (%s), %d so far", r->where, r->pid, s >= 0 ? BsName(&kBs[s], g_nb[i].chr) : r->who, g_nb[i].allow, g_nb_r / 100, n, what, g_nb_held); }
// everybody new in the queue passes here once. Who is held back stays away until the next rest: his group counts as served, or it would ask again at once
static void NbGate(void) {
    int n = 0, at = -1; char who[120] = ""; int w = 0;
    for (int q = 0; q < g_elq_n; ++q) { __typeof__(g_elqa[0])* e = &g_elqa[q]; if (e->bl || !NbMine(e->camp)) continue; const int own = NbOwner(e->camp); int i = own >= 0 ? own : NbClose(e->p);
        if (i >= 0) { const int ps = e->ps - 1, same = own >= 0 && ps >= 0 && ps / 32 < g_ps_n && g_ps[ps / 32].src;   // from a code: the same every time. Everything else is rolled
            if (same) { float x, z; PsPos(e->camp, &x, &z); NbSpot(e->camp, ps % 32, x, z, &x, &z); e->p[1] = ElSnapNear(&x, &z, e->p[1], 1); e->p[0] = x; e->p[2] = z; i = NbFull(e->p, q); } }
        if (i < 0) { e->bl = 1; e->fx = own >= 0; memcpy(e->bp, e->p, 12); continue; }
        if (n && at != i) { NbSay(at, n, who); n = w = 0; } at = i; ++n; const int t = PlFind(e->chr), b = ElFindChr(e->chr); if (w < 90) w += snprintf(who + w, sizeof who - (size_t)w, "%s%s", w ? ", " : "", t >= 0 ? kPlName[kPlType[t].name] : b >= 0 ? kEl[b].name : "?");
        memmove(e, e + 1, sizeof *e * (size_t)(g_elq_n - 1 - q)); --g_elq_n; --q; }
    if (n) NbSay(at, n, who); }
// the first of the queue is about to be sent: the search for his spot may have led him to a boss. 1 = he does not go
static int NbAtSpot(void) {
    const __typeof__(g_elqa[0])* e = &g_elqa[0]; if (g_nb_r <= 0 || e->bl == 2 || !NbMine(e->camp)) return 0; const int i = e->fx ? NbFull(e->p, 0) : NbClose(e->p); if (i < 0) return 0;
    NbSay(i, 1, "his spot is too near"); memmove(&g_elqa[0], &g_elqa[1], sizeof g_elqa[0] * (size_t)(g_elq_n - 1)); --g_elq_n; return 1; }
static void NbSend(const float* bp, const float* p, int camp, int bl) {   // he went to the game
    g_nb_last = -1; if (bl == 2 || !NbMine(camp) || (NbClose(p) < 0 && NbClose(bp) < 0)) return;
    NbOne* o = &g_nb_sent[g_nb_last = g_nb_w]; g_nb_w = (g_nb_w + 1) % NB_LOG; o->on = 1; memcpy(o->a, bp, 12); memcpy(o->b, p, 12); }
static void NbRefused(void) { if (g_nb_last >= 0) g_nb_sent[g_nb_last].on = 0; g_nb_last = -1; }   // the game did not take him: his place is free again
#endif
