// spawn_plan_test.c - spawn_plan.h: the encounter plans, over every group of the game and many seeds. gcc -O1 -I. tests/ai/spawn_plan_test.c -lm
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define RX_PURE_ONLY 1
#include "../../ai/elite.h"
static int fails, n;
#define CK(c) do { ++n; if (!(c)) { if (fails < 40) printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static const PlType* T(uint32_t k) { const int i = PlFind(k); return i < 0 ? 0 : &kPlType[i]; }
static int Nm(uint32_t k) { return kPlType[PlFind(k)].name; }
static long gPlan[PL_N], gSig[PL_NSIG + PL_NBAND + 1], gTh[PL_NFAM + PL_NBAND + 1], gForm[4], gBrute, gAdds[2], gDlc[2], gEv[2], gBig0, gBigA, gNew, gOdd, gLair, gLairOdd;
// everything that must hold for any request
static void Check(const PlReq* q, int n0, const PlOut* o) {
    int nin = 0, cas = 0, natCas = 0, heavyNat = 0, quickNat = 0, ctlNat = 0, smallNat = 0; PlSet have; memset(&have, 0, sizeof have); int names = 0, news = 0; int64_t hs = 0, hn = 0;
    for (int i = 0; i < q->nnat; ++i) { const PlType* t = T(q->nat[i].key); natCas |= ElIsCaster(q->nat[i].key); const int c = t ? PlCls(PlFind(t->key)) : q->nat[i].cls; heavyNat |= c == 3; quickNat |= c == 1; ctlNat |= c == 2; smallNat |= c < 2; if (!t) { ++names; continue; } hs += (int64_t)t->hp * q->nat[i].n; hn += q->nat[i].n; if (!t->human && !PlHas(&have, t->name)) { PlPut(&have, t->name); ++names; } }
    const int lim = q->base ? 4 : 3, n1 = n0 > q->max ? q->max : n0; PlSet all = have; int64_t ah = 0;
    CK(o->n >= 0 && o->n <= PL_MAXA && o->plan >= 0 && o->plan < PL_N && (o->plan != PL_NONE) == (o->n > 0) && (o->plan == PL_SIG) == (o->sig > 0));
    CK(o->n <= (n1 < 2 && (o->plan == PL_AMBUSH || o->plan == PL_GARR) ? 2 : n1) + (o->brute || o->sig ? 1 : 0) && !(o->brute && o->sig)); CK(o->n <= q->max + 1);
    for (int i = 0; i < o->n; ++i) { const uint32_t k = o->a[i]; const PlType* t = T(k); CK(t != 0); if (!t) return;
        CK(!SpawnDenied(k) && !DenyKey(k) && t->human == q->human && ElTypeOk(k, q->human) && ElFindChr(k) < 0 && t->hp >= 1 && t->hp < 8000); CK(q->dlc || !(t->fl & PL_F_DLC)); CK(q->dlc || !ElIsDlcType(k)); CK(!N3DlcMaskShut(N3ChrDlcMask(k), q->shut));
        CK(k != 492917 && k != 58874 && k != 443553 && k != 580129 && k != 837962);   // Biwa Boku-boku belongs to the graves
        nin += ElIsNinja(k); cas += ElIsCaster(k); ah += t->hp; if (q->human) CK(t->hp < PL_BIG); if (!PlHas(&all, t->name)) { PlPut(&all, t->name); ++news; } }
    ++gPlan[o->plan]; ++gSig[o->sig]; ++gTh[o->theme]; ++gForm[PlForm(o->a, o->n)]; gBrute += o->brute; ++gEv[q->human]; gAdds[q->human] += o->n; for (int i = 0; i < o->n; ++i) gDlc[q->human] += T(o->a[i])->fl >> 4 & 1;
    if (!q->human) { int b0 = 0, b1 = 0; for (int i = 0; i < q->nnat; ++i) { const PlType* t = T(q->nat[i].key); b0 |= t && !t->human && t->hp >= PL_BIG; } for (int i = 0; i < o->n; ++i) b1 |= T(o->a[i])->hp >= PL_BIG; gBig0 += b0; gBigA += b0 || b1; }
    if (q->human) {
        const int band = o->plan == PL_SIG ? o->sig - PL_NSIG - 1 : o->plan == PL_GARR ? o->theme - PL_NFAM - 1 : -1; CK((o->plan <= PL_PATROL || band >= 0) && !o->brute && !o->late); CK((o->sig > 0) == (o->plan == PL_SIG) && (o->theme > 0) == (o->plan == PL_GARR));
        CK(nin == 0 || (nin >= 2 && nin <= 3 && !quickNat && (o->plan == PL_AMBUSH || band >= 0))); CK(o->plan != PL_AMBUSH || nin > 0); CK(cas == 0 || (cas == 1 && !natCas && !ctlNat && (o->plan == PL_RITUAL || band >= 0)));
        if (band >= 0) { CK(band < PL_NBAND && (o->plan == PL_GARR) == (band >= PL_NFIELD) && (o->plan == PL_GARR) == q->base); const PlBand* b = &kPlBand[band]; int trig = 0, un = 0; for (int i = 0; i < q->nnat; ++i) { const PlType* t = T(q->nat[i].key); for (int k = 0; t && t->human && k < b->ntrig; ++k) trig |= b->trig[k] == t->name; } CK(trig); if (o->plan == PL_SIG) CK(o->n >= 3);
            for (int i = 0; i < o->n; ++i) { const PlType* t = T(o->a[i]); if (t->fl & (PL_F_NINJA | PL_F_CASTER)) continue; int ok = 0; for (int k = 0; k < b->ns; ++k) ok |= b->s[k].who == t->name; if (!ok) { ++un; int own = 0; for (int j = 0; j < q->nnat; ++j) own |= T(q->nat[j].key) && T(q->nat[j].key)->human && Nm(q->nat[j].key) == t->name; CK(own || q->shut); } } (void)un; }
        if (o->plan == PL_AMBUSH) CK(!quickNat); if (o->plan == PL_VANGUARD) CK(!heavyNat); if (o->plan == PL_RITUAL) CK(cas == 1);
        
        for (int i = 0; i < nin; ++i) for (int j = 0; j < i; ++j) CK(o->a[i] != o->a[j]);
        return; }
    CK(!nin && !cas && (o->plan == PL_NONE || o->plan >= PL_ALPHA));
    if (o->theme) { CK(q->base && o->theme <= PL_NFAM); for (int i = 0; i < o->n; ++i) if (!PlHas(&have, Nm(o->a[i]))) { ++gLair; gLairOdd += !(kPlFam[Nm(o->a[i])] >> (o->theme - 1) & 1); } }
     int ownOk = 0; { PlReq z = *q; for (int i = 0; i < q->nnat; ++i) { const int k = PlFind(q->nat[i].key); const PlSel s = {PL_ALLC, 0, 0, PL_BIG - 1, 0, 0, 0}; ownOk |= k >= 0 && !kPlType[k].human && PlCan(&z, k, &s); } }
    CK(news <= (!names ? 4 : ownOk ? 2 : 3) + o->brute); { int bigs = 0; for (int i = 0; i < o->n; ++i) for (int j = 0; j < i; ++j) bigs += Nm(o->a[i]) == Nm(o->a[j]) && T(o->a[i])->hp >= PL_BIG && T(o->a[j])->hp >= PL_BIG; CK(!bigs); }   // never two of the same big one
    CK(names + news <= (names > lim ? names : lim) + (ownOk ? 0 : 1));   // one kind too many only where nobody of theirs may be added
    // somebody new belongs to the group: a family shared with one of them, or a pair of the game; where nobody of the family can do what is needed, or in a recipe, somebody else
    if (o->plan != PL_SIG && !o->theme && names) { unsigned f = 0; uint64_t m[2] = {0, 0}; int unk = 0; for (int i = 0; i < q->nnat; ++i) { const PlType* t = T(q->nat[i].key); if (!t) { unk = 1; continue; } if (t->human) continue; f |= kPlFam[t->name]; m[0] |= kPlMate[t->name][0]; m[1] |= kPlMate[t->name][1]; }
        if (f && !unk && q->dlc) for (int i = 0; i < o->n; ++i) { const int x = Nm(o->a[i]); if (PlHas(&have, x)) continue; ++gNew; gOdd += !(kPlFam[x] & f) && !(m[x >> 6] >> (x & 63) & 1); } }
    if (o->plan == PL_ALPHA) CK(!heavyNat && PlCls(PlFind(o->a[0])) == 3); if (o->plan == PL_GUARD) CK(!heavyNat && !smallNat && PlCls(PlFind(o->a[0])) == 3 && !(T(o->a[0])->fl & PL_F_SOFT));
    if (o->plan == PL_PACK) { CK(!quickNat); for (int i = 0; i < o->n - o->brute; ++i) CK(o->a[i] == o->a[0] && PlCls(PlFind(o->a[i])) == 1 && T(o->a[i])->hp < PL_BIG); }
    if (o->plan == PL_HEX) CK(!ctlNat && PlCls(PlFind(o->a[0])) == 2);
    if (o->brute) { const PlType* t = T(o->a[o->n - 1]); for (int i = 0; i < o->n - 1; ++i) CK(T(o->a[i])->hp < PL_GIANT && (T(o->a[i])->hp < PL_BIG || t->hp < PL_GIANT)); CK(q->brute && t->hp >= PL_BIG && PlCls(PlFind(t->key)) == 3 && !(t->fl & PL_F_SOFT) && q->size + o->n - 1 >= 3 && hn > 0); if (hn) { const double av = ((double)hs * q->size / hn + (double)(ah - t->hp)) / (q->size + o->n - 1); CK(av <= PL_CHEAP + 1); } }
    if (q->size < 3) for (int i = 0; i < o->n; ++i) CK(T(o->a[i])->hp < PL_GIANT || PlHas(&have, Nm(o->a[i])));   // no giant for one or two, whatever the plan
    if (o->sig) { CK(o->sig <= PL_NSIG); const PlSig* s = &kPlSig[o->sig - 1]; int nb = 0, ns = 0; for (int i = 0; i < o->n; ++i) { const int m = Nm(o->a[i]); nb += m == s->big; for (int k = 0; k < s->nsmall; ++k) ns += m == s->small[k]; } CK(nb + ns == o->n || o->n <= n1); CK((nb >= 1 || PlHas(&have, s->big)) && ns >= 1); for (int i = 0; i < o->n; ++i) { const int m = Nm(o->a[i]); int ok = m == s->big || PlHas(&have, m) || (!ownOk && i > 0);   /* the places the recipe leaves: somebody else where nobody of theirs may come */ for (int k = 0; k < s->nsmall; ++k) ok |= m == s->small[k]; CK(ok); } }
}
static uint64_t gS = 1; static uint32_t Rnd(void* s) { return SdR((uint64_t*)s); }
static void Req(PlReq* q, int g, int human, const SdPool* P) { const SdGroup* G = &kSdGroup[g]; memset(q, 0, sizeof *q); q->rnd = Rnd; q->st = &gS; q->human = human; q->base = SdBase(G->owner, kSdTabMap[G->tab]); q->theme = SdTheme(12345, G->owner, kSdTabMap[G->tab]); q->size = SdSize(G->n); q->pool = P[G->owner * 2 + human].t; q->np = P[G->owner * 2 + human].n; q->brute = 1; q->sigPct = 50; q->anyPct = 50; q->dlc = 1; q->wAmbush = q->wRitual = 50; q->sq3Pct = 35;
    for (int i = 0; i < EL_NNINJA; ++i) q->nw[i] = 1; for (int i = 0; i < G->nn && q->nnat < PL_NATS; ++i) { const SdNat* a = &kSdNat[G->nat + i]; if (!human && kPlType[a->t].human) continue; q->nat[q->nnat].key = kPlType[a->t].key; q->nat[q->nnat].cls = kPlType[a->t].cls; q->nat[q->nnat++].n = a->n; } }
int main(void) { BlSet(BL_DEFAULT, 0, 0);
   
    // the table: sorted, every type that may be added is a real enemy of a known kind, nobody of the deny list is in it, every name is used
    for (int i = 0; i < PL_NTYPE; ++i) { const PlType* t = &kPlType[i]; CK(!i || t->key > kPlType[i - 1].key); CK(PlFind(t->key) == i && t->name < PL_NNAME && t->cls < 4 && kPlName[t->name][0]); CK(!DenyKey(t->key) && !SpawnDenied(t->key)); CK(ElFindChr(t->key) < 0); CK(!(t->fl & PL_F_ANY) || (t->fl & PL_F_ADD));
        if (t->fl & PL_F_ADD) { CK((ElTypeOk(t->key, t->human) || BlHas(t->key)) && t->hp > 0 && t->hp < 8000 && SdType_(t->key) >= 0 && kSdType[SdType_(t->key)].kind == t->human); const char* nm = kPlName[t->name]; CK(t->cls == (t->human ? ElRole(t->key) : !strcmp(nm, "Doronyudo") || !strcmp(nm, "Yagyo Soldier") ? 3 : !strcmp(nm, "Abura-sumashi") ? 2 : !strcmp(nm, "Dweller") ? 0 : ElRole(t->key))); }
        CK(((t->fl & PL_F_NINJA) != 0) == ElIsNinja(t->key) && ((t->fl & PL_F_CASTER) != 0) == ElIsCaster(t->key)); }
    for (int i = 1; i < DENY_N; ++i) CK(kDenyKey[i] > kDenyKey[i - 1]);
    for (int i = 0; i < DENY_N; ++i) { CK(DenyKey(kDenyKey[i]) && SpawnDenied(kDenyKey[i]) && PlFind(kDenyKey[i]) < 0); if (ElFindChr(kDenyKey[i]) >= 0) CK(kDenyKey[i] == 339773); }   // no guardian spirit, NPC or story boss; of the elites only Hanzo (Adept), refused before
    { static const uint32_t b[5] = {492917, 58874, 443553, 580129, 837962}; for (int i = 0; i < 5; ++i) CK(!SpawnDenied(b[i])); }
    CK(PlFind(0) < 0 && PlFind(1) < 0 && PlFind(0xFFFFFFFFu) < 0);
    // the classes of the plans: big front fighters lead, small "heavy" ones do not
    CK(PlCls(PlFind(560912)) == 3 && PlCls(PlFind(842043)) == 0 && PlCls(PlFind(482715)) == 3 && PlCls(PlFind(924607)) == 1 && PlCls(PlFind(434889)) == 2);
    CK(SdPools()); const SdPool* P = g_sd_pool; PlReq q; PlOut o; char t[200];
    for (int i = 0; i < SD_NGROUP; ++i) { const SdGroup* g = &kSdGroup[i]; CK(g->nn <= PL_NATS && g->nat + g->nn <= SD_NNAT); int hy = 0; PlSet s = {{0, 0}}; int nm = 0; for (int k = 0; k < g->nn; ++k) { const PlType* x = &kPlType[kSdNat[g->nat + k].t]; hy |= x->human ? 2 : 1; if (!x->human && !PlHas(&s, x->name)) { PlPut(&s, x->name); ++nm; } } CK(nm <= (SdBase(g->owner, kSdTabMap[g->tab]) ? 4 : 3)); CK(!(hy & 1) || g->y); CK(!(hy & 2) || g->h); }
    // every group, both kinds, many seeds, the normal settings
    for (int s = 0; s < 60; ++s) for (int g = 0; g < SD_NGROUP; ++g) for (int h = 0; h < 2; ++h) { if (h ? !kSdGroup[g].h : !kSdGroup[g].y) continue; Req(&q, g, h, P); const int n0 = q.n = q.base ? ElBaseAddCount(q.size, 50, 6) : ElFieldAddCount(q.size, !h && s % 3 == 0, 3); q.max = q.base ? 5 : 3; if (q.n > q.max) q.n = q.max; PlRun(&q, &o); Check(&q, n0, &o); CK(o.n >= (n0 < q.max ? n0 : q.max)); PlSay(&o, t, sizeof t); CK(strlen(t) < 190); }
    printf("plans:"); for (int i = 0; i < PL_N; ++i) printf(" %s %ld", kPlPlan[i], gPlan[i]); printf("\nsignatures:"); for (int i = 1; i <= PL_NSIG + PL_NFIELD; ++i) printf(" %s %ld", PlSigName(i), gSig[i]); printf("\nbases:"); for (int i = 1; i <= PL_NFAM + PL_NBAND; ++i) if (gTh[i]) printf(" %s %ld", PlTheme(i), gTh[i]); printf("\nlair guests %ld, %ld not of the family; formations: loose %ld, guarded %ld, wall %ld, wide %ld", gLair, gLairOdd, gForm[0], gForm[1], gForm[2], gForm[3]); printf("\nbrutes in %.0f %% of the yokai events; a big yokai in the fight before %.0f %%, after %.0f %%; DLC among the adds: yokai %.0f %%, humans %.0f %%\n", 100.0 * gBrute / gEv[0], 100.0 * gBig0 / gEv[0], 100.0 * gBigA / gEv[0], 100.0 * gDlc[0] / gAdds[0], 100.0 * gDlc[1] / gAdds[1]);
    printf("new kinds: %ld, not of the family %ld\n", gNew, gOdd); CK(gOdd * 200 < gNew); CK(gPlan[PL_NONE] == 0); for (int i = 1; i < PL_N; ++i) CK(gPlan[i] > 100); for (int i = 1; i <= PL_NSIG + PL_NFIELD; ++i) CK(gSig[i] > 10 || (gSig[i] == 0 && !strcmp(PlSigName(i), "x"))); CK(gLairOdd * 30 < gLair); CK(gBrute > 1000);
    // any settings: no DLC, weights 0, nobody known, unknown characters, no pool, little room, only one of something
    for (int s = 0; s < 400000; ++s) { const int g = (int)(Rnd(&gS) % SD_NGROUP), h = (int)(Rnd(&gS) & 1); Req(&q, g, h, P); const uint32_t x = Rnd(&gS), y = Rnd(&gS); if (x & 1) q.dlc = 0; q.shut = y >> 28 & 3;  /* DLCs that are not owned */ if ((x >> 1 & 7) == 0) q.wAmbush = 0; if ((x >> 4 & 7) == 0) q.wRitual = 0; if ((x >> 7 & 7) == 0) q.sigPct = 100; if ((x >> 7 & 7) == 1) q.sigPct = 0; if ((x >> 10 & 7) == 0) q.brute = 0; if ((x >> 13 & 7) == 0) q.np = 0; if ((x >> 16 & 7) == 0) q.nnat = 0; if ((x >> 19 & 3) == 0) q.anyPct = (int)(y % 101);
        if ((x >> 21 & 7) == 0) for (int i = 0; i < 3 && q.nnat < PL_NATS; ++i) { q.nat[q.nnat].key = 7 + (uint32_t)i; q.nat[q.nnat].cls = (int)(y >> (8 + 2 * i) & 3); q.nat[q.nnat++].n = 1 + i; }
        if ((x >> 24 & 15) == 0) for (int i = 0; i < EL_NNINJA; ++i) q.nw[i] = i == (int)(y % EL_NNINJA); if ((x >> 24 & 15) == 1) memset(q.nw, 0, sizeof q.nw);
        q.base = (int)(x >> 28 & 1); q.size = 1 + (int)(y >> 16 & 15); q.max = (int)(y >> 20) % 8; const int n0 = q.n = (int)(y >> 24) % 9; PlRun(&q, &o); const int one = (x >> 24 & 15) == 0; if (one) CK(o.plan != PL_AMBUSH); Check(&q, n0, &o); if (n0 < 1 || q.max < 1) CK(o.n == 0); }
    // late arrivals: the same event, only that its big one (or its ninjas) come later, or two more of a kind that comes anyway; never in a base
    { long ev = 0, la = 0, big1 = 0, more = 0, sq = 0; for (int s = 0; s < 40000; ++s) { PlOut a, b; PlReq r; const int g = (int)(Rnd(&gS) % SD_NGROUP), h = kSdGroup[g].h && (Rnd(&gS) & 1 || !kSdGroup[g].y); Req(&q, g, h, P); q.n = q.max = 3; r = q; uint64_t s1 = (uint64_t)s * 77, s2 = s1; q.st = &s1; r.st = &s2; r.latePct = 100; PlRun(&q, &a); PlRun(&r, &b);
        ++ev; CK(b.plan == a.plan && b.sig == a.sig && b.brute == a.brute && b.n <= 7 && b.late >= 0 && b.late <= LW_ADDS && b.late <= b.n && a.late == 0); if (q.base) { CK(!b.late && a.n == b.n); continue; } if (!b.late) { CK(!memcmp(a.a, b.a, sizeof a.a)); continue; } ++la;
        int used[PL_MAXA] = {0}; for (int i = 0; i < a.n; ++i) { int f = -1; for (int j = 0; j < b.n && f < 0; ++j) if (!used[j] && b.a[j] == a.a[i]) f = j; CK(f >= 0); if (f >= 0) used[f] = 1; }
        if (b.n == a.n) { int nin = 0; for (int i = b.n - b.late; i < b.n; ++i) nin += ElIsNinja(b.a[i]); if (nin) { CK(nin == b.late && b.late >= 2); ++sq; } else { CK(b.late == 1 && T(b.a[b.n - 1])->hp >= 2000); ++big1; } }
        else { CK(b.n - a.n == b.late && b.late <= 2); for (int i = b.n - b.late; i < b.n; ++i) { int kn = 0; for (int j = 0; j < b.n - b.late; ++j) kn |= Nm(b.a[j]) == Nm(b.a[i]); CK(kn || h); CK(T(b.a[i])->hp < PL_BIG && !ElIsNinja(b.a[i]) && !ElIsCaster(b.a[i])); } ++more; }
        PlSay(&b, t, sizeof t); CK(strstr(t, " + LATER: ") && strlen(t) < 190); if (s < 12) puts(t); }
      printf("late arrivals: %ld of %ld events can have one: a big one %ld, two more %ld, a ninja squad %ld\n", la, ev, big1, more, sq); CK(la * 100 / ev > 60 && big1 > 1000 && more > 1000 && sq > 500); }
    // the same stream gives the same plan
    for (int s = 0; s < 2000; ++s) { PlOut a, b; PlReq r; const int g = s % SD_NGROUP, h = kSdGroup[g].h > 0; Req(&q, g, h, P); q.n = 3; q.max = 3; r = q; uint64_t s1 = (uint64_t)s * 77, s2 = s1; q.st = &s1; r.st = &s2; PlRun(&q, &a); PlRun(&r, &b); CK(!memcmp(&a, &b, sizeof a) && s1 == s2); }
    // the captain: a camp of weak soldiers, and only there
    { int cap = 0, tot = 0, no = 0; for (int s = 0; s < 3000; ++s) { memset(&q, 0, sizeof q); q.rnd = Rnd; q.st = &gS; q.human = 1; q.size = 5; q.n = q.max = 3; q.anyPct = 100; q.dlc = 1; q.wAmbush = q.wRitual = 50; for (int i = 0; i < EL_NNINJA; ++i) q.nw[i] = 1; int w = -1; for (int i = 0; i < PL_NTYPE; ++i) if (!strcmp(kPlName[kPlType[i].name], "Outlaw") && kPlType[i].hp == 1060) w = i; CK(w >= 0); q.nat[0].key = kPlType[w].key; q.nat[0].n = 5; q.nnat = 1; PlRun(&q, &o); int c = 0; for (int i = 0; i < o.n; ++i) { const PlType* x = T(o.a[i]); c += x->hp >= PL_CAPTAIN && !ElIsCaster(x->key) && !ElIsNinja(x->key); } ++tot; cap += c >= 1;
            q.nat[0].key = 345505; q.n = 3; PlRun(&q, &o); no += o.n > 0; } CK(cap == tot && no == tot); }
    // the user's example: Flying Bolt gets three Oni-bi, Oni-bi get the Flying Bolt
    { memset(&q, 0, sizeof q); q.rnd = Rnd; q.st = &gS; q.size = 2; q.n = 2; q.max = 3; q.anyPct = 50; q.sigPct = 100; q.dlc = 1; q.brute = 1; q.nat[0].key = 663148; q.nat[0].n = 2; q.nnat = 1; for (int s = 0; s < 200; ++s) { q.n = 2; PlRun(&q, &o); CK(o.sig == 1 && o.n == 3); for (int i = 0; i < o.n; ++i) CK(Nm(o.a[i]) == PN_ONI_BI); }
      q.nat[0].key = 143228; int seen = 0; for (int s = 0; s < 200; ++s) { q.n = 2; PlRun(&q, &o); const int fb = o.sig == 1; CK(o.sig && o.n == 3 && Nm(o.a[0]) == kPlSig[o.sig - 1].big && Nm(o.a[1]) == PN_ONI_BI && Nm(o.a[2]) == PN_ONI_BI); seen |= fb ? 1 : 2; PlSay(&o, t, sizeof t); if (fb) CK(!strcmp(t, "Seance: Flying Bolt, 2x Oni-bi")); } CK(seen == 3); }
    // places: 3 m apart at least, within what the distance allows, nobody planned closer than 25 m when you are 35 m or more away; heavy in front, casters behind, quick at the sides
    for (int s = 0; s < 200000; ++s) { uint32_t a[PL_MAXA]; float g[PL_MAXA], rd[PL_MAXA]; const int m = 1 + (int)(Rnd(&gS) % 7);   /* 7 = the most any event has */ for (int i = 0; i < m; ++i) a[i] = kPlType[Rnd(&gS) % PL_NTYPE].key; const float d = 300.0f + (float)(Rnd(&gS) % 7700); PlAngles(a, m, d, g, rd); const float lim = d >= 6000 ? 180.0f : d >= 1500 ? 100.0f : 70.0f;
        for (int i = 0; i < m; ++i) { CK(fabsf(g[i]) <= lim); for (int j = 0; j < i; ++j) { float x = fabsf(g[i] - g[j]); if (x > 180) x = 360 - x; CK(x >= (m <= 5 ? 19.0f : 13.0f)); } float x, z; ElSpotAng(0, 0, -d, 0, rd[i], g[i], &x, &z); const float e = sqrtf((x + d) * (x + d) + z * z); if (d >= 6000) CK(e >= 5000); if (d < 6000) CK(e > (d >= 1500 ? d * 0.9f : d)); if (d < 6000 && d >= 1500) CK(e > 1400); }
        if (d >= 6000 && PlForm(a, m) == PL_LOOSE) { const int c = PlCls(PlFind(a[0])); const float w = fabsf(g[0]); CK(c == 3 ? w == 180 : c == 2 ? w == 0 : c == 1 ? w == 95 : w == 130); } }
    // formations: a mage stands behind his two nearest men, a wall is a front on your side, a pack is wide; two of ours never closer than 2.4 m
    { const uint32_t mage[1] = {626769}; uint32_t v[3]; float g[PL_MAXA], rd[PL_MAXA], X[PL_MAXA], Z[PL_MAXA]; int so = -1; for (int i = 0; i < PL_NTYPE && so < 0; ++i) if (kPlType[i].human && !(kPlType[i].fl & (PL_F_NINJA | PL_F_CASTER))) so = i;
      for (int rot = 0; rot < 3; ++rot) { for (int i = 0; i < 3; ++i) v[(i + rot) % 3] = i ? kPlType[so].key : mage[0]; CK(PlForm(v, 3) == PL_GUARDED); PlAngles(v, 3, 7000, g, rd); for (int i = 0; i < 3; ++i) ElSpotAng(0, 0, 0, -6000, rd[i], g[i], &X[i], &Z[i]); const int m = rot % 3; for (int i = 0; i < 3; ++i) if (i != m) { CK(Z[i] < Z[m] && hypotf(X[i] - X[m], Z[i] - Z[m]) < 450); } }
      const uint32_t wl[3] = {972465, 445093, 972465}; CK(PlForm(wl, 3) == PL_WALL); PlAngles(wl, 3, 6000, g, rd); for (int i = 0; i < 3; ++i) { ElSpotAng(0, 0, 0, -6000, rd[i], g[i], &X[i], &Z[i]); CK(Z[i] < -700); } PlAngles(wl, 3, 3700, g, rd); for (int i = 0; i < 3; ++i) CK(fabsf(g[i]) <= 100);
      const uint32_t wd[3] = {553568, 553568, 163259}; CK(PlForm(wd, 3) == PL_WIDE); PlAngles(wd, 3, 6000, g, rd); CK(fabsf(g[0]) == 90 && g[1] == -g[0] && rd[0] == PL_RWIDE); CK(PlForm(wd, 1) == PL_LOOSE);
      for (int s = 0; s < 100000; ++s) { uint32_t a[PL_MAXA]; const int m = 2 + (int)(Rnd(&gS) % 4); for (int i = 0; i < m; ++i) a[i] = kPlType[Rnd(&gS) % PL_NTYPE].key; const float d = 1500.0f + (float)(Rnd(&gS) % 6500); PlAngles(a, m, d, g, rd); for (int i = 0; i < m; ++i) { ElSpotAng(0, 0, -d, 0, rd[i], g[i], &X[i], &Z[i]); for (int j = 0; j < i; ++j) CK(hypotf(X[i] - X[j], Z[i] - Z[j]) > 190); } } }
    // a base is the same camp each time: 30 rolls, one garrison and never more than its cast; other places have others
    { int kindsOf[PL_NBAND + PL_NFAM + 1] = {0}; for (int g = 0; g < SD_NGROUP; ++g) { const SdGroup* G = &kSdGroup[g]; if (!SdBase(G->owner, kSdTabMap[G->tab]) || !G->nn) continue; for (int h = 0; h < 2; ++h) { if (h ? !G->h : !G->y) continue; int th = -1; PlSet all; memset(&all, 0, sizeof all); for (int s = 0; s < 30; ++s) { Req(&q, g, h, P); q.n = 4; q.max = 5; PlRun(&q, &o); if (o.theme) { CK(th < 0 || th == o.theme); th = o.theme; ++kindsOf[th]; } } } }
      int k = 0; for (int i = 0; i <= PL_NBAND + PL_NFAM; ++i) k += kindsOf[i] > 0; CK(k >= 12); }
    // one place, one allowance; a full place still takes one; who came on top goes first
    for (int k = 0; k < 20; ++k) CK(ElFieldRoom(k) == (k >= EL_FA_MAX - 2 ? 2 : EL_FA_MAX - k));
    for (int k = 1; k <= PL_MAXA; ++k) for (int m = 0; m < 8; ++m) for (int b = 0; b < 2; ++b) { PlOut o; memset(&o, 0, sizeof o); o.n = k; o.brute = b && k > 1; for (int i = 0; i < k; ++i) o.a[i] = 100 + i; const int b0 = o.brute; PlFit(&o, m); CK(o.n == (m < 1 ? 1 : m < k ? m : k) && o.a[0] == 100 && o.brute == (o.n == k ? b0 : 0) && o.late <= o.n); }
    // one enemy alone never calls a brute on top
    { int two = 0; for (int g = 0; g < SD_NGROUP; ++g) for (int s = 0; s < 6; ++s) { const SdGroup* G = &kSdGroup[g]; if (!G->nn || G->y < G->h || !kSdTabMap[G->tab]) continue; PlReq q; PlOut o; Req(&q, g, 0, P); q.size = 1 + (s & 1); q.nnat = q.nnat > 1 ? 1 : q.nnat; if (q.nnat) q.nat[0].n = q.size; q.base = 0; q.n = 2; q.max = 3; PlRun(&q, &o); if (q.size == 1) CK(!o.brute && o.n <= 3); else two += o.brute; } CK(two > 50); }
    printf("%d checks, %d failed\n", n, fails); return fails != 0;
}
