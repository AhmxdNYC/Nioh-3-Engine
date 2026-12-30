// crucible.h - [Spawns] CrucibleAdds: every wave of a lesser crucible, and every other wave fight of the game (battle scrolls, missions), brings somebody of ours too (user 2026-12-28 07:54: "Make sure .. that all lesser
// crucibles are also guaranteed adds on every wave"). Until then nobody ever came there: a spawn of ours must appear 30 to 50 m from you and only for a group that has not noticed you, and a crucible is smaller than that.
// A placement row of the game carries the number of its fight (+1A) and of the wave in it (+1C). Who comes with which wave stands in one table, made from the seed and the game's own tables (crucible_gen.h, spawn_seed.h
// SdWaves): nothing you do changes it. That was the fault until 2026-12-28 17:18 ("they still seem randomized .. some waves seem consistent, others randomly throw adds you seem sometimes. I would vastly prefer if they were
// static"): the choice hung on how many of ours still lived, on where the enemies had walked to in the first second, on whether all of a wave stood there within 0.9 s, and a crucible you had cleared once uses a second set of
// placements with other ids, so it had other adds from then on.
// When a wave is complete (0.9 s without another one) its two or three come beside it with the game's own wave entrance. At most CR_LIVE of ours live there; who has no room yet comes as soon as he has, never somebody else.
// Random spawns without KeepFixed: the whole fight is planned the same way, from a seed rolled for this visit (CrPlan), so it has its theme, its end and nobody all the time as well; the next visit gets another plan, or the same one
// until the game is closed with PersistSpawns (user 2026-12-29 08:42). Until then every wave was rolled on its own.
// The game's next wave comes when its own are dead; ours never hold it up. A boss with a bar of his own brings nobody. Part of elite.h. Pure part: tests/ai/crucible_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#define CR_CAMP (GV_CAMP + 2)
#define CR_LIVE 6
#define CR_SETTLE 900
#define CR_AGAIN 8000   // nobody of a fight there for so long, then its first wave: it begins anew
enum { CR_N = 24, CR_WAVE = 16 };
enum { CR_FREE, CR_COMING, CR_DONE };
typedef struct { int fight, wave, st, n, hum; uint32_t pid[CR_WAVE], key[CR_WAVE]; float x, y, z; uint64_t t, last; } CrWave;   // n, hum, key, x..z (sums): for a fight that is not in the table; t: when the last one came; last: when one of the fight was seen alive
typedef struct { CrWave w[CR_N]; uint64_t seed; } CrState;   // seed: of this visit, random spawns only. 0 = not rolled yet
static CrWave* CrFind(CrState* s, int fight, int wave) { for (int i = 0; i < CR_N; ++i) if (s->w[i].st && s->w[i].fight == fight && s->w[i].wave == wave) return &s->w[i]; return 0; }
// somebody of a wave stands there, at = where the game placed him. 1 = he is new
static int CrSee(CrState* s, int fight, int wave, uint32_t pid, uint32_t key, int human, const float at[3], uint64_t now) {
    uint64_t last = 0; for (int i = 0; i < CR_N; ++i) if (s->w[i].st && s->w[i].fight == fight && s->w[i].last > last) last = s->w[i].last;
    if (last && now - last > CR_AGAIN && wave == 1) { s->seed = 0; for (int i = 0; i < CR_N; ++i) if (s->w[i].fight == fight) s->w[i].st = CR_FREE; }
    for (int i = 0; i < CR_N; ++i) if (s->w[i].st && s->w[i].fight == fight) s->w[i].last = now;
    CrWave* w = CrFind(s, fight, wave); if (!w) { int k = -1; for (int i = 0; i < CR_N; ++i) { if (!s->w[i].st) { k = i; break; } if (k < 0 || s->w[i].t < s->w[k].t) k = i; } w = &s->w[k]; memset(w, 0, sizeof *w); w->fight = fight; w->wave = wave; w->st = CR_COMING; w->last = now; }
    for (int i = 0; i < w->n; ++i) if (w->pid[i] == pid) return 0; if (w->st == CR_DONE || w->n >= CR_WAVE) return 0;
    w->pid[w->n] = pid; w->key[w->n++] = key; w->x += at[0]; w->y += at[1]; w->z += at[2]; w->hum += human != 0; w->t = now; return 1; }
// the wave whose turn it is: complete, the earliest first. room = so many of ours may still come, need(w) of them come with it. 0 = none, or it waits for room
static CrWave* CrDue(CrState* s, uint64_t now) { CrWave* b = 0; for (int i = 0; i < CR_N; ++i) { CrWave* w = &s->w[i]; if (w->st == CR_COMING && now - w->t >= CR_SETTLE && (!b || w->wave < b->wave || (w->wave == b->wave && w->fight < b->fight))) b = w; } return b; }
#ifndef RX_PURE_ONLY
static CrState g_cr; static int g_cr_on = 1; static int g_cr_waves, g_cr_adds;
// random spawns: the plan of one fight, made on a worker thread (5 to 10 ms, too long for a frame)
static struct { uint64_t seed; int fight; volatile LONG run, ok; SdWave w[CW_N]; } g_crp;
static DWORD WINAPI CrPlanThread(LPVOID p) { (void)p; InterlockedExchange(&g_crp.ok, SdWavesOf(g_crp.seed, g_crp.fight, g_crp.w)); InterlockedExchange(&g_crp.run, 0); return 0; }
static const SdWave* CrPlan(int fight) {   // 0 = not ready yet, ask again
    static uint64_t ses; if (!ses) ses = SdNewSeed() | 1; if (!g_cr.seed) g_cr.seed = SdNewSeed() | 1; const uint64_t s = g_ps_on ? ses : g_cr.seed; if (g_crp.run) return 0; if (g_crp.ok && g_crp.fight == fight && g_crp.seed == s) return g_crp.w;
    SdIndex(); g_crp.ok = 0; g_crp.fight = fight; g_crp.seed = s; g_crp.run = 1; HANDLE t = CreateThread(0, 0, CrPlanThread, 0, 0, 0); if (t) CloseHandle(t); else g_crp.run = 0; return 0; }
static int CrSub(uint64_t c) { uint64_t r = 0; uint16_t w = 0; if (!Rd64(c + 0xF8, &r) || !r || !RxRd16(r + 0x1C, &w)) return 1; return w ? w : 1; }
static void CrTick(const float* pp, uint64_t me, ULONGLONG now) {   // from ElTick, four times a second
    static uint64_t place; static ULONGLONG away; if (!g_cr_on || g_el_dry) return; if (place != g_ps_place) { place = g_ps_place; memset(&g_cr, 0, sizeof g_cr); }
    uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); int live = 0, waves = 0;
    for (int i = 0; i < n; ++i) { float p[3], at[3]; uint32_t id = 0, k = 0; int fight = 0; if (!RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x114, &p[1]) || !RxRdF(l[i] + 0x118, &p[2]) || ScD2(p, pp) > 5000.0f * 5000.0f || !BxExtraAlive(l[i], me)) continue; { const int tm = ActorTeam(l[i]); if (tm == ActorTeam(me) || tm == 2) continue; }
        if (!RxRd32(l[i] + 4, &id) || !id || !RxRd32(l[i], &k)) continue; if (ElNotOriginal(l[i])) { struct ElLast* o = ElLastOf(id); live += o && o->camp == CR_CAMP; continue; }
        if (ElAmbient(l[i]) || NpcKey(k >> 4) || !FgRow(l[i], at, &fight) || !fight) continue; ++waves; const int sub = CrSub(l[i]); if (RxHasBossBar(l[i]) || ElNewBoss(l[i]) || (SpawnDenied(k >> 4) && CwFind(fight, sub, at[0], at[2]) < 0)) continue; CrSee(&g_cr, fight, sub, id, k >> 4, ElChrKind(l[i]) == 1, at, now); }
    if (waves) away = now; else { if (now - away > 30000) memset(&g_cr, 0, sizeof g_cr); return; }   // it is over, or you have left: the next visit begins anew. Between two waves nobody of ours comes either
    CrWave* w = CrDue(&g_cr, now); if (!w || AiStop() != 0 || !ElQueueFor(CR_CAMP, CR_LIVE)) return; for (int q = 0; q < g_elq_n; ++q) live += g_elqa[q].camp == CR_CAMP;
    float x = w->x / (float)w->n, y = w->y / (float)w->n, z = w->z / (float)w->n; const int human = w->hum * 2 > w->n; int row = CwFind(w->fight, w->wave, x, z); if (row >= 0) { const float at[3] = {(float)kCw[row].x, 0, (float)kCw[row].z}, me_[3] = {x, 0, z}; if (ScD2(at, me_) > 8000.0f * 8000.0f) row = -1; }   // not the fight of the table
    if ((uint32_t)g_ps_place) { const float at[3] = {x, 0, z}; float p[3] = {0, 0, 0};   // a scroll or a mission: there the group of the first wave has its own adds as well, they count here
        for (int i = 0; i < n; ++i) { uint32_t id = 0; if (!RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x118, &p[2]) || ScD2(p, at) > 3000.0f * 3000.0f || !RxRd32(l[i] + 4, &id) || !BxExtraAlive(l[i], me) || !ElNotOriginal(l[i])) continue; struct ElLast* o = ElLastOf(id); live += o && o->camp < GV_CAMP; }
        for (int q = 0; q < g_elq_n; ++q) live += g_elqa[q].camp < GV_CAMP && ScD2(g_elqa[q].hasO ? g_elqa[q].o : g_elqa[q].p, at) < 3000.0f * 3000.0f; }
    if (BsInWave(w->fight, w->wave)) { w->st = CR_DONE; Log("CRUCIBLE fight %d wave %d: a swapped boss is in it, nobody of ours comes", w->fight, w->wave); return; }
    const uint64_t sd = SdSeedAt(1); const SdWave* mine = row >= 0 && !sd ? CrPlan(w->fight) : 0; if (row >= 0 && !sd && !mine) return; uint32_t a[PL_MAXA]; int put = 0; const char* plan = ""; const uint32_t id = (uint32_t)w->fight * 32u + (uint32_t)w->wave;
    if (row >= 0) { const SdWave* v = mine ? &mine[row] : sd == SD_MASTER ? &g_cw_mas[row] : &g_cw_ans[row]; if (!mine && (sd == SD_MASTER ? !g_sd_mok : !g_sd_ready || g_sd_have != sd)) return; put = v->na; for (int i = 0; i < put; ++i) a[i] = kSdType[v->a[i]].key; plan = v->hand ? kCwHand[v->hand - 1].idea : v->sig ? PlSigName(v->sig) : kPlPlan[v->plan]; x = (float)kCw[row].x; z = (float)kCw[row].z; if (v->hand) CwOwn(w->fight, w->wave, &kCw[row], a, put, &plan); }
    else { PlNat nat[CR_WAVE]; int nn = 0; for (int i = 0; i < w->n; ++i) { int k = 0; while (k < nn && nat[k].key != w->key[i]) ++k; if (k == nn) { nat[nn].key = w->key[i]; nat[nn].n = 0; nat[nn++].cls = 0; } ++nat[k].n; }   // a fight the table does not know
        const uint64_t s = sd ? sd : SdNewSeed(); const int want = CwCount(w->n, (int)(SdMix(s ^ (uint64_t)id * 0x9E3779B97F4A7C15ull) >> 40 & 1)); put = SdLocal(s, id, CurWorld(), x, z, human, want, want, w->n, nat, nn, a); if (put > CW_MOST) put = CW_MOST; }
    if (live + put > CR_LIVE) return;   // no room yet: the same ones come when there is
    char who[160] = ""; int o = 0;
    for (int k = 0; k < put && g_elq_n < EL_QMAX; ++k) { uint32_t c = a[k]; if (AddBlocked(c)) continue; if (DlcShut(c)) { const uint32_t s_ = WhSame(c); c = s_ ? s_ : PlInstead(c, id + (uint32_t)k); if (!c || DlcShut(c)) continue; } __typeof__(g_elqa[0])* e = &g_elqa[g_elq_n]; memset(e, 0, sizeof *e); const float an = ((float)k * 360.0f / (float)put + (float)(id * 47u % 360u)) / 57.2957795f; float ox = x + sinf(an) * 500.0f, oz = z + cosf(an) * 500.0f;
        e->chr = c; e->p[1] = ElSnap(&ox, &oz, y); e->p[0] = ox; e->p[2] = oz; memcpy(e->g, e->p, 12); e->yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; e->camp = CR_CAMP; e->add = 1; e->hp = LW_HP; ++g_elq_n; ++g_cr_adds; const int t = PlFind(c); if (o < 130) o += snprintf(who + o, sizeof who - (size_t)o, "%s%s", o ? ", " : "", t >= 0 ? kPlName[kPlType[t].name] : "?"); }
    w->st = CR_DONE; ++g_cr_waves; Log("CRUCIBLE fight %d wave %d (%d enemies of the game, %s), %d of ours live there -> %s%s%s%s (%d waves, %d of ours so far)", w->fight, w->wave, w->n, mine ? "planned for this visit" : row >= 0 ? "in the table" : "rolled", live, o ? who : "nobody", plan[0] ? " [" : "", plan, plan[0] ? "]" : "", g_cr_waves, g_cr_adds); }
#endif
