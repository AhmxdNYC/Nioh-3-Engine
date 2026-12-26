// spawn_plan.h - encounter plans (user 2026-12-23): what an add event brings. One plan per group and event, the answer to what the group lacks, so the adds never
// feel like a random mix and the player can learn the method. Used by the live rules (elite.h) AND by the spawn codes (spawn_seed.h): one code, so both follow the same rules.
//   HUMAN  Ambush    nobody quick          2 ninjas (3: sq3Pct %), never one
//          Ritual    nobody controls       1 mage or alchemist + a heavy bodyguard; never in a camp that has a caster
//          Vanguard  nobody heavy          1 heavy + soldiers of his faction
//          Escort    only mages / archers  bodyguards, no other caster
//          Patrol    nothing missing       a small unit of one faction
//          a camp whose soldiers are all weak gets one of the added soldiers as a captain (base HP 1900+)
//   YOKAI  Alpha     small ones, no leader 1 heavy + more small ones
//          Pack      slow or ranged ones   2-3 of the same quick yokai
//          Guard     only ranged ones      1 heavy + more of their own
//          Hex       nobody controls       1 that controls + more of their own
//          Swarm     nothing missing, or the name limit is reached: more of what is there
//          at most one new name per plan; 3 names per encounter, 4 in a base, the group's own counted
//   BRUTE  one extra big yokai (base HP 3000+) on top of a cheap fight (average base HP 2000 or less, 3 or more enemies); as the second big one only PL_BRUTE2 %
//   LATE       in latePct % of the field events part of the event comes only when half of the fight is dead (late_wave.h), with the game's own wave entrance: the big one
//              (brute, leader, big half of a signature group), or two more of the plan's kind on top; humans: the ninja squad, or two more soldiers of the faction
//   SIGNATURE  the known brutal combinations (Seance, Snare, ...): in sigPct % of the events of a group that has one half of it
//          Kin       always possible       1-2 other small ones of their family
//   FAMILY  (user 2026-12-24: "No adds should feel random and without intent or design ... players shouldn't be able to say 'oh a wasp, that means the add will be xyz'")
//          a new yokai is of the family of somebody in the group (Water, Undead, Fire, Ice, Oni, Mountain, Parade, Vermin, Made: kPlFam), or the game itself puts the two together (kPlMate); both
//          = twice as likely. The plan says WHAT the group needs, the family WHO of those belongs here. In PL_SECOND % of the events a second one of the family fills a place instead of one more of
//          their own, one who does something nobody there does yet. Soldiers come from the group's own faction or from those who stand with it (kPlAlly); mages go with the old armies, alchemists
//          with the rebels, three times in four. Who of several fitting ones comes is a matter of the place (region.h, rw).
// An enemy is chosen by NAME first, then one of his variants, so a soldier with 40 variants is not 40 times as likely. Half the time from the area, half the time from the whole game.
// Pure logic: no game access, no statics, any thread. Data: spawn_seed_gen.h (tools/gen_spawn_seed.py). Tests: tests/ai/spawn_plan_test.c.
#pragma once
#include "region.h"
#define PL_MAXA 8
#define PL_NATS 32
#define PL_LIM 3
#define PL_LIM_BASE 4
#define PL_BIG 3000       // base HP of a brute; a human soldier with that much (three odd Rebel keys) is nobody's plain soldier and never comes
#define PL_GIANT 5000     // Doronyudo: together with a second big one it would be a very long fight
#define PL_CHEAP 2000     // average base HP of a fight that gets one
#define PL_BRUTE2 30      // the brute would be the second big yokai of the fight: only so many times in a hundred
#define PL_DLCW 3         // weight of a DLC kind in the whole-game picks (4 until 2026-12-24: with the families that made 1 of 4 adds a DLC kind)
#define PL_SECOND 60      // see FAMILY
#define PL_OWNFAC 60      // soldiers: so many times in a hundred the group's own faction, else one that stands with it
#define PL_CAPTAIN 1900   // base HP of the captain a camp gets when all its soldiers have PL_WEAK or less
#define PL_WEAK 1100
enum { PL_NONE, PL_AMBUSH, PL_RITUAL, PL_VANGUARD, PL_ESCORT, PL_PATROL, PL_ALPHA, PL_PACK, PL_GUARD, PL_HEX, PL_SWARM, PL_KIN, PL_SIG, PL_N };
static const char* const kPlPlan[PL_N] = {"none", "Ambush", "Ritual", "Vanguard", "Escort", "Patrol", "Alpha", "Pack", "Guard", "Hex", "Swarm", "Kin", "Signature"};
enum { PL_FR = 1, PL_QU = 2, PL_CO = 4, PL_HE = 8, PL_ALLC = 15 };   // role classes as bits
typedef struct { uint32_t key; int n, cls; } PlNat;     // cls: used only for a character the table does not know
typedef struct {
    uint32_t (*rnd)(void*); void* st;
    int human, base, size;               // kind of the adds; base = 4 names; size = how many of the group live
    PlNat nat[PL_NATS]; int nnat;        // who they are, both kinds
    const uint32_t* pool; int np;        // the types of the area
    int n, max;                          // adds wanted / the most (the brute and the last one of a signature group come on top: one more at the most)
    uint32_t shut;                       // the DLCs that are not owned; 0 in a world code (the same for everybody)
    int brute, sigPct, anyPct, dlc, wAmbush, wRitual, sq3Pct, latePct;
    int nw[EL_NNINJA];                   // weight of each ninja type, 0 = not allowed
    uint64_t here[2];                    // the kinds the game itself puts within RG_NATIVE
    uint8_t rw[PL_NNAME];                // region.h: the weight of each kind at this place; 0 = 1
} PlReq;
typedef struct { int plan, sig, n, brute, late; uint32_t a[PL_MAXA]; } PlOut;   // sig = index of kPlSig + 1; brute 1 = the last one is the brute; late = so many of the last ones come later
typedef struct { uint64_t b[2]; } PlSet;                  // names
typedef struct { unsigned cls, no; int lo, hi; const PlSet *only, *ban; const uint8_t* w; } PlSel;   // classes, flags he must not have, base HP from .. to (0 = no limit), names; w = weight of each name (0 = not him), none = all alike
_Static_assert(PL_NNAME <= 128, "PlSet");
static void PlPut(PlSet* s, int name) { s->b[name >> 6] |= 1ull << (name & 63); }
static int PlHas(const PlSet* s, int name) { return (int)(s->b[name >> 6] >> (name & 63) & 1u); }
static int PlFind(uint32_t key) { int a = 0, b = PL_NTYPE - 1; while (a <= b) { const int m = (a + b) / 2; if (kPlType[m].key == key) return m; if (kPlType[m].key < key) a = m + 1; else b = m - 1; } return -1; }
// the class for the plans: a yokai's role says how he fights, his HP whether he carries a group. A small "heavy" (Skeleton Warrior 700) is a front fighter, a big front fighter (Yasha 3600) is a heavy.
static int PlCls(int i) { const PlType* t = &kPlType[i]; if (t->human) return t->cls; return t->cls == 3 && t->hp < 2000 ? 0 : t->cls == 0 && t->hp >= PL_BIG ? 3 : t->cls; }
static uint32_t PlR(PlReq* r) { return r->rnd(r->st); }
static int PlPct(PlReq* r, int pct) { return (int)(PlR(r) % 100u) < pct; }
static int PlCan(const PlReq* r, int i, const PlSel* s) {
    if (i < 0) return 0; const PlType* t = &kPlType[i];
    if (BlHas(t->key) || !(t->fl & PL_F_ADD) || (t->fl & (PL_F_NINJA | PL_F_CASTER | s->no)) || t->human != r->human || (!r->dlc && (t->fl & PL_F_DLC)) || N3DlcMaskShut(N3ChrDlcMask(t->key), r->shut)) return 0;
    if (!(s->cls >> PlCls(i) & 1u) || t->hp < s->lo || (s->hi && t->hp > s->hi)) return 0;
    return (!s->only || PlHas(s->only, t->name)) && (!s->w || s->w[t->name]) && (!s->ban || !PlHas(s->ban, t->name));
}
// one of the keys (keys 0 = every type of the whole game): the name first, each equally likely, then one of its variants
static int PlAt(const uint32_t* keys, int j) { return keys ? PlFind(keys[j]) : kPlType[j].fl & PL_F_ANY ? j : -1; }
static uint32_t PlFrom(PlReq* r, const uint32_t* keys, int nk, const PlSel* s) {
    PlSet nm = {{0, 0}}; int nn = 0, nv = 0, name = -1; const int N = keys ? nk : PL_NTYPE;
    for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); if (PlCan(r, i, s) && !PlHas(&nm, kPlType[i].name)) { PlPut(&nm, kPlType[i].name); ++nn; } }
    if (!nn) return 0;
    // a kind that only the DLCs have weighs PL_DLCW in the whole-game picks: there are few of them, and they shall be met everywhere (user 2026-12-23)
    PlSet base = {{0, 0}}; int tot = 0; if (!keys) for (int i = 0; i < N; ++i) if (!(kPlType[i].fl & PL_F_DLC)) PlPut(&base, kPlType[i].name);
#define PL_WT(i) ((keys || PlHas(&base, i) ? 1 : PL_DLCW) * (s->w ? s->w[i] : 1) * (r->rw[i] ? r->rw[i] : 1))
    for (int i = 0; i < PL_NNAME; ++i) if (PlHas(&nm, i)) tot += PL_WT(i);
    int k = (int)(PlR(r) % (uint32_t)tot); for (int i = 0; i < PL_NNAME; ++i) if (PlHas(&nm, i)) { const int w = PL_WT(i); if (k < w) { name = i; break; } k -= w; }
    for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); nv += PlCan(r, i, s) && kPlType[i].name == name; }
    if (!nv) return 0;
    k = (int)(PlR(r) % (uint32_t)nv); for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); if (PlCan(r, i, s) && kPlType[i].name == name && !k--) return kPlType[i].key; }
    return 0;
}
static uint32_t PlPool(PlReq* r, const PlSel* s) { return r->np > 0 ? PlFrom(r, r->pool, r->np, s) : 0; }
static int PlBest(const PlReq* r, const uint32_t* keys, int nk, const PlSel* s) {   // the highest weight (region.h) among those who may come, 0 = nobody may
    int b = 0; const int N = keys ? nk : PL_NTYPE; for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); if (i < 0) continue; const int w = r->rw[kPlType[i].name] ? r->rw[kPlType[i].name] : 1; if (w > b && PlCan(r, i, s)) b = w; } return b; }
static uint32_t PlPick(PlReq* r, const PlSel* s) {   // from the area or from the whole game: where the better man for this stretch of land is; the other one when the first has nobody
    const int wa = r->anyPct * PlBest(r, 0, 0, s), wp = r->np > 0 ? (100 - r->anyPct) * PlBest(r, r->pool, r->np, s) : 0, x = (int)(PlR(r) % (uint32_t)(wa + wp > 0 ? wa + wp : 1)), any = wa + wp > 0 ? x < wa : 1; const uint32_t k = any ? PlFrom(r, 0, 0, s) : PlPool(r, s); return k ? k : any ? PlPool(r, s) : PlFrom(r, 0, 0, s); }
static uint32_t PlAny(PlReq* r, unsigned cls, int lo, int hi, const PlSet* only, const PlSet* ban, unsigned no) { const PlSel s = {cls, no, lo, hi, only, ban, 0}; return PlPick(r, &s); }
static uint32_t PlKin(PlReq* r, const uint8_t* fam, unsigned cls, int lo, int hi, const PlSet* ban, unsigned no) {   // one of the family; nobody of it can do this = 0
    const PlSel s = {cls, no, lo, hi, 0, ban, fam}; return PlPick(r, &s); }
static int PlAdd(PlOut* o, uint32_t k) { if (!k || o->n >= PL_MAXA || PlFind(k) < 0 || AddBlocked(k)) return 0; o->a[o->n++] = k; return 1; }   // everything in PlOut.a is in the table
static uint32_t PlWeigh(PlReq* r, const uint32_t* t, const int* w, int n) { int tot = 0; for (int i = 0; i < n; ++i) tot += w[i]; if (tot < 1) return 0; int x = (int)(PlR(r) % (uint32_t)tot); for (int i = 0; i < n; ++i) { if (x < w[i]) return t[i]; x -= w[i]; } return 0; }
static uint32_t PlNinja(PlReq* r, const PlOut* o) { int w[EL_NNINJA]; for (int i = 0; i < EL_NNINJA; ++i) { w[i] = r->nw[i]; for (int k = 0; k < o->n; ++k) if (o->a[k] == kElNinja[i]) w[i] = 0; } return PlWeigh(r, kElNinja, w, EL_NNINJA); }   // every one of a squad another type
// a group beside an ambush keeps one of the plan: not the brute, the first of the others (the ninja of a squad, the caster of a ritual)
static void PlKeep1(PlOut* o) { if (o->n < 2) return; o->n = 1; o->brute = 0; o->late = 0; }
// room = what the place still takes (elite.h EL_FA_MAX): those who came on top go first
static void PlFit(PlOut* o, int room) { if (room <= 1) { PlKeep1(o); return; } if (o->n <= room) return; o->n = room; o->brute = 0; if (o->late > room - 1) o->late = room - 1; }
// somebody to take his place: a ninja for a ninja, a caster for a caster, else the same kind and class with the nearest HP and another name. 0 = nobody (elite.h ElFell).
// Never the tonfa ninja 317568: he is the one who fell 10 times
static uint32_t PlInstead(uint32_t key, uint32_t rnd) {
    if (ElIsNinja(key)) { for (int i = 0; i < EL_NNINJA; ++i) { const uint32_t k = kElNinja[(rnd + (uint32_t)i) % EL_NNINJA]; if (k != key && k != 317568u && !AddBlocked(k) && PlFind(k) >= 0 && !ElIsDlcType(k)) return k; } return 0; }
    if (ElIsCaster(key)) { for (int i = 0; i < EL_NMAGE; ++i) { const uint32_t k = kElMage[(rnd + (uint32_t)i) % EL_NMAGE]; if (k != key && !AddBlocked(k) && PlFind(k) >= 0) return k; } return 0; }
    const int t = PlFind(key); int b = -1; if (t < 0) return 0;
    for (int i = 0; i < PL_NTYPE; ++i) { const PlType* q = &kPlType[i]; if (q->name == kPlType[t].name || q->human != kPlType[t].human || PlCls(i) != PlCls(t) || !(q->fl & PL_F_ADD) || !(q->fl & PL_F_ANY) || (q->fl & (PL_F_DLC | PL_F_NINJA | PL_F_CASTER)) || AddBlocked(q->key)) continue;
        if (b < 0 || abs(q->hp - kPlType[t].hp) < abs(kPlType[b].hp - kPlType[t].hp)) b = i; }
    return b < 0 ? 0 : kPlType[b].key; }
static int PlLocal(const PlReq* r, uint32_t k) { for (int i = 0; i < r->np; ++i) if (r->pool[i] == k) return 1; return 0; }
static int PlCastW(const PlReq* r, uint32_t k, int wide) { return AddBlocked(k) || PlFind(k) < 0 || N3DlcMaskShut(N3ChrDlcMask(k), r->shut) ? 0 : PlLocal(r, k) ? 3 : wide; }
static uint32_t PlCaster(PlReq* r, int alch) {   // alchemists in alch % of the cases, else mages; those of the area weigh 3 against 1, the small ones come only where they belong
    int w[EL_NMAGE + EL_NALCH];
    if (PlPct(r, alch) && r->dlc) { for (int i = 0; i < EL_NALCH; ++i) w[i] = PlCastW(r, kElAlch[i], i < EL_NALCHW); const uint32_t t = PlWeigh(r, kElAlch, w, EL_NALCH); if (t) return t; }
    for (int i = 0; i < EL_NMAGE; ++i) w[i] = PlCastW(r, kElMage[i], i < EL_NMAGEW); return PlWeigh(r, kElMage, w, EL_NMAGE); }
static uint32_t PlSoldier(PlReq* r, unsigned cls, const PlSet* faction) {   // his class in the faction, any soldier of the faction, his class, any soldier
    uint32_t k = 0; if (faction) { k = PlAny(r, cls, 0, PL_BIG - 1, faction, 0, 0); if (!k) k = PlAny(r, PL_FR | PL_HE, 0, PL_BIG - 1, faction, 0, 0); }
    if (!k) k = PlAny(r, cls, 0, PL_BIG - 1, 0, 0, 0); return k ? k : PlAny(r, PL_FR | PL_HE, 0, PL_BIG - 1, 0, 0, 0); }
// ---- humans ----
static void PlHuman(PlReq* r, PlOut* o, unsigned rol) {
    int mage = 0, weak = 1, known = 0;
    for (int i = 0; i < r->nnat; ++i) { mage |= ElIsCaster(r->nat[i].key); const int t = PlFind(r->nat[i].key); if (t < 0 || !kPlType[t].human) continue; weak &= kPlType[t].hp <= PL_WEAK; known = 1; }
    weak &= known;
    // the factions of the group and who stands with them
    PlSet own = {{0, 0}}, ally = {{0, 0}}; int reb = 0, old = 0;
    for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0 || !kPlType[t].human) continue; const int q = kPlType[t].name; if (!(kPlType[t].fl & (PL_F_NINJA | PL_F_CASTER))) PlPut(&own, q); ally.b[0] |= kPlAlly[q][0]; ally.b[1] |= kPlAlly[q][1];
        reb |= q == PN_REBEL_RONIN || q == PN_REBEL_MEMBER || q == PN_BLACK_KNIGHT || q == PN_ALCHEMIST_SOLDIER; old |= q == PN_KAMAKURA_WARRIOR || q == PN_TAKEDA_SOLDIER || q == PN_YAMATAI_SOLDIER || q == PN_SHOGUNATE_SOLDIER; }
    const int mine = PlPct(r, PL_OWNFAC); PlSet fac = mine && (own.b[0] | own.b[1]) || !(ally.b[0] | ally.b[1]) ? own : ally; int hasFac = (fac.b[0] | fac.b[1]) != 0;
    static const uint32_t kP[4] = {PL_AMBUSH, PL_RITUAL, PL_VANGUARD, PL_PATROL}; int w[4] = {0, 0, 0, 30}, plan;
    if (rol == PL_CO) plan = PL_ESCORT;
    else { if (!(rol & PL_QU) && r->max >= 2) w[0] = r->wAmbush; if (!(rol & PL_CO) && !mage) w[1] = r->wRitual; if (!(rol & PL_HE)) w[2] = 50; plan = (int)PlWeigh(r, kP, w, 4); if (!plan) plan = PL_PATROL; }
    if (plan == PL_AMBUSH) { const int n0 = r->n; int sq = r->n >= 3 && PlPct(r, r->sq3Pct) ? 3 : 2; if (r->n < sq) r->n = sq; for (int i = 0; i < sq; ++i) PlAdd(o, PlNinja(r, o)); if (o->n < 2) { o->n = 0; r->n = n0; plan = PL_PATROL; } }   // never a lone ninja
    if (plan == PL_RITUAL && !PlAdd(o, PlCaster(r, reb && !old ? 75 : old && !reb ? 25 : 50))) plan = PL_PATROL;
    const int first = o->n; int one = 0;
    for (int g = 0; o->n < r->n && g < 12; ++g) { const int k = o->n - first; unsigned c;
        if (plan == PL_PATROL) c = !k ? PL_FR | PL_HE : k & 1 ? PL_FR : PL_HE; else if (plan == PL_VANGUARD) c = k ? PL_FR : PL_HE; else c = k & 1 ? PL_FR : PL_HE;
        if (!PlAdd(o, PlSoldier(r, c, hasFac ? &fac : 0))) break;
        if (!one) {   // whoever comes is one unit
             memset(&fac, 0, sizeof fac); PlPut(&fac, kPlType[PlFind(o->a[o->n - 1])].name); hasFac = one = 1; } }
    if (weak) {   // the captain takes the place of a plain soldier, or of the second heavy one: the plan keeps its heavy man
        int at = -1, heavy = 0, strong = 0; for (int i = first; i < o->n; ++i) { const int t = PlFind(o->a[i]), h = PlCls(t) == 3; strong |= kPlType[t].hp >= PL_CAPTAIN; heavy += h; if (!h) at = i; else if (at < 0 && (heavy > 1 || plan == PL_PATROL || plan == PL_AMBUSH)) at = i; }
        if (at >= 0 && !strong) { PlSet f = {{0, 0}}; PlPut(&f, kPlType[PlFind(o->a[at])].name); uint32_t t = PlAny(r, PL_FR | PL_HE, PL_CAPTAIN, PL_BIG - 1, &f, 0, 0); if (!t && (own.b[0] | own.b[1])) t = PlAny(r, PL_FR | PL_HE, PL_CAPTAIN, PL_BIG - 1, &own, 0, 0); if (!t && (ally.b[0] | ally.b[1])) t = PlAny(r, PL_FR | PL_HE, PL_CAPTAIN, PL_BIG - 1, &ally, 0, 0); if (!t) t = PlAny(r, PL_FR | PL_HE, PL_CAPTAIN, PL_BIG - 1, 0, 0, 0); if (t && !AddBlocked(t)) o->a[at] = t; } }
    o->plan = plan;
}
// ---- yokai: the known brutal combinations (players' stories, Nioh 1 to 3). big + small; a group that has the one gets the other, and more of the small ones ----
typedef struct { const char* name; uint8_t big, small[3], nsmall, trig[3], ntrig, alone, with, ranged; } PlSig;   // alone / with = how many small ones without / with a new big one; trig = also for a group of these; ranged = the variants that shoot first
#define PL_NSIG 28
static const PlSig kPlSig[PL_NSIG] = {
    {"Seance", PN_FLYING_BOLT, {PN_ONI_BI}, 1, {0}, 0, 3, 2, 0},                          // the bolt stuns you for the lights
    {"Snare", PN_IPPON_DATARA, {PN_KARAKASA_UMBRELLA}, 1, {0}, 0, 2, 2, 0},              // the umbrellas hold you where he lands
    {"Undertow", PN_YOKI, {PN_LESSER_UMI_BOZU}, 1, {PN_GAKI, PN_THORNED_GAKI}, 2, 2, 2, 0},
    {"Crossfire", PN_UBUME, {PN_SKELETON_WARRIOR}, 1, {0}, 0, 2, 2, 1},
    {"One Eye", PN_ONE_EYED_ONI, {PN_ONE_EYED_IMP}, 1, {0}, 0, 3, 3, 0},
    {"River Raid", PN_GARAPPA, {PN_KAPPA, PN_RED_KAPPA, PN_FUKU_KAPPA}, 3, {0}, 0, 2, 2, 0},
    {"Graveyard", PN_MAGATSU_WARRIOR, {PN_SKELETON_WARRIOR}, 1, {0}, 0, 2, 2, 0},
    // both DLCs (the audit of 2026-12-23): the game itself puts Tesso and Akaname together
    {"Filth", PN_TESSO, {PN_AKANAME}, 1, {0}, 0, 2, 2, 0},
    {"Siege", PN_DORONYUDO, {PN_TAKUROBI}, 1, {0}, 0, 2, 2, 0},
    {"Oil and Fire", PN_ABURA_SUMASHI, {PN_ONI_BI}, 1, {0}, 0, 3, 2, 0},
    // 2026-12-24: so that no kind of group has only one answer. Most of them are pairs the game itself likes (number = its groups with both)
    {"Tide Wall", PN_NURE_ONNA, {PN_BAKEGANI}, 1, {PN_KAPPA, PN_LESSER_UMI_BOZU, PN_FUKU_KAPPA}, 3, 2, 1, 0},             // 7: shells in front, she shoots over them
    {"Shell and Sting", PN_BAKEGANI, {PN_CRUCIBLE_WASP}, 1, {0}, 0, 3, 2, 0},                               // 15: poison while you cannot get past the shell
    {"Sandstorm", PN_SUNAKAKE_BABA, {PN_CRUCIBLE_WASP}, 1, {0}, 0, 3, 2, 0},                                // 6: blind and stung
    {"Echo Hunt", PN_NOZUCHI, {PN_YAMABIKO}, 1, {0}, 0, 2, 2, 0},                                           // 8: he rolls at you, the echoes throw
    {"Toad Pond", PN_GAMATSUKI, {PN_LESSER_UMI_BOZU}, 1, {0}, 0, 2, 2, 0},                                  // 8
    {"Bone Well", PN_KYOKOTSU, {PN_SKELETON_WARRIOR}, 1, {0}, 0, 2, 2, 0},                                  // 11: he slips behind you, they hold the front
    {"Burning Road", PN_WHEELMONK, {PN_ONI_BI, PN_RED_KAPPA}, 2, {0}, 0, 2, 2, 0},                          // 7 and 4: held or burning when the wheel comes
    {"Two Brothers", PN_YOKI, {PN_NINJA_YOKI}, 1, {0}, 0, 1, 1, 0},                                         // 9: the strong one and the fast one
    {"Ogre Feast", PN_ONE_EYED_ONI, {PN_THORNED_GAKI, PN_GAKI}, 2, {0}, 0, 2, 2, 0},                        // 3
    {"False Faces", PN_SHUNOBON, {PN_THORNED_GAKI, PN_GAKI}, 2, {0}, 0, 2, 2, 0},                           // 18 and 15: frightened, then swarmed
    {"Tall Tale", PN_MIKOSHI_NYUDO, {PN_SHUNOBON, PN_KARAKASA_UMBRELLA}, 2, {0}, 0, 2, 2, 0},               // the parade that makes you look up
    {"Frozen Court", PN_TSURARA_ONNA, {PN_ONE_EYED_IMP}, 1, {PN_SNOWCLOPS}, 1, 2, 2, 0},
    {"Hag and Hound", PN_YAMAINU, {PN_YAMANBA}, 1, {PN_WAIRA}, 1, 1, 1, 0},
    {"Gone Wrong", PN_ABERRANT_SOLDIER, {PN_SPIDER}, 1, {0}, 0, 2, 2, 0},                                    // 4: what the alchemists made
    {"Pickaxe Gang", PN_DWELLER, {PN_SHUNOBON}, 1, {0}, 0, 2, 2, 0},                                        // 14
    {"Drowned", PN_UBUME, {PN_LESSER_UMI_BOZU, PN_FUKU_KAPPA}, 2, {0}, 0, 2, 2, 0},                          // she screams from behind while they pull at you
    {"Web", PN_NINJA_YOKI, {PN_SPIDER}, 1, {0}, 0, 2, 2, 0},                                                // 5: slowed by the web, he is on you
    {"Stone Throwers", PN_ENKI, {PN_YAMABIKO}, 1, {0}, 0, 2, 2, 0}};                                        // the monkey leaps where the stones land
static int PlSigTry(PlReq* r, PlOut* o, int si, const PlSet* have, int room) {   // 1 = o holds it
    const PlSig* s = &kPlSig[si]; PlSet sm = {{0, 0}}, b = {{0, 0}}; int hs = 0; const int hb = PlHas(have, s->big); PlPut(&b, s->big);
    for (int i = 0; i < s->nsmall; ++i) if (PlHas(have, s->small[i])) { PlPut(&sm, s->small[i]); hs = 1; }
    if (!hs) for (int i = 0; i < s->nsmall; ++i) PlPut(&sm, s->small[i]);
    if (!hb + !hs > room) return 0;
    int cap = r->n + 1, ns = hb ? s->alone : s->with; if (cap > PL_MAXA) cap = PL_MAXA;
    PlOut t; memset(&t, 0, sizeof t); if (!hb && !PlAdd(&t, PlAny(r, PL_ALLC, 0, 0, &b, 0, 0))) return 0;   // no big one to be had (Garappa without the DLC)
    if (ns > cap - t.n) ns = cap - t.n;
    for (int i = 0; i < ns; ++i) { uint32_t k = s->ranged ? PlAny(r, PL_CO, 0, PL_BIG - 1, &sm, 0, 0) : 0; if (!k) k = PlAny(r, PL_ALLC, 0, PL_BIG - 1, &sm, 0, 0); if (!PlAdd(&t, k)) return 0;
        if (!i) { memset(&sm, 0, sizeof sm); PlPut(&sm, kPlType[PlFind(k)].name); } }   // all small ones of one name
    t.plan = PL_SIG; t.sig = si + 1; *o = t; return 1;
}
static int PlSigMatch(const PlSig* s, const PlSet* have) { int m = PlHas(have, s->big); for (int i = 0; i < s->nsmall; ++i) m |= PlHas(have, s->small[i]); for (int i = 0; i < s->ntrig; ++i) m |= PlHas(have, s->trig[i]); return m; }
static int PlNames(const PlReq* r, PlSet* have) {   // how many different yokai the group has; a character the table does not know counts as one of its own
    int n = 0; memset(have, 0, sizeof *have); for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0) { ++n; continue; } if (kPlType[t].human || PlHas(have, kPlType[t].name)) continue; PlPut(have, kPlType[t].name); ++n; } return n; }
// one more for the group, once the plan has its new kind: more of their own small ones; is there none we may add (somebody of the blacklist, or only big ones), a small one of the plan's new kinds or another
// small one of the family; a big one of their own once. Never two of the same big one
static uint32_t PlMore(PlReq* r, const PlOut* o, const PlSet* have, const uint8_t* fam, int room) {
    uint32_t nat[PL_NATS], k, sm = 0; for (int i = 0; i < r->nnat; ++i) nat[i] = r->nat[i].key; int big = 0; PlSet now = *have; for (int i = 0; i < o->n; ++i) { const PlType* t = &kPlType[PlFind(o->a[i])]; if (t->hp >= PL_BIG) big = 1; else sm = t->key; if (!PlHas(&now, t->name)) { PlPut(&now, t->name); --room; } }
    const PlSel small = {PL_FR | PL_QU, 0, 0, PL_BIG - 1, have, 0, 0}, mid = {PL_ALLC, 0, 0, PL_BIG - 1, have, 0, 0}, all = {PL_ALLC, 0, 0, 0, have, 0, 0};
    if ((k = PlFrom(r, nat, r->nnat, &small)) || (k = PlPick(r, &small)) || (k = PlFrom(r, nat, r->nnat, &mid)) || (k = PlPick(r, &mid))) return k;
    if (room > 0 && !(sm && PlPct(r, 50)) && (k = PlKin(r, fam, PL_FR | PL_QU | PL_CO, 0, PL_BIG - 1, &now, 0))) return k;
    if (sm) return sm; if (!big && ((k = PlFrom(r, nat, r->nnat, &all)) || (k = PlPick(r, &all)))) return k;
    return (k = PlKin(r, fam, PL_FR | PL_QU | PL_CO, 0, PL_BIG - 1, &now, 0)) ? k : PlAny(r, PL_FR | PL_QU, 0, PL_BIG - 1, 0, &now, 0);   // no more room for a new kind, and nobody of theirs may come: one new kind all the same
}
static uint32_t PlBrute(PlReq* r, const uint8_t* fam, int hi, const PlSet* only, const PlSet* ban) {   // of the family if it has one; not the same as a big one that comes already
    const PlSel s = {PL_HE, PL_F_SOFT, PL_BIG, hi, only, ban, fam}; const uint32_t k = PlPick(r, &s); return k ? k : PlAny(r, PL_HE, PL_BIG, hi, only, ban, PL_F_SOFT); }
static int PlCheap(const PlReq* r, const PlOut* o) {   // cheap enough for a brute? The average of those of the group we know counts for all of it
    int64_t n = 0, s = 0; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0) continue; n += r->nat[i].n; s += (int64_t)r->nat[i].n * kPlType[t].hp; }
    if (n < 1 || r->size < 2 || r->size + o->n < 3) return 0;   // one enemy alone gets his two and no brute on top (2026-12-24: a lone wasp had called four, 30 times its own strength)
    int64_t all = s * r->size / n; for (int i = 0; i < o->n; ++i) all += kPlType[PlFind(o->a[i])].hp;
    return all <= (int64_t)PL_CHEAP * (r->size + o->n);
}
// how well every other yokai fits this group: a family shared 1, put there by the game itself 1. 0 = he does not belong. A group nobody knows takes anybody, and the next
// ones belong to him (o)
static void PlFamily(const PlReq* r, const PlOut* o, uint8_t* w) {
    unsigned f = 0; uint64_t m[2] = {0, 0}; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0 || kPlType[t].human) continue; const int q = kPlType[t].name; f |= kPlFam[q]; m[0] |= kPlMate[q][0]; m[1] |= kPlMate[q][1]; }
    if (!f && !m[0] && !m[1]) for (int i = 0; i < o->n; ++i) { const int q = kPlType[PlFind(o->a[i])].name; f |= kPlFam[q]; m[0] |= kPlMate[q][0]; m[1] |= kPlMate[q][1]; }
    int any = 0; for (int i = 0; i < PL_NNAME; ++i) any |= w[i] = (uint8_t)(((kPlFam[i] & f) != 0) + (int)(m[i >> 6] >> (i & 63) & 1u)); for (int i = 0; i < PL_NNAME; ++i) if (!w[i] && r->here[i >> 6] >> (i & 63) & 1u) w[i] = 1;   /* he lives right here: he belongs, whatever his family */ if (!any) memset(w, 1, PL_NNAME); }
// which of the recipes that fit: the one whose missing half belongs to this stretch of land (region.h)
static int PlSigFit(const PlReq* r, int si, const PlSet* have) { const PlSig* s = &kPlSig[si]; int hs = 0, b = 0; for (int k = 0; k < s->nsmall; ++k) { hs |= PlHas(have, s->small[k]); if (r->rw[s->small[k]] > b) b = r->rw[s->small[k]]; } if (!PlHas(have, s->big) && (hs || r->rw[s->big] > b)) b = r->rw[s->big]; return b ? b : 1; }
static int PlSigPick(PlReq* r, const int* m, int nm, const PlSet* have) { int w[PL_NSIG], tot = 0; for (int i = 0; i < nm; ++i) tot += w[i] = PlSigFit(r, m[i], have); int x = (int)(PlR(r) % (uint32_t)tot); for (int i = 0; i < nm; ++i) { if (x < w[i]) return i; x -= w[i]; } return 0; }
static void PlYokai(PlReq* r, PlOut* o, unsigned rol) {
    uint8_t fam[PL_NNAME]; PlFamily(r, o, fam);
    PlSet have; const int lim = r->base ? PL_LIM_BASE : PL_LIM, names = PlNames(r, &have), room = lim - names;
    if (PlPct(r, r->sigPct)) { int m[PL_NSIG], nm = 0; for (int i = 0; i < PL_NSIG; ++i) if (PlSigMatch(&kPlSig[i], &have)) m[nm++] = i;
        if (r->rw[0]) { int k = 0; for (int i = 0; i < nm; ++i) if (PlSigFit(r, m[i], &have) >= RG_HOME) m[k++] = m[i]; if (k || !PlPct(r, 40)) nm = k; }   // a recipe whose other half is not at home here is the exception
        if (nm < 3 && r->sigPct < 100 && !PlPct(r, nm == 1 ? 55 : 80)) nm = 0;   // a group with one recipe only gets it less often, or it would be the answer you expect
        while (nm) { const int k = PlSigPick(r, m, nm, &have); if (PlSigTry(r, o, m[k], &have, room)) { PlFamily(r, o, fam); while (o->n < r->n && PlAdd(o, PlMore(r, o, &have, fam, room))) {} return; } m[k] = m[--nm]; } }   // a base that is due more than the recipe holds: more of its own
    int p[4], np = 0; if (room > 0) { p[np++] = PL_KIN;  if (!(rol & PL_HE)) p[np++] = rol == PL_CO ? PL_GUARD : PL_ALPHA; if (!(rol & PL_QU) && (rol & (PL_HE | PL_CO))) p[np++] = PL_PACK; if (!(rol & PL_CO)) p[np++] = PL_HEX; }
    int plan = PL_SWARM; uint32_t fresh = 0; const int hi = r->size < 3 ? PL_GIANT - 1 : 0;   // one or two enemies get no giant
    for (int pass = 0; pass < 2 && !fresh; ++pass) { int q[4], m = np; memcpy(q, p, sizeof q);   // a plan whose man the family has not got makes way for another one; only then somebody from outside
        while (m && !fresh) { int k = 0; { int w[4], tot = 0; for (int i = 0; i < m; ++i) { const PlSel s = {q[i] == PL_PACK ? PL_QU : q[i] == PL_HEX ? PL_CO : q[i] == PL_KIN ? PL_FR | PL_QU | PL_CO : PL_HE, q[i] == PL_GUARD ? PL_F_SOFT : 0, 0, q[i] == PL_PACK || q[i] == PL_KIN ? PL_BIG - 1 : hi, 0, &have, pass ? 0 : fam}; w[i] = 2 + PlBest(r, 0, 0, &s); tot += w[i]; }   // the plan whose man lives here comes more often
                int x = (int)(PlR(r) % (uint32_t)tot); while (k < m - 1 && x >= w[k]) x -= w[k++]; }
            plan = q[k]; q[k] = q[--m]; const unsigned cls = plan == PL_PACK ? PL_QU : plan == PL_HEX ? PL_CO : plan == PL_KIN ? PL_FR | PL_QU | PL_CO : PL_HE, no = plan == PL_GUARD ? PL_F_SOFT : 0; const int top = plan == PL_PACK || plan == PL_KIN ? PL_BIG - 1 : hi;
            fresh = pass ? PlAny(r, cls, 0, top, 0, &have, no) : PlKin(r, fam, cls, 0, top, &have, no); if (!PlAdd(o, fresh)) fresh = 0; } }
    if (!fresh) plan = PL_SWARM;
    PlFamily(r, o, fam);
    if (fresh && plan != PL_PACK && o->n < r->n && room > 1 && PlPct(r, r->brute && kPlType[PlFind(fresh)].hp < PL_BIG && PlCheap(r, o) ? PL_SECOND / 3 : PL_SECOND)) {   // (a cheap fight keeps the place for a brute)   // a second one of the family, who does what nobody does yet
        PlSet no = have; PlPut(&no, kPlType[PlFind(fresh)].name); const unsigned miss = (PL_FR | PL_QU | PL_CO) & ~(rol | 1u << PlCls(PlFind(fresh)));
        uint32_t k = miss ? PlKin(r, fam, miss, 0, PL_BIG - 1, &no, 0) : 0; if (!k) k = PlKin(r, fam, PL_FR | PL_QU | PL_CO, 0, PL_BIG - 1, &no, 0); PlAdd(o, k); }
    while (o->n < r->n && PlAdd(o, plan == PL_PACK ? fresh : PlMore(r, o, &have, fam, room))) {}
    o->plan = plan;
    if (r->brute && o->n && o->n < PL_MAXA && PlCheap(r, o)) { PlSet now = have, bigs = {{0, 0}}; int nn = names, top = 0; for (int i = 0; i < o->n; ++i) { if (kPlType[PlFind(o->a[i])].hp > top) top = kPlType[PlFind(o->a[i])].hp; const int q = kPlType[PlFind(o->a[i])].name; if (kPlType[PlFind(o->a[i])].hp >= PL_BIG) PlPut(&bigs, q); if (!PlHas(&now, q)) { PlPut(&now, q); ++nn; } }
        for (int i = 0; i < r->nnat; ++i) { const int q = PlFind(r->nat[i].key); if (q >= 0 && !kPlType[q].human && kPlType[q].hp > top) top = kPlType[q].hp; }
        const int two = PlPct(r, PL_BRUTE2) && r->size >= 3;   // always asked, so a code gives the same whoever stands there
        if ((top < PL_BIG || two) && top < PL_GIANT && PlAdd(o, PlBrute(r, fam, top >= PL_BIG || r->size < 3 ? PL_GIANT - 1 : 0, nn < lim ? 0 : &now, &bigs))) o->brute = 1; }   // a giant is never one of two big ones
}
// who of the event comes late. Nobody is taken out of the event: the big one waits, or two small ones come on top
static void PlLate(PlReq* r, PlOut* o) {
    if (r->base || !o->n || !PlPct(r, r->latePct)) return;
    if (o->brute) { o->late = 1; return; }
    if (r->human) {
        if (o->plan == PL_AMBUSH) { int k = 0; while (k < o->n && ElIsNinja(o->a[k])) ++k; if (k == o->n) o->late = k; return; }   // the whole squad drops in on a fight that is half won
        if (o->plan != PL_VANGUARD && o->plan != PL_PATROL) return;
        PlSet f = {{0, 0}}; PlPut(&f, kPlType[PlFind(o->a[0])].name); for (int i = 0; i < 2; ++i) if (PlAdd(o, PlSoldier(r, i ? PL_HE : PL_FR, &f))) ++o->late; return; }
    const int big = kPlType[PlFind(o->a[0])].hp >= 2000 && (o->sig || o->plan == PL_ALPHA || o->plan == PL_GUARD || o->plan == PL_HEX);
    if (big && o->n > 1) { const uint32_t k = o->a[0]; for (int i = 1; i < o->n; ++i) o->a[i - 1] = o->a[i]; o->a[o->n - 1] = k; o->late = 1; return; }
    PlSet f = {{0, 0}}; PlPut(&f, kPlType[PlFind(o->a[o->n - 1])].name); for (int i = 0; i < 2; ++i) if (PlAdd(o, PlAny(r, PL_ALLC, 0, PL_BIG - 1, &f, 0, 0))) ++o->late;
}
static void PlRun(PlReq* r, PlOut* o) {
    memset(o, 0, sizeof *o); if (r->n > r->max) r->n = r->max; if (r->n > PL_MAXA - 1) r->n = PL_MAXA - 1; if (r->n < 1) return; if (r->nnat > PL_NATS) r->nnat = PL_NATS;
    unsigned rol = 0; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); rol |= 1u << (t >= 0 ? PlCls(t) : r->nat[i].cls & 3); }
    if (r->human) PlHuman(r, o, rol); else PlYokai(r, o, rol);
    PlLate(r, o); if (!o->n) o->plan = PL_NONE;
}
// ---- where they stand: heavy ones between the player and the group, casters and shooters behind it, quick ones at its sides, the others in between ----
// angle around the centre of the group: 0 = the far side from the player, 180 = towards him. dist = player to centre in cm: with the 8.5 m ring nobody is planned closer than 25 m to
// the player, so the front is used from 35 m on and the sides from 15 m. The real spot stays the scatter's choice: walkable ground, no roof, apart from everybody.
#define PL_FRONT_CM 3500.0f
static void PlAngles(const uint32_t* a, int n, float dist, float* ang) {
    static const float kW[4][4] = {{130, -130, 150, -150}, {95, -95, 75, -75}, {0, 30, -30, 55}, {180, 155, -155, 135}}; const float lim = dist >= PL_FRONT_CM ? 180.0f : dist >= 1500.0f ? 100.0f : 70.0f; int c[4] = {0, 0, 0, 0};
    for (int k = 0; k < n; ++k) { const int t = PlFind(a[k]), z = t >= 0 ? PlCls(t) : 0; float w = kW[z][c[z]++ & 3]; if (w > lim) w = lim; if (w < -lim) w = -lim; ang[k] = w;
        int ok = 0; for (int pass = 0; pass < 2 && !ok; ++pass) for (int s = 0; s < 60 && !ok; ++s) { float x = w + (s & 1 ? -1.0f : 1.0f) * (pass ? 5.0f : 10.0f) * (float)((s + 1) / 2); if (lim >= 180.0f) { if (x > 180.0f) x -= 360.0f; if (x < -180.0f) x += 360.0f; } else if (x > lim || x < -lim) continue;
            ok = 1; for (int j = 0; j < k && ok; ++j) { float d = fabsf(x - ang[j]); if (d > 180.0f) d = 360.0f - d; ok = d >= (pass ? 13.0f : 19.0f); } if (ok) ang[k] = x; } }   // 20 degrees apart = 3 m; a full event close to you: 2 m
}
// "Ambush: 2x Ninja, Rogue", "Alpha: 2x Gaki + LATER: Enki"
static void PlSay(const PlOut* o, char* out, int cap) {
    int w = snprintf(out, (size_t)cap, "%s", o->sig ? kPlSig[o->sig - 1].name : kPlPlan[o->plan]);
    for (int part = 0; part < 2; ++part) { const int a = part ? o->n - o->late : 0, b = part ? o->n : o->n - o->late; if (part && a < b && w < cap - 1) w += snprintf(out + w, (size_t)(cap - w), " + LATER");
        for (int i = a, c = 0; i < b && w < cap - 1; ++i) { const int nm = kPlType[PlFind(o->a[i])].name, br = o->brute && i == o->n - 1; int n = 0, before = 0;
            for (int j = a; j < b; ++j) if (kPlType[PlFind(o->a[j])].name == nm && (o->brute && j == o->n - 1) == br) { ++n; before |= j < i; }
            if (before) continue; char q[16] = ""; if (n > 1) snprintf(q, sizeof q, "%dx ", n); w += snprintf(out + w, (size_t)(cap - w), "%s%s%s%s", c++ ? ", " : ": ", br ? "BRUTE " : "", q, kPlName[nm]); } }
}
