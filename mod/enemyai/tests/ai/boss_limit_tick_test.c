// boss_limit_tick_test.c - the real enemyai.c on a stand-in list of placements: who counts as a boss, who gets through the queue (ai/boss_limit.h), and that the groups near him never depend on the player's world.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include "../../../common/gamerva.h"
static uintptr_t TestRva(uintptr_t rva);
#define Grva TestRva
#define GrFn(r) ((void*)(B + TestRva(r)))
#include "../../enemyai.c"
#undef Grva
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static uint64_t g_mgr; static uintptr_t TestRva(uintptr_t rva) { return rva == 0x45B9E40 ? (uintptr_t)&g_mgr - B : 0; }
static uint8_t row[2][0x138], man[2][0x200]; static uint64_t list[4], reg[2], c0[16], cm; static int s_beaten;
static uint8_t Beaten(uint64_t w) { (void)w; return (uint8_t)s_beaten; }
#define U32(p, o) (*(uint32_t*)((p) + (o)))
static void Put(int k, uint32_t pid, uint32_t chr) { U32(row[k], 0) = pid; U32(row[k], 4) = chr; *(uint64_t*)(man[k] + 0x18) = (uint64_t)row[k]; U32(man[k], 0x20) = pid; U32(man[k], 0x28) = chr; ((uint32_t*)&list[k * 2])[0] = pid; list[k * 2 + 1] = (uint64_t)man[k]; }
static void Fresh(void) { NbReset(); g_elq_n = 0; }
static void Add(int camp, int ps, float x, float y, float z) { __typeof__(g_elqa[0])* e = &g_elqa[g_elq_n++]; memset(e, 0xCC, sizeof *e); e->chr = kSdType[0].key; e->p[0] = x; e->p[1] = y; e->p[2] = z; e->camp = camp; e->add = 1; e->ps = ps; e->hp = e->hasO = e->tries = e->tp = e->bl = 0; }
static uint32_t Primed(int owner, int* n) { memset(g_ps, 0, sizeof g_ps); g_ps_n = 0; NbReset(); *n = -1; if (SdPrime0(owner, 0, 3, 5000, 1, 1000) != 1) return 0; const PsRec* r = PsExact(g_ps_place, owner); if (!r) return 0; *n = r->na + r->nb; uint32_t h = 7 + r->nl; for (int i = 0; i < r->na; ++i) h = h * 31 + r->a[i]; for (int i = 0; i < r->nb; ++i) h = h * 31 + r->b[i]; return h; }
int main(void) {
    InitializeCriticalSection(&g_logcs); uint8_t* img = (uint8_t*)VirtualAlloc(0, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); CK(img != 0); B = (uintptr_t)img;
    Put(0, 48926, 816820); Put(1, 777, 1); reg[0] = (uint64_t)list; reg[1] = 2; c0[9] = (uint64_t)reg; cm = (uint64_t)c0; g_mgr = (uint64_t)&cm; g_fr_at = (uint8_t*)Beaten; g_ps_place = (uint64_t)0x96 << 32;
    BlSet(BL_DEFAULT, 0, 0); CK(SdWorld(SD_MASTER, g_sd_mas)); g_sd_mok = 1;
    const int R = NbFind(48926), own = 307, allow = NbAllow(48926, 2, 33); const float x = (float)kNb[R].x, y = (float)kNb[R].y, z = (float)kNb[R].z;
    // who counts
    Fresh(); CK(NbAt(x, z) == 0 && g_nb_n == 1 && g_nb[0].allow == allow && NbOwner(own) == 0 && NbOwner(GV_CAMP) < 0); s_beaten = 1; Fresh(); CK(NbAt(x, z) < 0); s_beaten = 0; man[0][0x11A] = 1; Fresh(); CK(NbAt(x, z) < 0); man[0][0x11A] = 0;
    g_nb_r = 0; Fresh(); CK(NbAt(x, z) < 0); g_nb_r = 5000;
    // the new bosses are nobody special (user 2026-12-29 16:26): a mission boss, a field boss, a place of boss_swap.h; round them the groups come as elsewhere, and none of them is a member of a group
    { const float* q = kMb[0].at[0]; const uint64_t was = g_ps_place; g_ps_known = 1; g_mb_on = g_fb_on = 1; g_ps_place = was | 0x34; Fresh(); CK(NbAt(q[0], q[2]) < 0 && g_nb_n == 1); Add(GV_CAMP, 0, q[0] + 3000, q[1], q[2]); Add(GV_CAMP, 0, q[0], q[1], q[2]); NbGate(); CK(g_elq_n == 2); g_ps_place = was;
      const float* f = kFb[0].at[0]; Fresh(); CK(NbAt(f[0], f[2]) < 0); Add(own + 1, 0, f[0], f[1], f[2]); NbGate(); CK(g_elq_n == 1); g_mb_on = g_fb_on = 0; g_ps_known = 0;
      g_bs_on = 1; Fresh(); CK(NbAt(x, z) < 0 && !g_nb_n && NbOwner(own) < 0); for (int k = 0; k < 6; ++k) Add(own, 0, x, y, z); NbGate(); CK(g_elq_n == 6); { static uint8_t c[64]; U32(c, 4) = 48926; CK(ElNewBoss((uint64_t)c)); U32(c, 4) = 777; CK(!ElNewBoss((uint64_t)c)); g_bs_on = 0; U32(c, 4) = 48926; CK(!ElNewBoss((uint64_t)c)); }
      g_fb[3].st = FB_STANDS; g_fb[3].h[0] = 5; g_fb[3].h[2] = 7; CK(FbMember(5) && FbMember(7) && !FbMember(6) && !FbMember(0)); memset(&g_fb[3], 0, sizeof g_fb[3]); CK(!FbMember(5)); Fresh(); }
    // Nue on the bridge in Heian has the two of that place with him, Oni-bi of thunder (user 2027-01-01): nobody else of ours within 50 m, coded or rolled, no group, no ambush; only while it is he, and only while he is to be fought
    { const int q = NbFind(155072); CK(q >= 0); const float a = (float)kNb[q].x, b = (float)kNb[q].y, c = (float)kNb[q].z; Put(1, 155072, 311642); g_bs_on = 1; Fresh(); CK(NbAt(a, c) >= 0 && g_nb_n == 1 && g_nb[0].allow == 0); int near_ = 0;
      for (int j = 0; j < SD_NGROUP; ++j) { float gx, gz; SdPos(kSdGroup[j].owner, &gx, &gz); if (kSdTabMap[kSdGroup[j].tab] != 0xB1 || hypotf(gx - a, gz - c) > 5000) continue; ++near_; CK(NbShare(kSdGroup[j].owner, kSdGroup[j].tab) == 0); } CK(near_ > 0);
      Add(own, 0, a + 4900, b, c); Add(GV_CAMP, 0, a, b, c + 4900); Add(own, 0, a + 5100, b, c); NbGate(); CK(g_elq_n == 1); const float p[3] = {a + 4000, b, c}; CK(NbClose(p) == 0);
      Put(1, 155072, 947280); Fresh(); CK(NbAt(a, c) < 0); Put(1, 155072, 311642); s_beaten = 1; Fresh(); CK(NbAt(a, c) < 0); s_beaten = 0; g_bs_on = 0; Put(1, 155072, 264763); Fresh(); CK(NbAt(a, c) >= 0 && g_nb[g_nb_n - 1].allow >= 2); Put(1, 777, 1); Fresh(); }
    // the queue: from a code = up to his number, each at his own place; rolled = nobody; far away and the waves = everybody
    uint32_t a[6] = {kSdType[0].key, kSdType[0].key, kSdType[0].key, kSdType[0].key, kSdType[0].key, kSdType[0].key}; PsRec* r = PsPut(g_ps_place, own, x, z, 0, PS_ADDS, 2, a, 6, 1); CK(r != 0); r->src = 1;
    float keep[3][3]; for (int turn = 0; turn < 2; ++turn) { Fresh(); for (int k = 0; k < 6; ++k) Add(own, PsRef(r, PS_ADDS, k), x + 300.0f * (float)(turn ? k : -k), y, z + 900.0f * (float)turn); NbGate(); CK(g_elq_n == allow); for (int k = 0; k < allow; ++k) { CK(g_elqa[k].bl == 1 && g_elqa[k].fx); if (!turn) memcpy(keep[k], g_elqa[k].p, 12); else CK(!memcmp(keep[k], g_elqa[k].p, 12)); } }
    // sent and dead: they still count until the rest; one the game refused does not
    NbSend(g_elqa[0].bp, g_elqa[0].p, own, 1); --g_elq_n; memmove(&g_elqa[0], &g_elqa[1], sizeof g_elqa[0] * (size_t)g_elq_n); Add(own, PsRef(r, PS_ADDS, 4), x, y, z); NbGate(); CK(g_elq_n == allow - 1); NbRefused(); Add(own, PsRef(r, PS_ADDS, 4), x, y, z); NbGate(); CK(g_elq_n == allow);
    r->src = 0; Fresh(); Add(own, PsRef(r, PS_ADDS, 0), x, y, z); Add(own, 0, x, y, z); Add(GV_CAMP, 0, x + 1000, y, z); NbGate(); CK(g_elq_n == 0); r->src = 1;
    Add(GV_CAMP + 1, 0, x, y, z); Add(CR_CAMP, 0, x, y, z); Add(GV_CAMP, 0, x + 9000, y, z); NbGate(); CK(g_elq_n == 3 && !g_elqa[0].bl && !g_elqa[1].bl && g_elqa[2].bl == 1 && !g_elqa[2].fx);
    s_beaten = 1; Fresh(); for (int k = 0; k < 6; ++k) Add(own, PsRef(r, PS_ADDS, k), x, y, z); ElHomeGate(); NbGate(); CK(g_elq_n == 6 && g_elqa[0].hm && !g_elqa[0].fx); s_beaten = 0; g_nb_r = 0; Fresh(); for (int k = 0; k < 6; ++k) Add(own, 0, x, y, z); NbGate(); CK(g_elq_n == 6 && !g_elqa[5].fx); g_nb_r = 5000;
    // the groups near him: random spawns, another world code, KeepFixed off: the same answer
    int n = 0, m = 0; g_sd_on = 1; g_sd_seed = SD_MASTER; const uint32_t h = Primed(own, &n); CK(h && n > 0 && n <= allow);
    g_sd_on = 0; CK(Primed(own, &m) == h && m == n); g_sd_keep = 0; CK(Primed(own, &m) == h && m == n); g_sd_on = 1; g_sd_seed = 12345; CK(Primed(own, &m) == h && m == n); g_sd_on = 0; s_beaten = 1; CK(!Primed(own, &m) && m == -1); s_beaten = 0;   // beaten, random spawns: rolled as everywhere
    // the share: all groups of a table around any boss together never bring more than his number, and somebody comes where the tables have groups
    int with = 0, some = 0; for (int b = 0; b < NB_N; ++b) { U32(row[0], 0) = U32(man[0], 0x20) = ((uint32_t*)&list[0])[0] = kNb[b].pid; *(uint64_t*)man[0] = kNb[b].quest ? (uint64_t)img : 0; NbReset(); NbPlaces(); CK(g_nb_n == 1);
        for (int t = 0; t < SD_NTABLE; ++t) { int sum = 0, any = 0; for (int j = 0; j < SD_NGROUP; ++j) { if (kSdGroup[j].tab != t || NbOwner(kSdGroup[j].owner) < 0) continue; int na = g_sd_mas[j].na[1], nb = g_sd_mas[j].nb; if (g_sd_mas[j].na[0] > na + nb) { na = g_sd_mas[j].na[0]; nb = 0; } any += na + nb; NbTrim(NbShare(kSdGroup[j].owner, t), &na, &nb); sum += na + nb; }
            CK(sum <= g_nb[0].allow); if (any) { ++with; some += sum == (any < g_nb[0].allow ? any : g_nb[0].allow); } } }
    CK(with > 100 && some == with);
    if (!fails) puts("boss_limit_tick_test: ok"); return fails != 0;
}
