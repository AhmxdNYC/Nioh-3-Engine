// empty_ground.h - [Spawns] EmptyGround: a few small groups of regular enemies on ground of the open field where nobody stands (user 2026-12-29: "increasing more regular enemies in blank areas", "leave the current areas alone if
// they already have enemies"). No bosses. Static: places and enemies are the same for everybody (empty_ground_gen.h, from tools/empty_ground.tsv); base game enemies only, so no DLC is needed.
// 2027-01-01 (user: "bakumatsu empty .. same density as warring states", "a lot of bakumatsu is definitely just empty"): 25 more groups of three in Bakumatsu, humans too, where the walk map has ground (reached on foot from a shrine)
// and nobody of the game stands within EG_BLANK2, in any Journey. These are not kept away from the places of ambushes: no ambush is chosen or begins within 35 m of a group (ambush.h AbEg). The first six keep the old distances.
// Blank = no enemy, boss or NPC of the game within EG_BLANK of the middle, in any Journey or state of the place, none of our bosses within 60 m, and no place of an ambush (ambush.h) within EG_AMBUSH. EG_BLANK is 40 m: most enemies see
// 15 m at the best, so a fight here wakes nobody there; 60 m until 2026-12-29 left out 94 % of the ground. tests/ai/empty_ground_test.c holds the table to it. While you play it is asked once more: does any living enemy stand within
// EG_CLEAR of the place, whoever brought him there, nobody comes.
// Ambushes come first (user 2026-12-29: "not areas with ambushes of course"). One can also catch you up to 120 m from its place, so it takes no notice of these enemies (EgHidden, g_ab_ignore) until one of them has noticed you.
// Their AI, HP and Ki are their own; nothing is written to the save, and they have no placement of the game: no base, quest or count waits for them. They come when you are within EG_IN, not nearer than EG_MIN; they go when you are
// EG_OUT away, or when one was led EG_LEASH from his place and you have left him. Killed = dead until the next rest or load, like the others. Not in co-op, missions, scrolls. After field_boss.h. Pure part: tests/ai/empty_ground_test.c.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "empty_ground_gen.h"
#define EG_TAG "EmptyGround"
#define EG_BLANK 4000.0f
#define EG_BLANK2 3500.0f
#define EG_OLD 6   // the rows of 2026-12-29
#define EG_AMBUSH 8000.0f
#define EG_CLEAR 3500.0f
#define EG_IN 8000.0f
#define EG_MIN 4000.0f
#define EG_OUT 13000.0f
#define EG_LEASH 4000.0f
#define EG_LOST 4000.0f
#define EG_LOST_MS 8000u
#define EG_TRIES 3
enum { EG_AWAY, EG_HERE };
static float EgD(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return sqrtf(x * x + z * z); }
static int EgCounts(const EgRow* r, int on, int map, int known, uint32_t mission) { return on && known && !mission && r->map == map; }
static int EgComes(const EgRow* r, const float* pp, int dead, int fails) { const float d = EgD(r->mid, pp); return dead != (1 << r->n) - 1 && fails < EG_TRIES && d <= EG_IN && d >= EG_MIN; }
static int EgLost(const EgRow* r, const float* pp, const float* b) { return EgD(r->mid, b) > EG_LEASH && EgD(b, pp) > EG_LOST; }   // led away, and you have left him
#ifndef RX_PURE_ONLY
typedef struct { uint8_t st, dead, fails, told; int id[EG_MAX]; uint32_t h[EG_MAX]; uint64_t a[EG_MAX]; ULONGLONG t, tl; } EgState;   // dead: bit per enemy; tl: since when one is lost
static int g_eg_on, g_eg_bad; static EgState g_eg[EG_N];
static int EgHidden(uint64_t actor) { for (int i = 0; i < EG_N; ++i) if (g_eg[i].st == EG_HERE) for (int k = 0; k < EG_MAX; ++k) if (g_eg[i].a[k] == actor) return RxAwareRead(actor) != 1; return 0; }   // one of ours who has not noticed you: for an ambush he is not there
static void EgAway(int i, const char* why) {
    const N3SummonApi* s = AiSummon(); EgState* f = &g_eg[i]; if (f->st == EG_AWAY) return; const int n = s ? s->enemy_group_remove(EG_TAG, (uint32_t)i + 1) : 0; Log("EMPTY GROUND %d: taken away (%s), %d of them", kEg[i].no, why, n);
    f->st = EG_AWAY; f->t = GetTickCount64(); f->tl = 0; memset(f->id, 0, sizeof f->id); memset(f->h, 0, sizeof f->h); memset(f->a, 0, sizeof f->a); }
static int EgBusy(const float* at) {   // a living enemy who is not one of ours from here: the ground is not empty now. Asked only while nobody of this group is there
    uint64_t l[RX_LIST_GUARD]; const uint64_t me = PlayerChar(); const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float p[3]; int ok = RxAliveEnemy(l[i], me) != 0; for (int j = 0; j < 3 && ok; ++j) ok = RxRdF(l[i] + 0x110 + 4 * j, &p[j]); if (!ok || EgD(at, p) > EG_CLEAR) continue; const int tm = ActorTeam(l[i]); if (tm != ActorTeam(me) && tm != 2) return 1; }
    return 0; }
static void EgCall(int i, const float* pp) {
    const N3SummonApi* s = AiSummon(); const EgRow* r = &kEg[i]; EgState* f = &g_eg[i]; N3EnemyReq q[EG_MAX]; int slot[EG_MAX], ids[EG_MAX] = {0}, n = 0; if (!s) return; f->t = GetTickCount64();
    if (EgBusy(r->mid)) { if (!(f->told & 1)) { f->told |= 1; Log("EMPTY GROUND %d: somebody stands there already: nobody comes", r->no); } return; }
    memset(q, 0, sizeof q);
    for (int k = 0; k < r->n; ++k) { float y, w[3]; if ((f->dead >> k & 1) || BlHas(r->chr[k]) || !FbGround(r->at[k], &y)) continue; w[0] = r->at[k][0]; w[1] = y; w[2] = r->at[k][2]; if (AsWet(w)) continue;
        N3EnemyReq* e = &q[n]; e->size = sizeof *e; e->chr = r->chr[k]; e->flags = N3_EF_FLOOR; e->group = (uint32_t)i + 1; e->pos[0] = w[0]; e->pos[1] = y + 5.0f; e->pos[2] = w[2]; e->yaw = r->yaw; snprintf(e->owner, sizeof e->owner, "%s", EG_TAG); slot[n++] = k; }
    if (!n) { if (!(f->told & 2) && EgD(r->mid, pp) < 5000.0f) { f->told |= 2; Log("EMPTY GROUND %d: no level, dry ground at %.0f %.0f %.0f, or the blacklist: nobody comes", r->no, r->mid[0], r->mid[1], r->mid[2]); } return; }
    if (s->enemy_queue(q, n, ids) != n) { static ULONGLONG t; if (f->t - t > 10000) { char why[120] = ""; t = f->t; s->last_why(why, sizeof why); Log("EMPTY GROUND %d refused: %s", r->no, why); } return; }
    memset(f->id, 0, sizeof f->id); memset(f->h, 0, sizeof f->h); memset(f->a, 0, sizeof f->a); for (int k = 0; k < n; ++k) f->id[slot[k]] = ids[k]; f->st = EG_HERE; f->tl = 0;
    Log("EMPTY GROUND %d (%s, %d m %s of %s): %d enemies, first %s, you are %.0f m away", r->no, r->where, r->m, r->dir, r->shrine, n, r->name[slot[0]], EgD(r->mid, pp) / 100.0f); }
static void EgLook(int i, const float* pp, ULONGLONG now) {
    const N3SummonApi* s = AiSummon(); EgState* f = &g_eg[i]; const EgRow* r = &kEg[i]; int left = 0, lost = 0; if (!s) return;
    for (int k = 0; k < r->n; ++k) { f->a[k] = 0; if (!f->id[k]) continue; N3EnemyInfo in; memset(&in, 0, sizeof in); in.size = sizeof in; const int ok = s->enemy_info(f->id[k], &in);
        if (ok && in.handle && !f->h[k]) { f->h[k] = in.handle; DaForget(in.handle); AdNoteOurs(in.handle); }   // ours: no group of the overhaul counts him
        if (ok && in.state == N3_BS_LOADING) { ++left; continue; } if (ok && in.state == N3_BS_DEAD) { f->id[k] = 0; f->dead |= (uint8_t)(1u << k); continue; }
        if (!ok || in.state != N3_BS_ALIVE) { f->id[k] = 0; ++f->fails; Log("EMPTY GROUND %d %s did not stay (state %d, reason %d), try %d", r->no, r->name[k], ok ? in.state : -1, in.why, f->fails); continue; }
        ++left; f->a[k] = in.actor; float b[3]; if (in.actor && RxRdF(in.actor + 0x110, &b[0]) && RxRdF(in.actor + 0x114, &b[1]) && RxRdF(in.actor + 0x118, &b[2])) lost |= EgLost(r, pp, b); }
    if (!lost) f->tl = 0; else if (!f->tl) f->tl = now;
    if (EgD(r->mid, pp) > EG_OUT) EgAway(i, "you are far away"); else if (f->tl && now - f->tl >= EG_LOST_MS) EgAway(i, "one was too far from his place and you had left him"); else if (!left) { f->st = EG_AWAY; f->t = now; } }
static __attribute__((noinline)) void EgTick(void) {
    static int rest, load, was; static ULONGLONG t; const ULONGLONG now = GetTickCount64(); const int ld = AiLoading(), kneel = RestNew(&rest); if (g_eg_bad) return;
    if (kneel || (ld && !load)) { if (was) { const N3SummonApi* s = AiSummon(); if (s) s->enemy_group_remove(EG_TAG, 0); } memset(g_eg, 0, sizeof g_eg); for (int i = 0; i < EG_N; ++i) g_eg[i].t = now - 3000; } load = ld;   /* 2 s after the rest, like everybody else (5 until 2027-01-01) */
    if (!(g_eg_on && g_am_state && !g_on.on && !AiSession())) { if (was) { was = 0; for (int i = 0; i < EG_N; ++i) EgAway(i, "the row or the overhaul is off, a mode is on, or somebody plays with you"); } return; }
    if (ld || now - t < 250) return; t = now; float pp[4]; const int w = CurWorld(); if (w <= 0 || !PlayerPos(pp)) return; was = 1;
    int go = -1; float gd = 0;   // who comes next: the group nearest to you
    for (int i = 0; i < EG_N; ++i) { const int here = EgCounts(&kEg[i], g_eg_on, w, g_ps_known && !ElNoAddMode(), (uint32_t)g_ps_place); EgState* f = &g_eg[i];
        if (f->st == EG_HERE) { if (!here) EgAway(i, "another map, a mission or a scroll"); else if (!MrHold(now)) EgLook(i, pp, now); }
        else if (here && !MrHold(now) && now - f->t >= 5000 && EgComes(&kEg[i], pp, f->dead, f->fails)) { const float d = EgD(kEg[i].mid, pp); if (go < 0 || d < gd) { go = i; gd = d; } } }
    if (go >= 0) EgCall(go, pp); }   // one group at a time
#endif
