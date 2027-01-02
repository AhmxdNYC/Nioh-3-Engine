// field_boss.h - [Spawns] NewFieldBosses: 25 more bosses in the open field (user 2026-12-28). NewMissionBosses: 23 more in main missions (user 2026-12-29; only where the game has next to nobody: two enemies at most within 30 m, none within 12). Most stand alone; only the weak ones have two or three regular enemies with them (user 2026-12-29: Onryoki, Gozuki, Mezuki, Joro-gumo, Nue; and Kamaitachi, Fabricated Warrior). Both on as shipped; 0 = none.
// Static: place, facing, boss and adds are the same for everybody, every time (field_boss_gen.h, from tools/field_bosses.tsv). Only the DLCs of the account choose between the boss and his stand-in. Nothing is rolled, so none
// of this goes through the queue of elite.h: the summon service is asked directly, under a name of its own (FB_TAG). That also keeps them out of the memory of spawns, the world codes and the HP rules of added enemies.
// His AI, HP and Ki are his own; on the Journeys with a curse he has it (boss_curse.h). No fog, no boss mode, no kill record: nothing is written to the save.
// He comes when you are within FB_IN of his place, unseen (not nearer than FbMin), and only onto ground the game has. He goes when you are FB_OUT away, when he has been led FB_LEASH from his place or has got below it, or
// when he is hurt and you have left him: the next time you come he stands at his place with full HP. So nobody can be stuck for good, also without arena walls (Nue, Tsuchigumo).
// Who has wandered off without having seen you and stands against something (user 2026-12-31: Yatsu-no-Kami at a fence, 10 m from his place, for a minute and a half) is put back on his place after FB_STUCK_MS (FbStuck).
// Beaten = he stays away until the game is closed; with "Field bosses return" (field_return.h) until the next rest or load. Adds you have killed stay dead until the next rest or load.
// In a mission (tools/mission_bosses.tsv): only in that one, by its number. The bosses of the mission come first: he does not come and he goes while you are within FB_ARENA of the place of one of them, while any other boss has
// a health bar, when you die and when the mission is over; his leash is shorter where they are near. He has no placement of the game, so no gate, count or objective waits for him. Beaten = away until the mission is started again,
// with "Field bosses return" until the next rest or load.
// Who falls off a cliff in the middle of a jump and dies of it was not beaten by you: he comes again at his place (user 2026-12-30: Tatarimokke dived off a bridge).
// A swapped boss may have company too (kFbWith: Nue on the bridge in Heian since 2027-01-01 with none of ours, the two of the place itself are his: kBsMate; nobody else of ours near him: boss_limit.h): they come while he stands there alive, his placement knows nothing of them, and his death and his return are the game's.
// The waves, ambushes and reinforcements of the overhaul keep away from these places (boss_limit.h). Part of elite.h's world (after it). Pure part: tests/ai/field_boss_test.c.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "field_boss_gen.h"
#define FB_TAG "FieldBoss"
#define FB_IN 6000.0f
#define FB_INLOW 4000.0f    // so near he is still tried after the game gave him no place farther away
#define FB_MIN 2500.0f
#define FB_NEAR 1500.0f     // nobody ever appears nearer than this by himself
#define FB_OUT 12000.0f
#define FB_STUCK 500.0f     // so far from his place, unhurt, unaware, and not a step for FB_STUCK_MS: he is stuck
#define FB_STUCK_MS 15000u
#define FB_BACK 800.0f      // not while you stand on his place
#define FB_ARENA 4000.0f    // so near the place of a boss of the mission nobody of ours stands about
#define FB_LOST 6000.0f     // so far from you a fight is over
#define FB_DEEP 2000.0f
#define FB_TRIES 5
#define FB_FALL 500.0f      // so far down in one go, and below his place, is a fall
#define FB_FELL 5000u       // dead so soon after it: that killed him
enum { FB_AWAY, FB_COMES, FB_STANDS };
enum { FB_KEEP, FB_GO_LEFT, FB_GO_LEASH, FB_GO_LOST, FB_GO_ARENA };
static const char* const kFbGo[] = {"", "you are far away", "he was too far from his place", "you left the fight", "a boss of the mission is near"};
// who stands there: the first one whose DLC is owned and whom the game knows. has[]: 1 yes, 0 no, -1 cannot tell yet. Returns 0..2, -1 = nobody, -2 = ask again
static int FbPick(const FbRow* r, uint32_t owned, const int has[3]) {
    for (int i = 0; i < 3 && r->who[i].chr; ++i) { if (r->who[i].dlc && !(owned & r->who[i].dlc)) continue; if (has[i] < 0) return -2; if (has[i]) return i; }
    return -1; }
static float FbD(const float* a, const float* b) { const float x = a[0] - b[0], z = a[2] - b[2]; return sqrtf(x * x + z * z); }
static float FbReach(int fails) { const float r = FB_IN - 500.0f * (float)fails; return r < FB_INLOW ? FB_INLOW : r; }   // some bodies get no place in the world that far away
static int FbKeep(const FbRow* r, const float* p) { for (int i = 0; i < r->nkeep; ++i) if (FbD(r->keep[i], p) < FB_ARENA) return 1; return 0; }
// some places are so near to a shrine that you start inside FB_MIN: he would not come before you had walked away once. There he may come a little nearer
static float FbMin(const FbRow* r) { const float d = (float)r->m * 100.0f - 400.0f; return d < FB_NEAR ? FB_NEAR : d < FB_MIN ? d : FB_MIN; }
static int FbComes(const FbRow* r, const float* pp, int fails, int called) { const float d = FbD(r->at[0], pp); return !FbKeep(r, pp) && fails < FB_TRIES && d <= FbReach(fails) && (called || d >= FbMin(r)); }   // called: the testing teleport has just put you beside his place (map_travel.h), or he is put back there
// does he have to go? soon = only after FB_LINGER of it. b = where he is, hurt = his HP are not full
static int FbLeaves(const FbRow* r, const float* pp, const float* b, int hurt) {
    if (FbD(r->at[0], pp) > FB_OUT) return FB_GO_LEFT;
    if (FbKeep(r, pp)) return FB_GO_ARENA;
    if (FbD(r->at[0], b) > r->leash || r->at[0][1] - b[1] > FB_DEEP) return FB_GO_LEASH;
    if (FbD(b, pp) > FB_LOST && (hurt || FbD(r->at[0], b) > 1500.0f)) return FB_GO_LOST;
    return FB_KEEP; }
// y = his height now, top = where the way down began, py = his height a tick (250 ms) ago; 1 = he falls. A slope or stairs: less than 1.5 m a tick
static int FbFalls(const FbRow* r, float y, float* top, float* py) { if (y > *top || y > *py - 150.0f) *top = y; *py = y; return *top - y > FB_FALL && r->at[0][1] - y > FB_FALL; }
// ref = where he was when the clock t0 was set. 1 = stuck: put him back
static int FbStuck(const FbRow* r, const float* pp, const float* b, int aware, int hurt, float* ref, uint64_t* t0, uint64_t now) {
    if (aware != 0 || hurt || FbD(r->at[0], b) <= FB_STUCK) { *t0 = 0; return 0; }
    if (!*t0 || FbD(ref, b) > 50.0f) { *t0 = now; memcpy(ref, b, 12); return 0; }
    return now - *t0 >= FB_STUCK_MS && FbD(r->at[0], pp) >= FB_BACK; }
static uint32_t FbLinger(int why) { return why == FB_GO_LOST ? 8000u : why == FB_GO_ARENA ? 500u : 3000u; }
#define FB_SEEN 3000.0f     // so near you must see him
#define FB_STILL_MS 10000u  // after so long beside you one line says what he does (2026-12-29: Yamahime stood at her place with full HP and nobody saw her), then one every FB_STILL_MORE while he does not fight
#define FB_STILL_MORE 30000u
#define FB_STILL_N 4
// ms = how long he has stood with you within FB_SEEN, said = lines written for him: another one now?
static int FbTell(uint32_t ms, int said, int fights) { return said < FB_STILL_N && ms >= FB_STILL_MS + (uint32_t)said * FB_STILL_MORE && (!said || !fights); }
#ifndef RX_PURE_ONLY
typedef struct { uint8_t st, who, n, beaten, fails, dead, why, told, said, cu; int id[4]; uint32_t h[4]; uint64_t a[4]; ULONGLONG t, tw, tn, tf; float top, py; uint64_t ts, tb; float ref[3]; } FbState;   // dead: bit k = add k was killed; tw: since when why is true, tn: since when you are beside him, tf: when he last fell, ts/ref: since when he has not moved, off his place; tb: when he was taken up to be put back
#define FB_CALL_MS 30000u
static int g_fb_call = -1; static ULONGLONG g_fb_call_t; static int FbCalled(int i, ULONGLONG now) { return g_fb_call == i && now - g_fb_call_t < FB_CALL_MS; }   // a row of the list of map_travel.h: FB_ALL.. = the swapped ones
static int g_fb_co = 1;   // [Spawns] NewBossCompany: 1 = with the company of the table (FbWho.n), 0 = every new boss comes alone
static int g_fb_on, g_mb_on, g_fb_live, g_fb_bad; static FbState g_fb[FB_ALL]; static const char* FbK(int i) { return i < FB_N ? "FIELD" : "MISSION"; }
static uint32_t FbOwned(void) { return (N3OwnsDlcBit(8) == 1 ? 1u : 0u) | (N3OwnsDlcBit(9) == 1 ? 2u : 0u); }
static int FbWhoOf(const FbRow* r) { int has[3]; for (int i = 0; i < 3; ++i) has[i] = r->who[i].chr ? g_bs_has(r->who[i].chr) : 0; return FbPick(r, FbOwned(), has); }
static int FbNow(int i, int w) { return FbHere(FbR(i), w, g_ps_known && !ElNoAddMode(), (uint32_t)g_ps_place, g_fb_on, g_mb_on); }   // no scroll, no Battlefield of Carnage
static int FbSoon(int i, ULONGLONG now) { return FbCalled(i, now) || (g_fb[i].tb && now - g_fb[i].tb < FB_CALL_MS); }
static int FbMay(void) { return (g_fb_on || g_mb_on || g_bs_on) && g_am_state && !g_on.on && !AiSession(); }
static void FbTakeAway(int i, const char* why) {   // his group goes, he may come again
    const N3SummonApi* s = AiSummon(); FbState* f = &g_fb[i]; if (f->st == FB_AWAY) return;
    const int n = s ? s->enemy_group_remove(FB_TAG, (uint32_t)i + 1) : 0; Log("%s BOSS %d %s: taken away (%s), %d of them", FbK(i), FbR(i)->no, FbR(i)->who[f->who].name, why, n);
    f->st = FB_AWAY; f->t = GetTickCount64(); f->tw = 0; f->tn = 0; f->tf = 0; f->top = f->py = 0; f->said = 0; f->why = 0; f->cu = 0; f->ts = f->tb = 0; memset(f->id, 0, sizeof f->id); memset(f->h, 0, sizeof f->h); memset(f->a, 0, sizeof f->a); }
static void FbAllAway(const char* why) { for (int i = 0; i < FB_ALL; ++i) FbTakeAway(i, why); }
static void FbDealt(int back) {   // a rest or a load: everybody is new; the beaten ones only when they may come back
    for (int i = 0; i < FB_ALL; ++i) { FbState* f = &g_fb[i]; const int b = f->beaten && !back; memset(f, 0, sizeof *f); f->beaten = (uint8_t)b; f->t = GetTickCount64(); } }
static int FbGround(const float* at, float* y) { if (!g_sc_on || !g_sc_fn) { *y = at[1]; return 1; } for (int k = 0; k < 3; ++k) { static const float off[3] = {0, 200.0f, -200.0f}; if (ScGround(ScGameRay, at[0], at[1] + off[k], at[2], y)) return 1; } return 0; }
static void FbCall(int i, int who, const float* pp) {
    const N3SummonApi* s = AiSummon(); const FbRow* r = FbR(i); const FbWho* w = &r->who[who]; FbState* f = &g_fb[i]; N3EnemyReq q[4]; int slot[4], ids[4] = {0}, n = 0; float y; char co[64] = "alone"; if (!s) return;
    if (!FbGround(r->at[0], &y)) { if (f->told < 2 && FbD(r->at[0], pp) < FB_INLOW) { f->told = 2; Log("%s BOSS %d %s: the game has no level ground at %.0f %.0f %.0f: he does not come", FbK(i), r->no, w->name, r->at[0][0], r->at[0][1], r->at[0][2]); } return; }
    memset(q, 0, sizeof q);
    for (int k = 0; k <= (g_fb_co ? w->n : 0) && k < 4; ++k) { float yk = y; if (k && ((f->dead >> k & 1) || BlHas(w->add) || DlcShut(w->add) || !FbGround(r->at[k], &yk))) continue;
        N3EnemyReq* e = &q[n]; e->size = sizeof *e; e->chr = k ? w->add : w->chr; e->flags = N3_EF_FLOOR; e->group = (uint32_t)i + 1; e->pos[0] = r->at[k][0]; e->pos[1] = yk + 5.0f; e->pos[2] = r->at[k][2]; e->yaw = r->yaw; snprintf(e->owner, sizeof e->owner, "%s", FB_TAG); slot[n++] = k; }
    if (s->enemy_queue(q, n, ids) != n) { static ULONGLONG t; const ULONGLONG now = GetTickCount64(); if (now - t > 10000) { char why[120] = ""; t = now; s->last_why(why, sizeof why); Log("%s BOSS %d refused: %s", FbK(i), r->no, why); } f->t = GetTickCount64(); return; }
    memset(f->id, 0, sizeof f->id); memset(f->h, 0, sizeof f->h); for (int k = 0; k < n; ++k) f->id[slot[k]] = ids[k];
    f->st = FB_COMES; f->who = (uint8_t)who; f->t = GetTickCount64(); f->tw = 0; if (n > 1) snprintf(co, sizeof co, "with %d %s", n - 1, w->aname); Log("%s BOSS %d (%s, %d m %s of %s): %s %s, you are %.0f m away", FbK(i), r->no, r->where, r->m, r->dir, r->shrine, w->name, co, FbD(r->at[0], pp) / 100.0f); }
static float FbSeen(uint64_t a) { uint64_t m = 0; float v = -1; return Rd64(a + 0x20, &m) && m && RxRdF(m + 0x270, &v) ? v : -1; }   // how visible his body is, 0..1 (as TeAlpha), -1 = not read
static void FbStill(int i, const float* pp, const float* b, uint64_t a, uint64_t c, uint64_t m, ULONGLONG now) {   // only looks and writes a line
    FbState* f = &g_fb[i]; const float d = FbD(b, pp); if (d > FB_SEEN) { f->tn = 0; return; } if (!f->tn) f->tn = now;
    const int aware = RxAwareRead(a), fights = aware == 1 && (c < m || FbD(FbR(i)->at[0], b) > 300.0f); if (!FbTell((uint32_t)(now - f->tn), f->said, fights)) return; ++f->said; const uint64_t ct = RxCtrl(a);
    Log("%s BOSS %d %s %s: act 0x%X, visible %.2f, aware %d, HP %llu of %llu, at %.0f %.0f %.0f, %.0f m from his place, %.0f m from you, you are %.1f m %s", FbK(i), FbR(i)->no, FbR(i)->who[f->who].name, fights ? "fights" : "STANDS and does not fight",
        ct ? ActIdOf(ct) : 0xFFFFFFFFu, FbSeen(a), aware, (unsigned long long)c, (unsigned long long)m, b[0], b[1], b[2], FbD(FbR(i)->at[0], b) / 100.0f, d / 100.0f, fabsf(pp[1] - b[1]) / 100.0f, pp[1] < b[1] ? "lower" : "higher"); }
static void FbLook(int i, const float* pp, ULONGLONG now) {   // somebody of his is here or on the way
    const N3SummonApi* s = AiSummon(); FbState* f = &g_fb[i]; const FbRow* r = FbR(i); if (!s) return;
    for (int k = 0; k < 4; ++k) { if (!f->id[k]) continue; N3EnemyInfo in; memset(&in, 0, sizeof in); in.size = sizeof in; const int ok = s->enemy_info(f->id[k], &in);
        if (ok && in.handle && !f->h[k]) { f->h[k] = in.handle; DaForget(in.handle); AdNoteOurs(in.handle); if (!k) DaRegBoss(in.handle); }   // ours: no camp counts him; a boss: the rules for groups leave him alone
        if (ok) f->a[k] = in.actor; if (ok && in.state == N3_BS_LOADING) continue;
        if (ok && in.state == N3_BS_DEAD) { if (!k && f->tf && now - f->tf < FB_FELL) { Log("%s BOSS %d %s fell to his death at height %.0f, his place is at %.0f: not beaten, he comes again", FbK(i), r->no, r->who[f->who].name, f->py, r->at[0][1]); FbTakeAway(i, "he fell"); return; } f->id[k] = 0; if (k) f->dead |= (uint8_t)(1u << k); else { f->beaten = 1; Log("%s BOSS %d %s is beaten%s", FbK(i), r->no, r->who[f->who].name, g_fr_latch ? ": back after the next rest or load" : i < FB_N ? ": gone until the game is started anew" : ": gone until the mission is started again"); } continue; }
        if (!ok || in.state != N3_BS_ALIVE) { f->id[k] = 0; if (k) continue; if (f->beaten) continue; ++f->fails; Log("%s BOSS %d %s did not stay (state %d, reason %d), try %d", FbK(i), r->no, r->who[f->who].name, ok ? in.state : -1, in.why, f->fails); FbTakeAway(i, "his place is tried again"); return; }
        if (k) continue; f->st = FB_STANDS; uint64_t c = 0, m = 0; float b[3]; if (!in.actor || !RxRdF(in.actor + 0x110, &b[0]) || !RxRdF(in.actor + 0x114, &b[1]) || !RxRdF(in.actor + 0x118, &b[2]) || !ActorHp(in.actor, &c, &m) || !m) continue;
        if (FbFalls(r, b[1], &f->top, &f->py)) f->tf = now;
        BcSee(&f->cu, in.actor, FbK(i), r->no, r->who[f->who].name);
        FbStill(i, pp, b, in.actor, c, m, now);
        if (FbStuck(r, pp, b, RxAwareRead(in.actor), c < m, f->ref, &f->ts, now)) { Log("%s BOSS %d %s is stuck at %.0f %.0f %.0f, %.0f m from his place", FbK(i), r->no, r->who[f->who].name, b[0], b[1], b[2], FbD(r->at[0], b) / 100.0f); FbTakeAway(i, "he is put back on his place"); f->tb = now; return; }
        const int why = FbLeaves(r, pp, b, c < m); if (why != f->why) { f->why = (uint8_t)why; f->tw = now; } if (why && now - f->tw >= FbLinger(why)) { if (why == FB_GO_LEASH) Log("%s BOSS %d: he is at %.0f %.0f %.0f, %.0f m from his place", FbK(i), r->no, b[0], b[1], b[2], FbD(r->at[0], b) / 100.0f); FbTakeAway(i, kFbGo[why]); return; } }
    if (f->beaten && f->st != FB_AWAY && FbD(r->at[0], pp) > FB_OUT) FbTakeAway(i, kFbGo[FB_GO_LEFT]); }   // what is left of his company
static struct { uint8_t st, dead; int id[4]; uint32_t h[4]; ULONGLONG t; } g_fw[FB_NWITH];   // the company of the swapped ones
#define FW_GROUP(i) ((uint32_t)(FB_ALL + 1 + (i)))
static int FwCalled(int i, ULONGLONG now) { const int s = g_fb_call - FB_ALL; return s >= 0 && s < FB_NSWAP && kFbSwap[s].pid == kFbWith[i].pid && FbCalled(g_fb_call, now); }
static void FwAway(int i, const char* why) { const N3SummonApi* s = AiSummon(); if (!g_fw[i].st) return; const int n = s ? s->enemy_group_remove(FB_TAG, FW_GROUP(i)) : 0; Log("FIELD BOSS company of %s: taken away (%s), %d of them", kFbWith[i].r.who[0].name, why, n);
    g_fw[i].st = 0; g_fw[i].t = GetTickCount64(); memset(g_fw[i].id, 0, sizeof g_fw[i].id); memset(g_fw[i].h, 0, sizeof g_fw[i].h); }
static void FwAllAway(const char* why) { for (int i = 0; i < FB_NWITH; ++i) FwAway(i, why); }
static void FwTick(const float* pp, int w, ULONGLONG now) {   // killed ones stay dead until the next rest or load
    const N3SummonApi* s = AiSummon(); if (!s) return;
    for (int i = 0; i < FB_NWITH; ++i) { const FbRow* r = &kFbWith[i].r; const FbWho* c = &r->who[0]; const float d = FbD(r->at[0], pp); const int here = FbHere(r, w, g_ps_known && !ElNoAddMode(), (uint32_t)g_ps_place, g_bs_on, 0);
        if (g_fw[i].st) { if (!here || d > FB_OUT) { FwAway(i, here ? kFbGo[FB_GO_LEFT] : "another map, a mission or a scroll, or the row is off"); continue; }
            for (int k = 1; k < 4; ++k) { if (!g_fw[i].id[k]) continue; N3EnemyInfo in; memset(&in, 0, sizeof in); in.size = sizeof in; const int ok = s->enemy_info(g_fw[i].id[k], &in);
                if (ok && in.handle && !g_fw[i].h[k]) { g_fw[i].h[k] = in.handle; DaForget(in.handle); AdNoteOurs(in.handle); }
                if (ok && in.state == N3_BS_DEAD) g_fw[i].dead |= (uint8_t)(1u << k); if (!ok || (in.state != N3_BS_ALIVE && in.state != N3_BS_LOADING)) g_fw[i].id[k] = 0; } continue; }
        if (!c->n || !g_fb_co || !here || now - g_fw[i].t < 5000 || d > FB_IN || (d < FB_MIN && !FwCalled(i, now)) || !BsMan(kFbWith[i].pid, c->chr) || BlHas(c->add) || DlcShut(c->add)) continue;
        N3EnemyReq q[4]; int slot[4], ids[4] = {0}, n = 0; memset(q, 0, sizeof q); g_fw[i].t = now;
        for (int k = 1; k <= c->n && k < 4; ++k) { float y; if ((g_fw[i].dead >> k & 1) || !FbGround(r->at[k], &y)) continue;
            N3EnemyReq* e = &q[n]; e->size = sizeof *e; e->chr = c->add; e->flags = N3_EF_FLOOR; e->group = FW_GROUP(i); e->pos[0] = r->at[k][0]; e->pos[1] = y + 5.0f; e->pos[2] = r->at[k][2]; e->yaw = r->yaw; snprintf(e->owner, sizeof e->owner, "%s", FB_TAG); slot[n++] = k; }
        if (!n || s->enemy_queue(q, n, ids) != n) continue; for (int k = 0; k < n; ++k) g_fw[i].id[slot[k]] = ids[k]; g_fw[i].st = 1; Log("FIELD BOSS company of %s (%s, %d m %s of %s): %d %s, you are %.0f m away", c->name, r->where, r->m, r->dir, r->shrine, n, c->aname, d / 100.0f); } }
static int FbRival(void) {   // another boss has a health bar: the fight of the mission is on
    for (int k = 0; k < g_rx_nbar; ++k) { int ours = !g_rx_bar[k]; for (int i = 0; i < FB_ALL && !ours; ++i) for (int j = 0; j < 4; ++j) ours |= g_fb[i].st != FB_AWAY && g_fb[i].a[j] == g_rx_bar[k]; if (!ours) return 1; } return 0; }
static __attribute__((noinline)) void FbTick(void) {   // after FrTick: it has just decided whether the beaten ones come back
    static int rest, load, was; static uint32_t mission; static ULONGLONG t, fell; const ULONGLONG now = GetTickCount64(); const int ld = AiLoading(), kneel = RestNew(&rest); if (g_fb_bad) return;
    if (kneel || (ld && !load)) { if (was) { const N3SummonApi* s = AiSummon(); if (s) s->enemy_group_remove(FB_TAG, 0); } FbDealt(g_fr_latch); memset(g_fw, 0, sizeof g_fw); } load = ld;
    g_fb_live = FbMay(); if (!g_fb_live) { if (was) { was = 0; FbAllAway("the row or the overhaul is off, a mode is on, or somebody plays with you"); FwAllAway("the overhaul or the rows are off, a mode is on, or somebody plays with you"); } return; }
    if (ld || now - t < 250) return; t = now; float pp[4]; const int w = CurWorld(); if (w <= 0 || !PlayerPos(pp)) return; was = 1;
    if (g_ps_known && (uint32_t)g_ps_place != mission) { mission = (uint32_t)g_ps_place; for (int i = FB_N; i < FB_ALL; ++i) { FbTakeAway(i, "another mission, or it is over"); memset(&g_fb[i], 0, sizeof g_fb[i]); g_fb[i].t = now; } }
    int busy = 0, no = 0; if (mission) { uint64_t c = 0, m = 0; const uint64_t me = PlayerChar(); if (me && ActorHp(me, &c, &m) && m && (int64_t)c <= 0) { if (!fell) fell = now; } else fell = 0; no = fell && now - fell >= 2000 ? 1 : FbRival() ? 2 : 0; }
    for (int i = 0; i < FB_ALL; ++i) if (g_fb[i].st != FB_AWAY) { if (!FbNow(i, w)) FbTakeAway(i, "another map, a mission or a scroll, or his row is off"); else if (i >= FB_N && no) FbTakeAway(i, no == 1 ? "you died" : "a boss of the mission fights"); }
    if (MrHold(now)) return; FwTick(pp, w, now);
    for (int i = 0; i < FB_ALL; ++i) { if (g_fb[i].st == FB_AWAY) continue; FbLook(i, pp, now); busy |= g_fb[i].st == FB_COMES; }
    static uint8_t ord[FB_ALL]; static float od[FB_ALL]; for (int i = 0; i < FB_ALL; ++i) { const float d = FbD(FbR(i)->at[0], pp); int k = i; while (k > 0 && od[k - 1] > d) { od[k] = od[k - 1]; ord[k] = ord[k - 1]; --k; } od[k] = d; ord[k] = (uint8_t)i; }   // the nearest first
    for (int i_ = 0; i_ < FB_ALL && !busy; ++i_) { const int i = ord[i_]; FbState* f = &g_fb[i]; const FbRow* r = FbR(i); if (!FbNow(i, w) || (i >= FB_N && (no || fell)) || f->st != FB_AWAY || f->beaten || (now - f->t < 5000 && !FbCalled(i, now)) || !FbComes(r, pp, f->fails, FbSoon(i, now) && (FbCalled(i, now) || FbD(r->at[0], pp) >= FB_BACK))) continue;
        const int who = FbWhoOf(r); if (who < 0) { if (who == -1 && !f->told) { f->told = 1; Log("%s BOSS %d: none of his characters is in this game", FbK(i), r->no); } continue; } FbCall(i, who, pp); busy = 1; } }
#endif
