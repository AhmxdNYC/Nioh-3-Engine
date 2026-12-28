// crucible.h - [Spawns] CrucibleAdds: every wave of a lesser crucible, and every other wave fight of the game (battle scrolls, missions), brings somebody of ours too (user 2026-12-28 07:54: "Make sure .. that all lesser
// crucibles are also guaranteed adds on every wave"). Until then nobody ever came there: a spawn of ours must appear 30 to 50 m from you and only for a group that has not noticed you, and a crucible is smaller than that.
// A wave = enemies of the game whose placement has a wave number (+1A) and who were not there a moment ago. When it is complete (0.9 s without another one), CrCount of ours come beside them with the game's own wave entrance.
// Who: the plans of spawn_plan.h for exactly these enemies, from the seed of the place and the lowest placement id of the wave, so everybody has the same (spawn_seed.h SdLocal); random if the player wants random spawns there.
// The game's next wave comes when its own are dead; ours never hold it up. No placement brings ours twice (some waves of the game come again and again), and at most CR_LIVE of ours live there. Part of elite.h.
// Pure part: tests/ai/crucible_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#define CR_CAMP (GV_CAMP + 2)
#define CR_LIVE 6
#define CR_SETTLE 900
enum { CR_SEEN = 256, CR_WAVE = 24 };
typedef struct { uint32_t seen[CR_SEEN]; int nseen, n, hum, wave; uint32_t pid, key[CR_WAVE]; float x, y, z; uint64_t t; } CrState;   // seen: placements that have brought ours; the wave that is coming in now: how many, its lowest id, who, where
static void CrClear(CrState* s) { s->n = s->hum = s->wave = 0; s->pid = 0; s->x = s->y = s->z = 0; s->t = 0; }
// somebody of a wave stands there. 1 = he is new
static int CrSee(CrState* s, uint32_t pid, int wave, uint32_t key, int human, const float p[3], uint64_t now) {
    for (int i = 0; i < s->nseen && i < CR_SEEN; ++i) if (s->seen[i] == pid) return 0;
    s->seen[s->nseen++ % CR_SEEN] = pid; if (s->nseen >= 2 * CR_SEEN) s->nseen -= CR_SEEN; if (s->n >= CR_WAVE) return 1;
    s->key[s->n] = key; s->wave = wave; if (!s->pid || pid < s->pid) s->pid = pid; s->x += p[0]; s->y += p[1]; s->z += p[2]; ++s->n; s->hum += human != 0; s->t = now; return 1; }
static int CrDue(const CrState* s, uint64_t now) { return s->n > 0 && now - s->t >= CR_SETTLE; }
// two beside one or two, three beside three and more, one more every other time; never more than the place holds
static int CrCount(int n, int more, int live) { int k = (n >= 3 ? 3 : 2) + (more != 0); if (k > CR_LIVE - live) k = CR_LIVE - live; return k < 0 ? 0 : k; }
#ifndef RX_PURE_ONLY
static CrState g_cr; static int g_cr_on = 1; static int g_cr_waves, g_cr_adds;
static void CrTick(const float* pp, uint64_t me, ULONGLONG now) {   // from ElTick, four times a second
    static uint64_t place; static ULONGLONG away; if (!g_cr_on || g_el_dry) return; if (place != g_ps_place) { place = g_ps_place; memset(&g_cr, 0, sizeof g_cr); }
    uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); int live = 0, waves = 0;
    for (int i = 0; i < n; ++i) { float p[3], at[3]; uint32_t id = 0, k = 0; int wave = 0; if (!RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x114, &p[1]) || !RxRdF(l[i] + 0x118, &p[2]) || ScD2(p, pp) > 5000.0f * 5000.0f || !BxExtraAlive(l[i], me)) continue; { const int tm = ActorTeam(l[i]); if (tm == ActorTeam(me) || tm == 2) continue; }
        if (!RxRd32(l[i] + 4, &id) || !id || !RxRd32(l[i], &k)) continue; if (ElNotOriginal(l[i])) { struct ElLast* o = ElLastOf(id); live += o && o->camp == CR_CAMP; continue; }
        if (ElAmbient(l[i]) || NpcKey(k >> 4) || !FgRow(l[i], at, &wave) || !wave) continue; ++waves; if (SpawnDenied(k >> 4) || RxHasBossBar(l[i])) continue; CrSee(&g_cr, id, wave, k >> 4, ElChrKind(l[i]) == 1, p, now); }
    if (waves) away = now; else if (g_cr.nseen && now - away > 30000) memset(&g_cr, 0, sizeof g_cr);   // it is over, or you have left: the next visit begins anew
    if (!CrDue(&g_cr, now) || AiStop() != 0 || !ElQueueFor(CR_CAMP, CR_LIVE)) return; for (int q = 0; q < g_elq_n; ++q) live += g_elqa[q].camp == CR_CAMP;
    if ((uint32_t)g_ps_place) { const float at[3] = {g_cr.x / (float)g_cr.n, 0, g_cr.z / (float)g_cr.n}; float p[3] = {0, 0, 0};   // a scroll or a mission: there the group of the first wave has its own adds as well, they count here
        for (int i = 0; i < n; ++i) { uint32_t id = 0; if (!RxRdF(l[i] + 0x110, &p[0]) || !RxRdF(l[i] + 0x118, &p[2]) || ScD2(p, at) > 3000.0f * 3000.0f || !RxRd32(l[i] + 4, &id) || !BxExtraAlive(l[i], me) || !ElNotOriginal(l[i])) continue; struct ElLast* o = ElLastOf(id); live += o && o->camp < GV_CAMP; }
        for (int q = 0; q < g_elq_n; ++q) live += g_elqa[q].camp < GV_CAMP && ScD2(g_elqa[q].hasO ? g_elqa[q].o : g_elqa[q].p, at) < 3000.0f * 3000.0f; }
    const uint64_t sd = SdSeedAt(1), s = sd ? sd : SdNewSeed(); if (sd == SD_MASTER ? !g_sd_mok : 0) return; const float x = g_cr.x / (float)g_cr.n, y = g_cr.y / (float)g_cr.n, z = g_cr.z / (float)g_cr.n; const int human = g_cr.hum * 2 > g_cr.n, want = CrCount(g_cr.n, (int)(SdMix(s ^ (uint64_t)g_cr.pid * 0x9E3779B97F4A7C15ull) >> 40 & 1), live);
    PlNat nat[CR_WAVE]; int nn = 0; for (int i = 0; i < g_cr.n; ++i) { int k = 0; while (k < nn && nat[k].key != g_cr.key[i]) ++k; if (k == nn) { nat[nn].key = g_cr.key[i]; nat[nn].n = 0; nat[nn++].cls = 0; } ++nat[k].n; }
    uint32_t a[PL_MAXA]; const int put = want > 0 ? SdLocal(s, g_cr.pid, CurWorld(), x, z, human, want, want, g_cr.n, nat, nn, a) : 0; char who[160] = ""; int w = 0;
    const int full = g_elq_n + CR_LIVE - live;   /* the plan may bring a big one on top of what was asked for */ for (int k = 0; k < put && g_elq_n < EL_QMAX && g_elq_n < full; ++k) { uint32_t c = a[k]; if (AddBlocked(c)) continue; if (DlcShut(c)) { c = PlInstead(c, g_cr.pid + (uint32_t)k); if (!c || DlcShut(c)) continue; } __typeof__(g_elqa[0])* e = &g_elqa[g_elq_n]; memset(e, 0, sizeof *e); const float an = ((float)k * 360.0f / (float)put + (float)(g_cr.pid % 360u)) / 57.2957795f; float ox = x + sinf(an) * 500.0f, oz = z + cosf(an) * 500.0f;
        e->chr = c; e->p[1] = ElSnap(&ox, &oz, y); e->p[0] = ox; e->p[2] = oz; memcpy(e->g, e->p, 12); e->yaw = atan2f(pp[0] - ox, pp[2] - oz) * 57.2957795f; e->camp = CR_CAMP; e->add = 1; e->hp = LW_HP; ++g_elq_n; ++g_cr_adds; const int t = PlFind(c); if (w < 130) w += snprintf(who + w, sizeof who - (size_t)w, "%s%s", w ? ", " : "", t >= 0 ? kPlName[kPlType[t].name] : "?"); }
    ++g_cr_waves; Log("CRUCIBLE wave %d (first placement %u, %d enemies of the game, %d of them human), %d of ours live there -> %s (%d waves, %d of ours so far)", g_cr.wave, g_cr.pid, g_cr.n, g_cr.hum, live, w ? who : "nobody, the place is full", g_cr_waves, g_cr_adds); CrClear(&g_cr); }
#endif
