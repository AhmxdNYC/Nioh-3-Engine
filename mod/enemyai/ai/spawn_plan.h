// spawn_plan.h - encounter plans (user 2026-12-23): what an add event brings. One plan per group and event, the answer to what the group lacks, so the adds never
// feel like a random mix and the player can learn the method. Used by the live rules (elite.h) AND by the spawn codes (spawn_seed.h): one code, so both follow the same rules.
//   HUMAN  Ambush    nobody quick          2 ninjas (3: sq3Pct %), never one
//          Ritual    nobody controls       1 mage or alchemist + a heavy bodyguard; never in a camp that has a caster
//          Vanguard  nobody heavy          1 heavy + soldiers of his faction
//          Escort    only mages / archers  bodyguards, no other caster
//          Patrol    nothing missing       a small unit of one faction
//          a camp whose soldiers are all weak gets one of the added soldiers as a captain (base HP 1900+)
//   YOKAI  Alpha     small ones, no leader 1 heavy + small ones of the family
//          Pack      slow or ranged ones   2-3 quick yokai, each another one
//          Guard     only ranged ones      1 heavy + others of the family
//          Hex       nobody controls       1 that controls + others of the family
//          Swarm     nobody new can come: more of what is there
//   BRUTE  one extra big yokai (base HP 3000+) on top of a cheap fight (average base HP 2000 or less, 3 or more enemies); as the second big one only PL_BRUTE2 %
//   LATE       in latePct % of the field events part of the event comes only when half of the fight is dead (late_wave.h), with the game's own wave entrance: the big one
//              (brute, leader, big half of a signature group), or two more of the plan's kind on top; humans: the ninja squad, or two more soldiers of the faction
//   VARIETY (user 2026-12-28 22:55: "way way too many gaki .. too many of the same enemy .. There's enough variety in the game .. it makes sense to have the same enemy spammed a bit if that's the theme but not as
//          general adds"): before, 40 of 100 added yokai were of a kind the group had itself, and 45 of 100 events brought the same one twice. Now every place of an event is another kind, of the family, first whoever does
//          what nobody there does yet; never one the group has already, and none that stands all over this stretch of land (PlReq.glut). What looks alike counts as one kind (PlLook: Gaki and Thorned Gaki). Two alike come only with
//          a recipe that is about a swarm (PlSig.swarm), and with nobody else to be had. Soldiers of one name are different soldiers
//   SIGNATURE  the known brutal combinations (Seance, Snare, ...): in sigPct % of the events of a group that has one half of it
//          Kin       always possible       1-2 other small ones of their family
//   FAMILY  (user 2026-12-24: "No adds should feel random and without intent or design ... players shouldn't be able to say 'oh a wasp, that means the add will be xyz'")
//          a new yokai is of the family of somebody in the group (Water, Undead, Fire, Ice, Oni, Mountain, Parade, Vermin, Made: kPlFam), or the game itself puts the two together (kPlMate); both
//          = twice as likely. The plan says WHAT the group needs, the family WHO of those belongs here. Soldiers come from the group's own faction or from those who stand with it (kPlAlly); mages go with the old armies (3 of 5), alchemists
//          with the rebels (4 of 5). Who of several fitting ones comes is a matter of the place (region.h, rw).
// An enemy is chosen by NAME first, then one of his variants, so a soldier with 40 variants is not 40 times as likely. Half the time from the area, half the time from the whole game.
// Pure logic: no game access, no statics, any thread. Data: spawn_seed_gen.h (tools/gen_spawn_seed.py). Tests: tests/ai/spawn_plan_test.c.
#pragma once
#include "region.h"
#define PL_MAXA 8
#define PL_NATS 32
#define PL_LIM 3          // READABILITY (user 2026-12-29 00:24: "go back to 3 types max"): kinds in an encounter, the group's own counted; a group with three of its own gets more of them
#define PL_NOLD 16
#define PL_NSIG 53        // recipes of the yokai (kPlSig); those of the humans are numbered after them (kPlBand)
#define PL_COPY 5        // so many events in a hundred bring one more of the game's own there ("20%ish vanilla copies"), but nobody there is plenty of (glut); with those of the groups that have three kinds themselves it is about 20 % of all adds
#define PL_BIG 3000       // base HP of a brute; a human soldier with that much (three odd Rebel keys) is nobody's plain soldier and never comes
#define PL_GIANT 5000     // Doronyudo: together with a second big one it would be a very long fight
#define PL_CHEAP 2000     // average base HP of a fight that gets one
#define PL_BRUTE2 30      // the brute would be the second big yokai of the fight: only so many times in a hundred
#define PL_DLCW 8         // weight of a kind only the DLCs have, wherever somebody is picked from the whole game (user 2026-12-26: "incorporate dlc enemies into base game too as much as possible"; 3 before). What fits is asked first, as for all others
#define PL_DLCWH 3        // the same for soldiers: a faction is a handful of names, more would make every hired band one of Black Knights
#define PL_FAMW 8         // one of the family, or a pair of the game, against 1 for somebody who only lives near by (2026-12-26: 37 of 100 guests had been such neighbours, whom region.h favours: a Gaki beside a lone Kappa; now 15)
#define PL_OWNFAC 60      // soldiers: so many times in a hundred the group's own faction, else one that stands with it
#define PL_CAPTAIN 1900   // base HP of the captain a camp gets when all its soldiers have PL_WEAK or less
#define PL_WEAK 1100
enum { PL_NONE, PL_AMBUSH, PL_RITUAL, PL_VANGUARD, PL_ESCORT, PL_PATROL, PL_ALPHA, PL_PACK, PL_GUARD, PL_HEX, PL_SWARM, PL_KIN, PL_SIG, PL_GARR, PL_HAND, PL_N };   // PL_HAND: written by hand (world_hand.h)
static const char* const kPlPlan[PL_N] = {"none", "Ambush", "Ritual", "Vanguard", "Escort", "Patrol", "Alpha", "Pack", "Guard", "Hex", "Swarm", "Kin", "Signature", "Garrison", "By hand"};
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
    int gaunt;   // a wave of a crucible: the family of the whole fight + 1. Its people come first, and no limit to the kinds
    int nw[EL_NNINJA];                   // weight of each ninja type, 0 = not allowed
    uint64_t here[2];                    // the kinds the game itself puts within RG_NATIVE
    uint8_t rw[PL_NNAME];                // region.h: the weight of each kind at this place; 0 = 1
    uint8_t no[PL_NOLD]; int nno;        // recipes (sig) that shall not come: those met last, or those of the neighbours in a world code
    uint32_t theme;                      // bases: a number of the place, the same after every rest; it chooses the garrison. 0 = none
    uint64_t glut[2];                    // kinds there are enough of around here (spawn_seed.h SdGlut): nobody adds more of them
    const uint32_t* men; const int* nmen;   // PlHuman: the soldiers who come already, nobody twice
    uint8_t dw[PL_NNAME];                // PlRun: PL_DLCW for a kind only the DLCs have, else 1
} PlReq;
typedef struct { int plan, sig, theme, n, brute, late; uint32_t a[PL_MAXA]; } PlOut;   // sig = the recipe: index of kPlSig + 1, PL_NSIG + index of kPlBand + 1; theme: PlTheme; brute 1 = the last one is the brute; late = so many of the last ones come later
typedef struct { uint64_t b[2]; } PlSet;                  // names
typedef struct { unsigned cls, no; int lo, hi; const PlSet *only, *ban; const uint8_t* w; unsigned tr; } PlSel;   // classes, flags he must not have, base HP from .. to (0 = no limit), names; w = weight of each name (0 = not him), none = all alike; tr = tiers as bits, 0 = any
_Static_assert(PL_NNAME <= 128, "PlSet");
static void PlPut(PlSet* s, int name) { s->b[name >> 6] |= 1ull << (name & 63); }
static int PlHas(const PlSet* s, int name) { return (int)(s->b[name >> 6] >> (name & 63) & 1u); }
// how dangerous a yokai is in a fight, by the user himself (2026-12-29 08:02), not by role or health: MAIN = the one you watch, one or two of a fight; PAIR = dangerous in twos; SUPPORT = makes the others worse; FILLER = only behind others
enum { PL_FILLER, PL_SUPPORT, PL_PAIR, PL_MAIN, PL_TF = 1, PL_TS = 2, PL_TP = 4, PL_TM = 8 };
static const uint8_t kPlTier[PL_NNAME] = {
    [PN_YOKI] = 3, [PN_YASHA] = 3, [PN_ENKI] = 3, [PN_ONE_EYED_ONI] = 3, [PN_SNOWCLOPS] = 3, [PN_IPPON_DATARA] = 3, [PN_ITSUMADE] = 3, [PN_KARASU_TENGU] = 3, [PN_NOZUCHI] = 3, [PN_YAGYO_SOLDIER] = 3, [PN_SENTRY] = 3, [PN_MAGATSU_WARRIOR] = 3,
    [PN_MIKOSHI_NYUDO] = 3, [PN_WAIRA] = 3, [PN_YAMAINU] = 3, [PN_GARAPPA] = 3, [PN_DORONYUDO] = 3, [PN_TESSO] = 3, [PN_GAKI_CHIEF] = 3, [PN_JAILER_ONI] = 3,
    [PN_NINJA_YOKI] = 2, [PN_KONAKI_JIJI] = 2, [PN_THORNED_GAKI] = 2, [PN_YAMANBA] = 2, [PN_DWELLER] = 2, [PN_WHEELMONK] = 2, [PN_KAPPA] = 2, [PN_RED_KAPPA] = 2, [PN_FUKU_KAPPA] = 2, [PN_SKELETON_WARRIOR] = 2, [PN_KYOKOTSU] = 2,
    [PN_SHUNOBON] = 1, [PN_NURE_ONNA] = 1, [PN_TSURARA_ONNA] = 1, [PN_UBUME] = 1, [PN_SUNAKAKE_BABA] = 1, [PN_TAKUROBI] = 1, [PN_ABURA_SUMASHI] = 1, [PN_ABERRANT_SOLDIER] = 1, [PN_BAKEGANI] = 1, [PN_YAMABIKO] = 1, [PN_SPIDER] = 1, [PN_GAMATSUKI] = 1,
    [PN_KOROKA] = 1, [PN_AKANAME] = 1, [PN_KARAKASA_UMBRELLA] = 1, [PN_FLYING_BOLT] = 1, [PN_BIWA_BOKU_BOKU] = 1 };   // the rest: One-eyed Imp, Oni-bi, Crucible Wasp, Lesser Umi-bozu, Gaki, Grudge Spirit, Wild Dog
// what the player sees as the same enemy
static int PlLook(int name) { return name == PN_THORNED_GAKI || name == PN_GAKI_CHIEF ? PN_GAKI : name; }
#define PL_LOOKS 1
static void PlPutLook(PlSet* s, int name) { PlPut(s, name); if (PlLook(name) == PN_GAKI) { PlPut(s, PN_GAKI); PlPut(s, PN_THORNED_GAKI); PlPut(s, PN_GAKI_CHIEF); } }
static void PlLooks(PlSet* s) { for (int i = 0; i < PL_NNAME; ++i) if (PlHas(s, i)) PlPutLook(s, i); }
static int PlFind(uint32_t key) { int a = 0, b = PL_NTYPE - 1; while (a <= b) { const int m = (a + b) / 2; if (kPlType[m].key == key) return m; if (kPlType[m].key < key) a = m + 1; else b = m - 1; } return -1; }
// the class for the plans: a yokai's role says how he fights, his HP whether he carries a group. A small "heavy" (Skeleton Warrior 700) is a front fighter, a big front fighter (Yasha 3600) is a heavy.
static int PlCls(int i) { const PlType* t = &kPlType[i]; if (t->human) return t->cls; return t->cls == 3 && t->hp < 2000 ? 0 : t->cls == 0 && t->hp >= PL_BIG ? 3 : t->cls; }
static int PlDw(const PlReq* r, int name) { return r->dw[name] ? r->dw[name] : 1; }
static uint32_t PlR(PlReq* r) { return r->rnd(r->st); }
static int PlPct(PlReq* r, int pct) { return (int)(PlR(r) % 100u) < pct; }
static int PlCan(const PlReq* r, int i, const PlSel* s) {
    if (i < 0) return 0; const PlType* t = &kPlType[i];
    if (BlHas(t->key) || !(t->fl & PL_F_ADD) || (t->fl & (PL_F_NINJA | PL_F_CASTER | s->no)) || t->human != r->human || (!t->human && r->glut[t->name >> 6] >> (t->name & 63) & 1u) || (!r->dlc && (t->fl & PL_F_DLC)) || N3DlcMaskShut(N3ChrDlcMask(t->key), r->shut)) return 0;
    if (s->tr && !t->human && !(s->tr >> kPlTier[t->name] & 1u)) return 0;
    if (!(s->cls >> PlCls(i) & 1u) || t->hp < s->lo || (s->hi && t->hp > s->hi)) return 0;
    if (t->human && r->men) for (int k = 0; k < *r->nmen; ++k) if (r->men[k] == t->key) return 0;
    return (!s->only || PlHas(s->only, t->name)) && (!s->w || s->w[t->name]) && (!s->ban || !PlHas(s->ban, t->name));
}
// one of the keys (keys 0 = every type of the whole game): the name first, each equally likely, then one of its variants
static int PlAt(const uint32_t* keys, int j) { return keys ? PlFind(keys[j]) : kPlType[j].fl & PL_F_ANY ? j : -1; }
static uint32_t PlFrom(PlReq* r, const uint32_t* keys, int nk, const PlSel* s) {
    PlSet nm = {{0, 0}}; int nn = 0, nv = 0, name = -1; const int N = keys ? nk : PL_NTYPE;
    for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); if (PlCan(r, i, s) && !PlHas(&nm, kPlType[i].name)) { PlPut(&nm, kPlType[i].name); ++nn; } }
    if (!nn) return 0;
    // a kind that only the DLCs have weighs PL_DLCW in the whole-game picks: there are few of them, and they shall be met everywhere (user 2026-12-23)
    int tot = 0;
#define PL_WT(i) ((keys ? 1 : PlDw(r, i)) * (s->w ? s->w[i] : 1) * (r->rw[i] ? r->rw[i] : 1))
    for (int i = 0; i < PL_NNAME; ++i) if (PlHas(&nm, i)) tot += PL_WT(i);
    int k = (int)(PlR(r) % (uint32_t)tot); for (int i = 0; i < PL_NNAME; ++i) if (PlHas(&nm, i)) { const int w = PL_WT(i); if (k < w) { name = i; break; } k -= w; }
    for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); nv += PlCan(r, i, s) && kPlType[i].name == name; }
    if (!nv) return 0;
    k = (int)(PlR(r) % (uint32_t)nv); for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); if (PlCan(r, i, s) && kPlType[i].name == name && !k--) return kPlType[i].key; }
    return 0;
}
static uint32_t PlPool(PlReq* r, const PlSel* s) { return r->np > 0 ? PlFrom(r, r->pool, r->np, s) : 0; }
static int PlBest(const PlReq* r, const uint32_t* keys, int nk, const PlSel* s) {   // the highest weight (region.h) among those who may come, 0 = nobody may
    int b = 0; const int N = keys ? nk : PL_NTYPE; for (int j = 0; j < N; ++j) { const int i = PlAt(keys, j); if (i < 0) continue; const int w = (r->rw[kPlType[i].name] ? r->rw[kPlType[i].name] : 1) * (keys ? 1 : PlDw(r, kPlType[i].name)); if (w > b && PlCan(r, i, s)) b = w; } return b; }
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
static uint32_t PlSoldier1(PlReq* r, unsigned cls, const PlSet* faction) {   // his class in the faction, any soldier of the faction, his class, any soldier
    uint32_t k = 0; if (faction) { k = PlAny(r, cls, 0, PL_BIG - 1, faction, 0, 0); if (!k) k = PlAny(r, PL_FR | PL_HE, 0, PL_BIG - 1, faction, 0, 0); }
    if (!k) k = PlAny(r, cls, 0, PL_BIG - 1, 0, 0, 0); return k ? k : PlAny(r, PL_FR | PL_HE, 0, PL_BIG - 1, 0, 0, 0); }
static uint32_t PlSoldier(PlReq* r, unsigned cls, const PlSet* faction) {   // another one of the faction before anybody else; the same one again only when the faction has no more
    const uint32_t* m = r->men; if (faction && m) { uint32_t k = PlAny(r, cls, 0, PL_BIG - 1, faction, 0, 0); if (!k) k = PlAny(r, PL_FR | PL_HE, 0, PL_BIG - 1, faction, 0, 0); if (k) return k; } r->men = 0; const uint32_t k = PlSoldier1(r, cls, faction); r->men = m; return k; }
// ---- humans: recipes (user 2026-12-26 13:31) and garrisons. A list of places in the order of who matters; a group that has one of trig gets it ----
enum { PW_OWN = 200, PW_NINJA, PW_MAGE, PW_ALCH, PW_CAP = 16 };   // instead of a name: the group's own faction, a ninja, a mage, an alchemist. cls | PW_CAP = a captain (base HP PL_CAPTAIN and more)
typedef struct { uint8_t who, cls; } PlSlot;
typedef struct { const char* name; uint8_t trig[5], ntrig; PlSlot s[5]; uint8_t ns; } PlBand;
#define PL_NFIELD 14      // the first ones: recipes of the open field, 3 places
#define PL_NBAND 24       // then the garrisons of bases, 5 places; who is left over is one of the last place
static const PlBand kPlBand[PL_NBAND] = {
    {"Rebel Command", {PN_REBEL_MEMBER, PN_REBEL_RONIN, PN_BLACK_KNIGHT}, 3, {{PW_ALCH, 0}, {PN_BLACK_KNIGHT, PL_FR | PL_HE}, {PN_REBEL_MEMBER, PL_FR}}, 3},
    {"Powder and Steel", {PN_REBEL_RONIN, PN_REBEL_MEMBER}, 2, {{PW_ALCH, 0}, {PN_REBEL_RONIN, PL_HE}, {PN_REBEL_RONIN, PL_FR}}, 3},
    {"Wolf Pack", {PN_SHINSENGUMI_MEMBER}, 1, {{PN_SHINSENGUMI_MEMBER, PL_FR | PL_HE | PW_CAP}, {PN_SHINSENGUMI_MEMBER, PL_FR}, {PN_SHINSENGUMI_MEMBER, PL_FR}}, 3},
    {"Shogun's Hand", {PN_SHOGUNATE_SOLDIER, PN_SHINSENGUMI_MEMBER}, 2, {{PW_NINJA, 0}, {PW_NINJA, 0}, {PN_SHOGUNATE_SOLDIER, PL_HE}}, 3},
    {"City Watch", {PN_SHOGUNATE_SOLDIER, PN_SHINSENGUMI_MEMBER}, 2, {{PN_SHOGUNATE_SOLDIER, PL_FR | PL_HE | PW_CAP}, {PN_SHINSENGUMI_MEMBER, PL_FR}, {PN_SHOGUNATE_SOLDIER, PL_FR}}, 3},
    {"Old Guard", {PN_TAKEDA_SOLDIER}, 1, {{PW_MAGE, 0}, {PN_TAKEDA_SOLDIER, PL_HE}, {PN_TAKEDA_SOLDIER, PL_FR}}, 3},
    {"Takeda Charge", {PN_TAKEDA_SOLDIER}, 1, {{PN_TAKEDA_SOLDIER, PL_FR | PL_HE | PW_CAP}, {PN_TAKEDA_SOLDIER, PL_HE}, {PN_TAKEDA_SOLDIER, PL_FR}}, 3},
    {"Night Attack", {PN_TAKEDA_SOLDIER, PN_KAMAKURA_WARRIOR, PN_SHOGUNATE_SOLDIER}, 3, {{PW_NINJA, 0}, {PW_NINJA, 0}, {PW_OWN, PL_HE}}, 3},
    {"Court Magic", {PN_KAMAKURA_WARRIOR, PN_YAMATAI_SOLDIER}, 2, {{PW_MAGE, 0}, {PN_KAMAKURA_WARRIOR, PL_HE}, {PN_KAMAKURA_WARRIOR, PL_FR}}, 3},
    {"House Guard", {PN_KAMAKURA_WARRIOR, PN_YAMATAI_SOLDIER}, 2, {{PN_KAMAKURA_WARRIOR, PL_FR | PL_HE | PW_CAP}, {PN_KAMAKURA_WARRIOR, PL_HE}, {PN_KAMAKURA_WARRIOR, PL_FR}}, 3},
    {"Hired Help", {PN_OUTLAW, PN_ROGUE}, 2, {{PN_REBEL_RONIN, PL_FR | PL_HE | PW_CAP}, {PN_ROGUE, PL_FR}, {PN_OUTLAW, PL_FR}}, 3},
    {"Knight's Errand", {PN_OUTLAW, PN_ROGUE, PN_REBEL_RONIN, PN_REBEL_MEMBER}, 4, {{PN_BLACK_KNIGHT, PL_FR | PL_HE}, {PN_REBEL_RONIN, PL_FR}, {PN_REBEL_RONIN, PL_FR}}, 3},
    {"Contract Killers", {PN_OUTLAW, PN_ROGUE, PN_REBEL_RONIN}, 3, {{PW_NINJA, 0}, {PW_NINJA, 0}, {PN_ROGUE, PL_FR | PL_HE | PW_CAP}}, 3},
    {"First Kingdom", {PN_YAMATAI_SOLDIER}, 1, {{PW_MAGE, 0}, {PN_YAMATAI_SOLDIER, PL_FR | PL_HE | PW_CAP}, {PN_YAMATAI_SOLDIER, PL_FR}}, 3},
    // garrisons: a base has one of those that fit its soldiers, chosen by its place (PlReq.theme), so it is the same camp after every rest
    {"Ninja Hideout", {PN_OUTLAW, PN_ROGUE, PN_SHOGUNATE_SOLDIER, PN_TAKEDA_SOLDIER, PN_KAMAKURA_WARRIOR}, 5, {{PW_NINJA, 0}, {PW_NINJA, 0}, {PW_NINJA, 0}, {PW_OWN, PL_HE}, {PW_OWN, PL_FR}}, 5},
    {"Takeda Fort", {PN_TAKEDA_SOLDIER}, 1, {{PN_TAKEDA_SOLDIER, PL_FR | PL_HE | PW_CAP}, {PW_MAGE, 0}, {PN_TAKEDA_SOLDIER, PL_HE}, {PN_TAKEDA_SOLDIER, PL_FR}, {PN_TAKEDA_SOLDIER, PL_FR}}, 5},
    {"Kamakura Stronghold", {PN_KAMAKURA_WARRIOR, PN_ONMYO_MAGE}, 2, {{PN_KAMAKURA_WARRIOR, PL_FR | PL_HE | PW_CAP}, {PN_KAMAKURA_WARRIOR, PL_HE}, {PW_MAGE, 0}, {PN_KAMAKURA_WARRIOR, PL_FR}, {PN_KAMAKURA_WARRIOR, PL_FR}}, 5},
    {"Magistrate's Guard", {PN_SHOGUNATE_SOLDIER, PN_SHINSENGUMI_MEMBER, PN_ONMYO_MAGE}, 3, {{PN_SHOGUNATE_SOLDIER, PL_FR | PL_HE | PW_CAP}, {PN_SHOGUNATE_SOLDIER, PL_HE}, {PN_SHINSENGUMI_MEMBER, PL_FR}, {PN_SHOGUNATE_SOLDIER, PL_FR}, {PN_SHOGUNATE_SOLDIER, PL_FR}}, 5},
    {"Mibu Barracks", {PN_SHINSENGUMI_MEMBER}, 1, {{PN_SHINSENGUMI_MEMBER, PL_FR | PL_HE | PW_CAP}, {PN_SHINSENGUMI_MEMBER, PL_FR}, {PN_SHINSENGUMI_MEMBER, PL_HE}, {PN_SHINSENGUMI_MEMBER, PL_FR}, {PN_SHINSENGUMI_MEMBER, PL_FR}}, 5},
    {"Alchemists' Camp", {PN_ALCHEMIST, PN_ALCHEMIST_SOLDIER, PN_REBEL_RONIN, PN_REBEL_MEMBER}, 4, {{PW_ALCH, 0}, {PN_REBEL_MEMBER, PL_HE}, {PN_REBEL_MEMBER, PL_FR}, {PN_REBEL_MEMBER, PL_FR}, {PN_REBEL_MEMBER, PL_FR}}, 5},
    {"Black Company", {PN_ALCHEMIST, PN_ALCHEMIST_SOLDIER, PN_REBEL_RONIN, PN_REBEL_MEMBER, PN_BLACK_KNIGHT}, 5, {{PN_BLACK_KNIGHT, PL_FR | PL_HE}, {PN_BLACK_KNIGHT, PL_FR | PL_HE}, {PN_REBEL_RONIN, PL_HE}, {PN_REBEL_RONIN, PL_FR}, {PN_REBEL_RONIN, PL_FR}}, 5},
    {"Bandit Den", {PN_OUTLAW, PN_ROGUE}, 2, {{PN_ROGUE, PL_FR | PL_HE | PW_CAP}, {PN_OUTLAW, PL_HE}, {PN_ROGUE, PL_FR}, {PN_OUTLAW, PL_FR}, {PN_OUTLAW, PL_FR}}, 5},
    {"Ronin Camp", {PN_OUTLAW, PN_ROGUE, PN_REBEL_RONIN}, 3, {{PN_REBEL_RONIN, PL_FR | PL_HE | PW_CAP}, {PN_REBEL_RONIN, PL_HE}, {PN_REBEL_RONIN, PL_FR}, {PN_REBEL_RONIN, PL_FR}, {PN_REBEL_RONIN, PL_FR}}, 5},
    {"First Kingdom's Post", {PN_YAMATAI_SOLDIER}, 1, {{PN_YAMATAI_SOLDIER, PL_FR | PL_HE | PW_CAP}, {PW_MAGE, 0}, {PN_YAMATAI_SOLDIER, PL_FR}, {PN_YAMATAI_SOLDIER, PL_FR}, {PN_YAMATAI_SOLDIER, PL_FR}}, 5}};
static const char* const kPlLair[PL_NFAM] = {"Drowned Hold", "Charnel Yard", "Fire Pit", "Frozen Hold", "Oni Den", "Mountain Lair", "Parade Ground", "Vermin Nest", "Workshop"};   // yokai bases: one family each
static const char* PlTheme(int t) { return t < 1 ? "" : t <= PL_NFAM ? kPlLair[t - 1] : t - PL_NFAM <= PL_NBAND ? kPlBand[t - PL_NFAM - 1].name : ""; }   // PlOut.theme: a family + 1, or PL_NFAM + a band + 1
static uint32_t PlHash(uint32_t a, uint32_t b) { uint64_t h = ((uint64_t)a << 32 | b) * 0x9E3779B97F4A7C15ull; h = (h ^ h >> 29) * 0xBF58476D1CE4E5B9ull; return (uint32_t)(h >> 32); }
static int PlOld(const PlReq* r, int sig) { for (int i = 0; i < r->nno && i < PL_NOLD; ++i) if (r->no[i] == sig) return 1; return 0; }
// the places of a band, the first `want` of them. own = the factions of the group. A recipe comes whole or not at all; in a garrison a place nobody can take is left out
static int PlBandTry(PlReq* r, PlOut* o, int bi, const PlSet* own, int want, int whole, int weak) {   // weak: a camp of weak soldiers gets a captain with it, as in the plans
    const PlBand* b = &kPlBand[bi]; PlOut t; memset(&t, 0, sizeof t); int nin = 0; const uint32_t* m0 = r->men; const int* n0 = r->nmen; int ok_ = 1; r->men = t.a; r->nmen = &t.n; if (want > PL_MAXA - 1) want = PL_MAXA - 1;
    for (int i = 0; i < want; ++i) { const PlSlot* s = &b->s[i < b->ns ? i : b->ns - 1]; uint32_t k = 0;
        if (s->who == PW_NINJA) { if (!nin && want - t.n < 2) continue; k = PlNinja(r, &t); }   // never a lone one
        else if (s->who == PW_MAGE) k = PlCaster(r, 0); else if (s->who == PW_ALCH) k = r->dlc ? PlCaster(r, 100) : 0;
        else { PlSet f = {{0, 0}}; if (s->who == PW_OWN) f = *own; else PlPut(&f, s->who); const unsigned c = s->cls & PL_ALLC;
            int strong = 0; for (int j = 0; j < t.n; ++j) strong |= kPlType[PlFind(t.a[j])].hp >= PL_CAPTAIN && !(kPlType[PlFind(t.a[j])].fl & (PL_F_NINJA | PL_F_CASTER));
            if (s->cls & PW_CAP || (weak && !strong)) k = PlAny(r, s->cls & PW_CAP ? c : PL_FR | PL_HE, PL_CAPTAIN, PL_BIG - 1, &f, 0, 0); if (!k) k = PlAny(r, c, 0, PL_BIG - 1, &f, 0, 0); if (!k) k = PlAny(r, PL_FR | PL_HE, 0, PL_BIG - 1, &f, 0, 0); if (!k) { r->men = 0; k = PlAny(r, PL_FR | PL_HE, 0, PL_BIG - 1, &f, 0, 0); r->men = t.a; } }
        if (s->who == PW_ALCH && k && !ElIsAlch(k)) k = 0;
        if (PlAdd(&t, k)) nin += s->who == PW_NINJA; else if (whole) { ok_ = 0; break; } }
    r->men = m0; r->nmen = n0; if (!ok_ || nin == 1 || !t.n) return 0; *o = t; return 1; }
static int PlBandHas(const PlBand* b, int who) { for (int i = 0; i < b->ns; ++i) if (b->s[i].who == who) return 1; return 0; }
// ---- humans ----
static void PlHuman(PlReq* r, PlOut* o, unsigned rol) {
    r->men = o->a; r->nmen = &o->n;
    int mage = 0, weak = 1, known = 0;
    for (int i = 0; i < r->nnat; ++i) { mage |= ElIsCaster(r->nat[i].key); const int t = PlFind(r->nat[i].key); if (t < 0 || !kPlType[t].human) continue; weak &= kPlType[t].hp <= PL_WEAK; known = 1; }
    weak &= known;
    // the factions of the group and who stands with them
    PlSet own = {{0, 0}}, ally = {{0, 0}}; int reb = 0, old = 0;
    for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0 || !kPlType[t].human) continue; const int q = kPlType[t].name; if (!(kPlType[t].fl & (PL_F_NINJA | PL_F_CASTER))) PlPut(&own, q); ally.b[0] |= kPlAlly[q][0]; ally.b[1] |= kPlAlly[q][1];
        reb |= q == PN_REBEL_RONIN || q == PN_REBEL_MEMBER || q == PN_BLACK_KNIGHT || q == PN_ALCHEMIST_SOLDIER; old |= q == PN_KAMAKURA_WARRIOR || q == PN_TAKEDA_SOLDIER || q == PN_YAMATAI_SOLDIER || q == PN_SHOGUNATE_SOLDIER; }
    PlSet all = own; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t >= 0 && kPlType[t].human) PlPut(&all, kPlType[t].name); }
    const int gar = r->base && r->theme, ownAny = (own.b[0] | own.b[1]) != 0;
    if (gar || (!r->base && PlPct(r, r->sigPct))) { mage |= (rol & PL_CO) != 0;   /* somebody who controls is there: no caster of ours */ int m[PL_NBAND], w[PL_NBAND], nm = 0;
        for (int i = gar ? PL_NFIELD : 0; i < (gar ? PL_NBAND : PL_NFIELD); ++i) { const PlBand* b = &kPlBand[i]; int hit = 0; for (int k = 0; k < b->ntrig; ++k) hit |= PlHas(&all, b->trig[k]); if (!hit || (PlBandHas(b, PW_OWN) && !ownAny)) continue;
            const int nj = PlBandHas(b, PW_NINJA), ma = PlBandHas(b, PW_MAGE) || PlBandHas(b, PW_ALCH); int pct = 50; if (nj) { if (rol & PL_QU || r->max < 2) continue; pct = r->wAmbush * 4; }   /* ninjas are his first choice */
            if (ma) { if (!gar && mage) continue; if (!mage) pct = pct * r->wRitual / 50; } if (pct < 1) continue;
            int best = 1; if (!gar) for (int k = 0; k < b->ns; ++k) { const int q = b->s[k].who; if (q < PL_NNAME && !PlHas(&own, q) && r->rw[q] * PlDw(r, q) > best) best = r->rw[q] * PlDw(r, q); }   // whose other men live here comes more often
            m[nm] = i; w[nm++] = gar ? (int)(PlHash(r->theme, (uint32_t)i) >> 1) : pct * (12 + best); }
        while (nm) { int k = 0; if (gar) { for (int i = 1; i < nm; ++i) if (w[i] > w[k]) k = i; } else { int tot = 0; for (int i = 0; i < nm; ++i) tot += w[i]; int x = (int)(PlR(r) % (uint32_t)tot); while (k < nm - 1 && x >= w[k]) x -= w[k++]; }
            const int n0 = r->n; int want = gar ? r->n : r->n == 2 ? 3 : r->n; if (want > r->max) want = r->max; if (PlBandHas(&kPlBand[m[k]], PW_NINJA) && want < 2) want = r->max >= 2 ? 2 : 1;
            int ok = !(!gar && (PlOld(r, PL_NSIG + m[k] + 1) || want < 3)); if (ok) ok = PlBandTry(r, o, m[k], &own, want, !gar, weak);
            if (ok && mage) { int j = 0; for (int i = 0; i < o->n; ++i) if (!ElIsCaster(o->a[i])) o->a[j++] = o->a[i]; o->n = j; ok = j > 0; }   // never a second caster in a camp that has one
            if (ok) { const int unit = kPlBand[m[k]].s[kPlBand[m[k]].ns - 1].who; PlSet u = {{0, 0}}; if (unit == PW_OWN) u = own; else PlPut(&u, unit); while (o->n < n0 && PlAdd(o, PlSoldier(r, PL_FR, &u))) {}
                if (gar) { o->plan = PL_GARR; o->theme = PL_NFAM + m[k] + 1; } else { o->plan = PL_SIG; o->sig = PL_NSIG + m[k] + 1; } return; }
            m[k] = m[--nm]; w[k] = w[nm]; } }
    const int mine = PlPct(r, PL_OWNFAC); PlSet fac = mine && (own.b[0] | own.b[1]) || !(ally.b[0] | ally.b[1]) ? own : ally; int hasFac = (fac.b[0] | fac.b[1]) != 0;
    static const uint32_t kP[4] = {PL_AMBUSH, PL_RITUAL, PL_VANGUARD, PL_PATROL}; int w[4] = {0, 0, 0, 30}, plan;
    if (rol == PL_CO) plan = PL_ESCORT;
    else { if (!(rol & PL_QU) && r->max >= 2) w[0] = r->wAmbush; if (!(rol & PL_CO) && !mage) w[1] = r->wRitual; if (!(rol & PL_HE)) w[2] = 50; plan = (int)PlWeigh(r, kP, w, 4); if (!plan) plan = PL_PATROL; }
    if (plan == PL_AMBUSH) { const int n0 = r->n; int sq = r->n >= 3 && PlPct(r, r->sq3Pct) ? 3 : 2; if (r->n < sq) r->n = sq; for (int i = 0; i < sq; ++i) PlAdd(o, PlNinja(r, o)); if (o->n < 2) { o->n = 0; r->n = n0; plan = PL_PATROL; } }   // never a lone ninja
    if (plan == PL_RITUAL && !PlAdd(o, PlCaster(r, reb && !old ? 80 : old && !reb ? 40 : 60))) plan = PL_PATROL;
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
typedef struct { const char* name; uint8_t big, small[3], nsmall, trig[3], ntrig, alone, with, ranged, swarm; } PlSig;   // alone / with: how many small ones there were without / with a new big one until 2026-12-28; now one, or two where the swarm is the idea (swarm: small ones that are weak alone, and the big one uses that they are many); trig = also for a group of these; ranged = the variants that shoot first
static const PlSig kPlSig[PL_NSIG] = {
    {"Seance", PN_FLYING_BOLT, {PN_ONI_BI}, 1, {0}, 0, 3, 2, 0, 1},                          // the bolt stuns you for the lights
    {"Snare", PN_IPPON_DATARA, {PN_KARAKASA_UMBRELLA}, 1, {0}, 0, 2, 2, 0},              // the umbrellas hold you where he lands
    {"Undertow", PN_YOKI, {PN_LESSER_UMI_BOZU}, 1, {PN_GAKI, PN_THORNED_GAKI}, 2, 2, 2, 0},
    {"Crossfire", PN_UBUME, {PN_SKELETON_WARRIOR}, 1, {0}, 0, 2, 2, 1},
    {"One Eye", PN_ONE_EYED_ONI, {PN_ONE_EYED_IMP}, 1, {0}, 0, 3, 3, 0, 1},
    {"River Raid", PN_GARAPPA, {PN_KAPPA, PN_RED_KAPPA, PN_FUKU_KAPPA}, 3, {0}, 0, 2, 2, 0},
    {"Graveyard", PN_MAGATSU_WARRIOR, {PN_SKELETON_WARRIOR}, 1, {0}, 0, 2, 2, 0, 1},
    // both DLCs (the audit of 2026-12-23): the game itself puts Tesso and Akaname together
    {"Filth", PN_TESSO, {PN_AKANAME}, 1, {0}, 0, 2, 2, 0},
    {"Siege", PN_DORONYUDO, {PN_TAKUROBI}, 1, {0}, 0, 2, 2, 0},
    {"Oil and Fire", PN_ABURA_SUMASHI, {PN_ONI_BI}, 1, {0}, 0, 3, 2, 0, 1},
    // 2026-12-24: so that no kind of group has only one answer. Most of them are pairs the game itself likes (number = its groups with both)
    {"Tide Wall", PN_NURE_ONNA, {PN_BAKEGANI}, 1, {PN_KAPPA, PN_LESSER_UMI_BOZU, PN_FUKU_KAPPA}, 3, 2, 1, 0},             // 7: shells in front, she shoots over them
    {"Shell and Sting", PN_BAKEGANI, {PN_CRUCIBLE_WASP}, 1, {0}, 0, 3, 2, 0, 1},                               // 15: poison while you cannot get past the shell
    {"Sandstorm", PN_SUNAKAKE_BABA, {PN_CRUCIBLE_WASP}, 1, {0}, 0, 3, 2, 0, 1},                                // 6: blind and stung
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
    {"Stone Throwers", PN_ENKI, {PN_YAMABIKO}, 1, {0}, 0, 2, 2, 0},                                         // the monkey leaps where the stones land
    // 2026-12-26: an enemy of the DLCs for the commonest groups of the base game (number = groups of the game with both)
    {"Failed Batch", PN_ABERRANT_SOLDIER, {PN_THORNED_GAKI, PN_GAKI}, 2, {0}, 0, 2, 2, 0},                  // 5: what the alchemists threw away, and who eats it
    {"Dug Up", PN_ABERRANT_SOLDIER, {PN_SKELETON_WARRIOR}, 1, {0}, 0, 2, 2, 0},                             // the dead, and what was made of them
    {"Rat Run", PN_TESSO, {PN_DWELLER, PN_CRUCIBLE_WASP}, 2, {0}, 0, 2, 2, 0},                              // 1: he burrows and charges while they bite
    {"Flooded Field", PN_DORONYUDO, {PN_SKELETON_WARRIOR, PN_LESSER_UMI_BOZU}, 2, {0}, 0, 2, 2, 0},         // 1: the slow giant of mud behind his drowned
    {"Lamp Oil", PN_ABURA_SUMASHI, {PN_SPIDER, PN_SHUNOBON}, 2, {0}, 0, 2, 2, 0},                           // 2 and 2: held in the web, then the oil burns
    {"Smoke and Masks", PN_TAKUROBI, {PN_SHUNOBON, PN_KARAKASA_UMBRELLA}, 2, {0}, 0, 2, 2, 0},              // faces out of the smoke
    {"Embers", PN_TAKUROBI, {PN_ONI_BI}, 1, {0}, 0, 3, 2, 0, 1},                                               // smoke and lights
    {"Shrine Pond", PN_NURE_ONNA, {PN_GAMATSUKI, PN_FUKU_KAPPA}, 2, {0}, 0, 2, 2, 0},                       // 3
    {"Toad Chorus", PN_GAMATSUKI, {PN_KAPPA}, 1, {0}, 0, 2, 2, 0},                                          // 2
    {"Old River", PN_GARAPPA, {PN_LESSER_UMI_BOZU, PN_BAKEGANI}, 2, {0}, 0, 2, 2, 0},                       // the father of the kappa and his river
    // 2026-12-26 13:35 ("more interesting compositions with vanilla spawns in mind"): the base game's own, for the groups that stand everywhere
    {"Old Garrison", PN_SENTRY, {PN_SKELETON_WARRIOR}, 1, {0}, 0, 2, 2, 0},                                 // the guard of the place and its dead soldiers
    {"Crow's Feast", PN_KARASU_TENGU, {PN_SKELETON_WARRIOR, PN_DWELLER}, 2, {0}, 0, 2, 2, 0},               // he dives while they hold you on the ground
    {"Pack Hunt", PN_YAMAINU, {PN_THORNED_GAKI}, 1, {0}, 0, 2, 2, 0},                                       // the hound runs you down, the gaki catch up
    {"Dead Weight", PN_KONAKI_JIJI, {PN_THORNED_GAKI, PN_GAKI}, 2, {0}, 0, 2, 2, 0},                        // he clings to you while they bite
    {"Numbing Water", PN_RED_KAPPA, {PN_KAPPA, PN_LESSER_UMI_BOZU}, 2, {0}, 0, 2, 2, 0},                    // he paralyses, they use it
    {"Stinging Web", PN_SPIDER, {PN_CRUCIBLE_WASP}, 1, {0}, 0, 3, 2, 0},                                    // slowed and poisoned
    {"Parade March", PN_YAGYO_SOLDIER, {PN_KARAKASA_UMBRELLA, PN_SHUNOBON}, 2, {0}, 0, 2, 2, 0},            // a soldier of the night parade and its curiosities
    {"Warlord's Table", PN_YASHA, {PN_THORNED_GAKI, PN_GAKI}, 2, {0}, 0, 2, 2, 0},                          // who fights for the scraps
    {"Cold Welcome", PN_SNOWCLOPS, {PN_ONE_EYED_IMP}, 1, {0}, 0, 2, 2, 0},                                  // the big eye and the small ones, in the snow
    {"Sea Witch", PN_NURE_ONNA, {PN_LESSER_UMI_BOZU, PN_KAPPA}, 2, {0}, 0, 2, 2, 0},                        // she shoots, they pull at you
    {"Cursed Miners", PN_MAGATSU_WARRIOR, {PN_DWELLER}, 1, {0}, 0, 2, 2, 0},                                // what they dug up leads them now
    {"Lights Out", PN_KYOKOTSU, {PN_ONI_BI}, 1, {0}, 0, 3, 2, 0},                                           // you watch the lights, he comes from behind
    {"False Smile", PN_NINJA_YOKI, {PN_SHUNOBON}, 1, {0}, 0, 2, 2, 0},                                      // frightened for a moment, and he is on you
    {"Rockslide", PN_WAIRA, {PN_YAMABIKO, PN_CRUCIBLE_WASP}, 2, {0}, 0, 2, 2, 0},                           // out of the ground below you, stones from above
    {"Mountain King", PN_ENKI, {PN_THORNED_GAKI, PN_GAKI}, 2, {0}, 0, 2, 2, 0}};                            // the ape and his court
static int PlSigTry(PlReq* r, PlOut* o, int si, const PlSet* have, int room) {   // 1 = o holds it
    const PlSig* s = &kPlSig[si]; PlSet sm = {{0, 0}}, b = {{0, 0}}; int hs = 0; const int hb = PlHas(have, s->big); PlPut(&b, s->big);
    for (int i = 0; i < s->nsmall; ++i) if (PlHas(have, s->small[i])) { PlPut(&sm, s->small[i]); hs = 1; }
    if (!hs) for (int i = 0; i < s->nsmall; ++i) PlPut(&sm, s->small[i]);
    if (!hb + !hs > room) return 0;
    if (hb && hs) return 0;   // they have the whole of it themselves
    const int cap = r->n + 1 > PL_MAXA ? PL_MAXA : r->n + 1; int ns = hs ? 0 : s->swarm ? 2 : 1;
    PlOut t; memset(&t, 0, sizeof t); if (!hb && !PlAdd(&t, PlAny(r, PL_ALLC, 0, r->size < 3 ? PL_GIANT - 1 : 0, &b, 0, 0))) return 0;   // no big one to be had (Garappa without the DLC); one or two enemies get no giant here either (2026-12-26)
    if (ns > cap - t.n) ns = cap - t.n; if (!hs && ns < 1) return 0;
    for (int i = 0; i < ns; ++i) { uint32_t k = s->ranged ? PlAny(r, PL_CO, 0, PL_BIG - 1, &sm, 0, 0) : 0; if (!k) k = PlAny(r, PL_ALLC, 0, PL_BIG - 1, &sm, 0, 0); if (!PlAdd(&t, k)) return 0;
        if (!i) { memset(&sm, 0, sizeof sm); PlPut(&sm, kPlType[PlFind(k)].name); } }   // all small ones of one name
    t.plan = PL_SIG; t.sig = si + 1; t.theme = o->theme; *o = t; return 1;
}
static int PlSigMatch(const PlSig* s, const PlSet* have) { int m = PlHas(have, s->big); for (int i = 0; i < s->nsmall; ++i) m |= PlHas(have, s->small[i]); for (int i = 0; i < s->ntrig; ++i) m |= PlHas(have, s->trig[i]); return m; }
static int PlNames(const PlReq* r, PlSet* have) {   // how many different yokai the group has; a character the table does not know counts as one of its own
    int n = 0; memset(have, 0, sizeof *have); for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0) { ++n; continue; } if (kPlType[t].human || PlHas(have, kPlType[t].name)) continue; PlPut(have, kPlType[t].name); ++n; } return n; }
// how many kinds the player sees: the group's own / with ours. have = names of the group
static int PlKinds(const PlSet* have, const PlOut* o) { PlSet l = {{0, 0}}; int n = 0; for (int i = 0; i < PL_NNAME; ++i) if (PlHas(have, i) && !PlHas(&l, PlLook(i))) { PlPut(&l, PlLook(i)); ++n; } for (int i = 0; o && i < o->n; ++i) { const int q = PlLook(kPlType[PlFind(o->a[i])].name); if (!PlHas(&l, q)) { PlPut(&l, q); ++n; } } return n; }
// kinds one sees at once: the tables list every state of a place, and size of them stand there, so two enemies are two kinds at the most whatever the list says
static int PlSeen(const PlReq* r, const PlSet* have, const PlOut* o) { const int own = PlKinds(have, 0), all = o ? PlKinds(have, o) : own; return all - own + (own > r->size && r->size > 0 ? r->size : own); }
static int PlCount(const PlOut* o, int name) { int c = 0; for (int i = 0; i < o->n; ++i) c += PlLook(kPlType[PlFind(o->a[i])].name) == PlLook(name); return c; }
// one more of the game's own: a pair fighter or a big one before one who supports; a filler only when there is nobody else. Nobody there is plenty of (glut)
static uint32_t PlCopy(PlReq* r, const PlSet* have, int hi) { static const uint8_t kT[3] = {PL_TP | PL_TM, PL_TS, PL_TF}; uint32_t nat[PL_NATS], k; for (int i = 0; i < r->nnat; ++i) nat[i] = r->nat[i].key;
    for (int i = 0; i < 3; ++i) { const PlSel s = {PL_ALLC, 0, 0, hi, have, 0, 0, kT[i]}; if ((k = PlFrom(r, nat, r->nnat, &s)) || (k = PlPick(r, &s))) return k; } return 0; }
// one more for the group, once the plan has its new kind. In this order: one of theirs if the event is to have one; the second of a pair; a new kind for a job nobody does, while there are fewer than PL_LIM; a second one of ours; more of theirs.
// So one can tell who is who: a big one, a pair, somebody behind them (user 2026-12-29: "emphasise readability")
static uint32_t PlMore(PlReq* r, const PlOut* o, const PlSet* have, const uint8_t* fam, int* copy) {
    PlSet now = *have; int tn[4] = {0, 0, 0, 0}, big = 0; uint32_t k; for (int i = 0; i < PL_NNAME; ++i) if (PlHas(have, i)) ++tn[kPlTier[i]]; for (int i = 0; i < o->n; ++i) { const PlType* t = &kPlType[PlFind(o->a[i])]; PlPut(&now, t->name); ++tn[kPlTier[t->name]]; big += t->hp >= PL_BIG && kPlTier[t->name] == PL_MAIN; } PlLooks(&now);
    if (*copy) { *copy = 0; if ((k = PlCopy(r, have, big ? PL_BIG - 1 : PL_GIANT - 1))) return k; }
    for (int i = 0; i < o->n; ++i) { const int q = kPlType[PlFind(o->a[i])].name; if (kPlTier[q] == PL_PAIR && !PlHas(have, q) && PlCount(o, q) == 1) return o->a[i]; }
    if (PlSeen(r, have, o) < PL_LIM) { const unsigned job[3] = {!tn[PL_PAIR] ? PL_TP : 0, !tn[PL_SUPPORT] ? PL_TS : 0, tn[PL_MAIN] || tn[PL_PAIR] ? PL_TP | PL_TS | PL_TF : PL_TP | PL_TS};
        for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < 3; ++i) if (job[i]) { const PlSel s = {PL_ALLC, 0, 0, PL_BIG - 1, 0, &now, pass ? 0 : fam, job[i]}; if ((k = PlPick(r, &s))) return k; } }
    static const uint8_t kD[3] = {PL_PAIR, PL_SUPPORT, PL_FILLER}; for (int c = 1; c < 3; ++c) for (int t = 0; t < 3; ++t) for (int i = 0; i < o->n; ++i) { const PlType* q = &kPlType[PlFind(o->a[i])]; if (kPlTier[q->name] == kD[t] && q->hp < PL_GIANT && PlCount(o, q->name) == c) return o->a[i]; }
    if ((k = PlCopy(r, have, PL_BIG - 1)) || (!big && (k = PlCopy(r, have, 0)))) return k;
    const uint64_t g0 = r->glut[0], g1 = r->glut[1]; if (g0 || g1) { r->glut[0] = r->glut[1] = 0; k = PlSeen(r, have, o) < PL_LIM ? PlAny(r, PL_ALLC, 0, PL_BIG - 1, 0, &now, 0) : 0; if (!k) k = PlCopy(r, have, PL_BIG - 1); if (!k && !big) k = PlCopy(r, have, 0); r->glut[0] = g0; r->glut[1] = g1; if (k) return k; }
    for (int i = o->n - 1; i >= 0; --i) if (kPlType[PlFind(o->a[i])].hp < PL_GIANT && PlCount(o, kPlType[PlFind(o->a[i])].name) < 2) return o->a[i]; return 0; }   // a second one of a big one of ours only when nobody else may come; never a third one or a second giant
static uint32_t PlBrute(PlReq* r, const uint8_t* fam, int hi, const PlSet* only, const PlSet* ban) {   // of the family if it has one; not the same as a big one that comes already
    PlSel s = {PL_ALLC, 0, PL_BIG, hi, only, ban, fam, PL_TM}; const uint32_t k = PlPick(r, &s); if (k) return k; s.w = 0; return PlPick(r, &s); }
static int PlCheap(const PlReq* r, const PlOut* o) {   // cheap enough for a brute? The average of those of the group we know counts for all of it
    int64_t n = 0, s = 0; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0) continue; n += r->nat[i].n; s += (int64_t)r->nat[i].n * kPlType[t].hp; }
    if (n < 1 || r->size < 2 || r->size + o->n < 3) return 0;   // one enemy alone gets his two and no brute on top (2026-12-24: a lone wasp had called four, 30 times its own strength)
    int64_t all = s * r->size / n; for (int i = 0; i < o->n; ++i) all += kPlType[PlFind(o->a[i])].hp;
    return all <= (int64_t)PL_CHEAP * (r->size + o->n);
}
// how well every other yokai fits this group: a family shared PL_FAMW, put there by the game itself PL_FAMW more, only living near by 1. 0 = he does not belong. A group nobody knows takes anybody, and the next
// ones belong to him (o)
// a yokai base is the lair of one family: the one most of its kinds belong to; of several the place decides
static int PlLair(const PlReq* r) { int c[PL_NFAM] = {0}, b = -1; PlSet s = {{0, 0}}; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0 || kPlType[t].human || PlHas(&s, kPlType[t].name)) continue; PlPut(&s, kPlType[t].name); for (int f = 0; f < PL_NFAM; ++f) c[f] += kPlFam[kPlType[t].name] >> f & 1; }
    for (int f = 0; f < PL_NFAM; ++f) if (b < 0 || c[f] > c[b] || (c[f] == c[b] && PlHash(r->theme, 500u + (uint32_t)f) > PlHash(r->theme, 500u + (uint32_t)b))) b = f; return b + 1; }
// its cast: one of each class of the family, always the same ones at this place. So you know the camp when you see it, and again after a rest
static void PlCast(const PlReq* r, int theme, uint8_t* w) { const int f = theme - 1; int best[4] = {-1, -1, -1, -1}; uint32_t sc[4] = {0, 0, 0, 0};
    for (int i = 0; i < PL_NTYPE; ++i) { const PlType* t = &kPlType[i]; if (t->human || !(kPlFam[t->name] >> f & 1) || !(t->fl & PL_F_ADD) || !(t->fl & PL_F_ANY) || BlHas(t->key) || (!r->dlc && (t->fl & PL_F_DLC))) continue; const int c = PlCls(i); const uint32_t h = PlHash(r->theme, t->name) / 64u * (uint32_t)(r->rw[t->name] >= RG_HOME ? 63 : 40); if (best[c] < 0 || h > sc[c]) { best[c] = t->name; sc[c] = h; } }
    memset(w, 0, PL_NNAME); for (int c = 0; c < 4; ++c) if (best[c] >= 0) w[best[c]] = PL_FAMW; }
static int PlLairOk(const PlReq* r, int theme, int si, const PlSet* have);
static void PlFamily(const PlReq* r, const PlOut* o, uint8_t* w) {
    if (o->theme >= 1 && o->theme <= PL_NFAM) { PlCast(r, o->theme, w); for (int i = 0; i < PL_NNAME; ++i) if (w[i]) return; }
    unsigned f = 0; uint64_t m[2] = {0, 0}; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); if (t < 0 || kPlType[t].human) continue; const int q = kPlType[t].name; f |= kPlFam[q]; m[0] |= kPlMate[q][0]; m[1] |= kPlMate[q][1]; }
    if (!f && !m[0] && !m[1]) for (int i = 0; i < o->n; ++i) { const int q = kPlType[PlFind(o->a[i])].name; f |= kPlFam[q]; m[0] |= kPlMate[q][0]; m[1] |= kPlMate[q][1]; }
    int any = 0; for (int i = 0; i < PL_NNAME; ++i) any |= w[i] = (uint8_t)(PL_FAMW * (((kPlFam[i] & f) != 0) + (int)(m[i >> 6] >> (i & 63) & 1u))); for (int i = 0; i < PL_NNAME; ++i) if (!w[i] && r->here[i >> 6] >> (i & 63) & 1u) w[i] = 1;   /* he lives right here: he belongs, whatever his family */ if (!any) memset(w, 1, PL_NNAME);
    if (r->gaunt) for (int i = 0; i < PL_NNAME; ++i) if (kPlFam[i] >> (r->gaunt - 1) & 1) w[i] = (uint8_t)(w[i] + 2 * PL_FAMW); }
// which of the recipes that fit: the one whose missing half belongs to this stretch of land (region.h)
static int PlSigFit(const PlReq* r, int si, const PlSet* have) { const PlSig* s = &kPlSig[si]; int hs = 0, b = 0;
#define PL_RW(q) (r->rw[q] * PlDw(r, q))
    for (int k = 0; k < s->nsmall; ++k) { hs |= PlHas(have, s->small[k]); if (PL_RW(s->small[k]) > b) b = PL_RW(s->small[k]); } if (!PlHas(have, s->big) && (hs || PL_RW(s->big) > b)) b = PL_RW(s->big); return b ? b : 1; }
static int PlSigPick(PlReq* r, const int* m, int nm, const PlSet* have) { int w[PL_NSIG], tot = 0; for (int i = 0; i < nm; ++i) tot += w[i] = PlSigFit(r, m[i], have); int x = (int)(PlR(r) % (uint32_t)tot); for (int i = 0; i < nm; ++i) { if (x < w[i]) return i; x -= w[i]; } return 0; }
static int PlLairOk(const PlReq* r, int theme, int si, const PlSet* have) { (void)r; if (theme < 1 || theme > PL_NFAM) return 1; const PlSig* s = &kPlSig[si]; const int f = theme - 1; int sm = 0;
    for (int k = 0; k < s->nsmall; ++k) sm |= PlHas(have, s->small[k]) || (kPlFam[s->small[k]] >> f & 1); return sm && (PlHas(have, s->big) || (kPlFam[s->big] >> f & 1)); }
// the last look at a yokai group, every world and every base (user 2026-12-29 17:20: bases, Dark Realms and the random worlds with the same care as the Crucibles): never three of one name, but for the small ones a recipe is made of; and somebody
// who is a threat, among theirs or ours. Who is too many makes way for another of theirs, then for a new kind while there is room, else he stays at home
static void PlMix(PlReq* r, PlOut* o) {
    PlSet have; PlNames(r, &have); uint8_t fam[PL_NNAME]; PlFamily(r, o, fam); const int sig = o->plan == PL_SIG;
    for (int i = o->n - 1; i >= 0; --i) { const PlType* t = &kPlType[PlFind(o->a[i])]; if (PlCount(o, t->name) < 3 || (sig && kPlTier[t->name] == PL_FILLER)) continue; int big = 0; PlSet ban = {{0, 0}}, full = {{0, 0}}; for (int j = 0; j < o->n; ++j) { const PlType* q = &kPlType[PlFind(o->a[j])]; big |= q->hp >= PL_BIG && j != i; PlPut(&full, q->name); if (PlCount(o, q->name) >= 2) PlPut(&ban, q->name); } PlLooks(&ban); PlLooks(&full);
        const int hi = big ? PL_BIG - 1 : PL_GIANT - 1; uint32_t k = 0; uint32_t nat[PL_NATS]; for (int j = 0; j < r->nnat; ++j) nat[j] = r->nat[j].key; static const uint8_t kT[2] = {PL_TP | PL_TM, PL_TS}; for (int j = 0; j < 2 && !k; ++j) { const PlSel s = {PL_ALLC, 0, 0, hi, &have, &ban, 0, kT[j]}; k = PlFrom(r, nat, r->nnat, &s); }
        PlSet all = have; PlLooks(&all); for (int j = 0; j < PL_NNAME; ++j) if (PlHas(&full, j)) PlPut(&all, j); for (int j = 0; j < 2 && !k && PlSeen(r, &have, o) < PL_LIM; ++j) { const PlSel s = {PL_ALLC, 0, 0, hi, 0, &all, j ? 0 : fam, PL_TP | PL_TM | PL_TS}; k = PlPick(r, &s); }
        if (k) o->a[i] = k; else if (o->n > 2 && !r->gaunt) { /* a wave of a crucible stays full */ memmove(&o->a[i], &o->a[i + 1], sizeof o->a[0] * (size_t)(o->n - 1 - i)); --o->n; } }
    int threat = 0; for (int i = 0; i < PL_NNAME; ++i) threat |= PlHas(&have, i) && kPlTier[i] >= PL_PAIR; for (int i = 0; i < o->n; ++i) threat |= kPlTier[kPlType[PlFind(o->a[i])].name] >= PL_PAIR; if (threat || !o->n || sig) return;
    PlOut t = *o; --t.n; if (PlSeen(r, &have, &t) >= PL_LIM) return; PlSet look = have; PlLooks(&look); for (int j = 0; j < 2; ++j) { const PlSel s = {PL_ALLC, 0, 0, PL_BIG - 1, 0, &look, j ? 0 : fam, PL_TP | PL_TM}; const uint32_t k = PlPick(r, &s); if (k) { o->a[o->n - 1] = k; return; } } }
static void PlYokai(PlReq* r, PlOut* o, unsigned rol) {
    uint8_t fam[PL_NNAME]; if (r->base && r->theme) o->theme = PlLair(r); PlFamily(r, o, fam);
    PlSet have; PlNames(r, &have); const int room = PL_LIM - PlSeen(r, &have, 0); PlSet look = have; PlLooks(&look); int copy = PlPct(r, PL_COPY), tn[4] = {0, 0, 0, 0}; for (int i = 0; i < PL_NNAME; ++i) if (PlHas(&have, i)) ++tn[kPlTier[i]];
    if (room < 1 && r->n > (r->base ? 3 : 2)) r->n = r->base ? 3 : 2;   // they are many already: two more of theirs, not three or four; three in a base (six of one kind until 2026-12-29: "+ 6 Shunobon")
    if (PlPct(r, r->sigPct) && r->max >= 2 && room > 0) { int m[PL_NSIG], nm = 0; for (int i = 0; i < PL_NSIG; ++i) if (PlSigMatch(&kPlSig[i], &have)) m[nm++] = i;
        if (r->rw[0]) { int k = 0; for (int i = 0; i < nm; ++i) if (PlSigFit(r, m[i], &have) >= RG_HOME) m[k++] = m[i]; if (k || !PlPct(r, 40)) nm = k; }   // a recipe whose other half is not at home here is the exception
        const int of = nm; { int k = 0; for (int i = 0; i < nm; ++i) if (!PlOld(r, m[i] + 1) && PlLairOk(r, o->theme, m[i], &have)) m[k++] = m[i]; nm = k; }   // not one of the last ones again; in a base only what belongs to its family
        if (of < 3 && r->sigPct < 100 && !PlPct(r, of < 2 ? 55 : 80)) nm = 0;   // a group with one recipe only gets it less often, or it would be the answer you expect
        while (nm) { const int k = PlSigPick(r, m, nm, &have); if (PlSigTry(r, o, m[k], &have, room)) { if (o->n >= r->n) copy = 0; PlFamily(r, o, fam); while (o->n < r->n && PlAdd(o, PlMore(r, o, &have, fam, &copy))) {} PlMix(r, o); return; } m[k] = m[--nm]; } }   // (room for one only, beside an ambush: no recipe, half of one would be the same guest after every rest, 2026-12-26) a base that is due more than the recipe holds: more of its own
    // no recipe: the job nobody does there yet. A big one, a pair, or somebody who supports them
    int p[3], np = 0; if (room > 0) { if (!tn[PL_MAIN]) p[np++] = PL_MAIN; if (!tn[PL_PAIR] || r->n >= 2) p[np++] = PL_PAIR; if (!tn[PL_SUPPORT] && (tn[PL_MAIN] || tn[PL_PAIR])) p[np++] = PL_SUPPORT; }
    static const uint8_t kPlanOf[4] = {PL_KIN, PL_HEX, PL_PACK, PL_ALPHA}; int plan = PL_SWARM; uint32_t fresh = 0; const int hi = r->size < 3 ? PL_GIANT - 1 : 0;   // one or two enemies get no giant
    for (int pass = 0; pass < 2 && !fresh; ++pass) { int q[3], m = np; memcpy(q, p, sizeof q);   // a job nobody of the family can do makes way for another one; only then somebody from outside
        while (m && !fresh) { int k = 0, w[3], tot = 0; for (int i = 0; i < m; ++i) { const PlSel s = {PL_ALLC, 0, 0, hi, 0, &look, pass ? 0 : fam, 1u << q[i]}; w[i] = (2 + PlBest(r, 0, 0, &s)) * (q[i] == PL_SUPPORT ? 2 : q[i] == PL_MAIN && room == 1 && r->n > 1 ? 1 : 3); tot += w[i]; }   // the one whose man lives here comes more often; one new kind and several places: rather a pair than a big one and copies
            int x = (int)(PlR(r) % (uint32_t)tot); while (k < m - 1 && x >= w[k]) x -= w[k++];
            const int job = q[k]; plan = job == PL_MAIN && rol == PL_CO ? PL_GUARD : kPlanOf[job]; q[k] = q[--m]; const PlSel s = {PL_ALLC, 0, 0, hi, 0, &look, pass ? 0 : fam, 1u << job}; fresh = PlPick(r, &s); if (!PlAdd(o, fresh)) fresh = 0; } }
    if (!fresh) plan = PL_SWARM;
    PlFamily(r, o, fam); while (o->n < r->n && PlAdd(o, PlMore(r, o, &have, fam, &copy))) {}
    o->plan = plan; PlMix(r, o);
    if (r->brute && o->n && o->n < PL_MAXA && PlCheap(r, o)) { PlSet bigs = {{0, 0}}, all = have; int top = 0; for (int i = 0; i < o->n; ++i) { const PlType* t = &kPlType[PlFind(o->a[i])]; if (t->hp > top) top = t->hp; if (t->hp >= PL_BIG) PlPut(&bigs, t->name); PlPut(&all, t->name); }
        for (int i = 0; i < r->nnat; ++i) { const int q = PlFind(r->nat[i].key); if (q >= 0 && !kPlType[q].human && kPlType[q].hp > top) top = kPlType[q].hp; }
        const int two = PlPct(r, PL_BRUTE2) && r->size >= 3;   // always asked, so a code gives the same whoever stands there
        if ((top < PL_BIG || two) && top < PL_GIANT && PlAdd(o, PlBrute(r, fam, top >= PL_BIG || r->size < 3 ? PL_GIANT - 1 : 0, PlSeen(r, &have, o) < PL_LIM ? 0 : &all, &bigs))) o->brute = 1; }   // a giant is never one of two big ones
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
    memset(o, 0, sizeof *o); memset(r->dw, r->human ? PL_DLCWH : PL_DLCW, sizeof r->dw); for (int i = 0; i < PL_NTYPE; ++i) if (!(kPlType[i].fl & PL_F_DLC)) r->dw[kPlType[i].name] = 1;
    if (r->n > r->max) r->n = r->max; if (r->n > PL_MAXA - 1) r->n = PL_MAXA - 1; if (r->n < 1) return; if (r->nnat > PL_NATS) r->nnat = PL_NATS;
    unsigned rol = 0; for (int i = 0; i < r->nnat; ++i) { const int t = PlFind(r->nat[i].key); rol |= 1u << (t >= 0 ? PlCls(t) : r->nat[i].cls & 3); }
    r->men = 0; if (r->human) PlHuman(r, o, rol); else PlYokai(r, o, rol);
    PlLate(r, o); r->men = 0; if (!o->n) o->plan = PL_NONE;
}
// ---- where they stand: heavy ones between the player and the group, casters and shooters behind it, quick ones at its sides, the others in between ----
// angle around the centre of the group: 0 = the far side from the player, 180 = towards him. dist = player to centre in cm (in a mission divided by 0.7, as in popin.h). Nobody is planned closer than 50 m in front of a group,
// so the front is used from 60 m on and the sides from 15 m. The real spot stays the scatter's choice: walkable ground, no roof, apart from everybody.
// FORMATIONS (user 2026-12-26 13:31), from who comes, so Persist and the codes give the same without storing anything:
//   GUARD  a mage or an alchemist (or a yokai who fights from behind) with his two nearest men 4 m in front of him   WALL  shoulder to shoulder across your way: shells, knights, the dead in rank
//   WIDE   a hunting pack: far out on both sides, 12 m                                                             LOOSE all others: by class, as before
#define PL_FRONT_CM 6000.0f   // 3500 until 2026-12-26: a man in front of a group 37 m away would stand 28 m from you, must not appear there (popin.h: 50 m) and could not be moved far enough (22 m): he never came
#define PL_RING 850.0f
#define PL_RGUARD 600.0f
#define PL_RWIDE 1200.0f
enum { PL_LOOSE, PL_GUARDED, PL_WALL, PL_WIDE };
static const char* const kPlForm[4] = {"loose", "round their caster", "a wall", "wide"};
static int PlForm(const uint32_t* a, int n) { int cas = 0, nin = 0, hum = 0, other = 0, back = 0; PlSet s = {{0, 0}}; if (n < 2) return PL_LOOSE;
    static const uint8_t kBack[] = {PN_UBUME, PN_SUNAKAKE_BABA, PN_ABURA_SUMASHI, PN_TAKUROBI, PN_TSURARA_ONNA, PN_NURE_ONNA}, kHunt[] = {PN_YAMAINU, PN_KAPPA, PN_RED_KAPPA, PN_FUKU_KAPPA, PN_WHEELMONK, PN_NINJA_YOKI, PN_TESSO, PN_SHINSENGUMI_MEMBER}, kWall[] = {PN_BAKEGANI, PN_BLACK_KNIGHT, PN_SKELETON_WARRIOR, PN_SENTRY, PN_DORONYUDO, PN_MAGATSU_WARRIOR, PN_ONE_EYED_ONI};
    for (int i = 0; i < n; ++i) { const int t = PlFind(a[i]); if (t < 0) return PL_LOOSE; cas += (kPlType[t].fl & PL_F_CASTER) != 0; nin += (kPlType[t].fl & PL_F_NINJA) != 0; hum += kPlType[t].human; PlPut(&s, kPlType[t].name); int b = 0; for (unsigned k = 0; k < sizeof kBack; ++k) b |= kBack[k] == kPlType[t].name; back += b; other += !b; }
    if (hum) { if (cas && n > cas) return PL_GUARDED; if (nin) return PL_LOOSE; } else if (back == 1 && other) return PL_GUARDED;
    int h = 0, w = 0; for (int i = 0; i < n; ++i) { const int q = kPlType[PlFind(a[i])].name; for (unsigned k = 0; k < sizeof kHunt; ++k) h += kHunt[k] == q; for (unsigned k = 0; k < sizeof kWall; ++k) w += kWall[k] == q; }
    return h == n ? PL_WIDE : w * 3 >= n * 2 ? PL_WALL : PL_LOOSE; }
static int PlLead(const uint32_t* a, int n) {   // the one who is guarded
    for (int k = 0; k < n; ++k) { const int t = PlFind(a[k]); if (t < 0) continue; const int q = kPlType[t].name; if (kPlType[t].human ? kPlType[t].fl & PL_F_CASTER : q == PN_UBUME || q == PN_SUNAKAKE_BABA || q == PN_ABURA_SUMASHI || q == PN_TAKUROBI || q == PN_TSURARA_ONNA || q == PN_NURE_ONNA) return k; } return -1; }
// how much room he needs, cm: radius and height. By name and base HP (the game's own capsule is not read): a man 80 / 230; a heavy yokai 130 / 320; the giants 170 / 450
static void PlBody(uint32_t key, float* rad, float* high) { const int t = PlFind(key); *rad = 80.0f; *high = 230.0f; if (t < 0 || kPlType[t].human) return; const int q = kPlType[t].name;
    if (kPlType[t].hp >= PL_GIANT) { *rad = 170.0f; *high = 450.0f; } else if (PlCls(t) == 3 || q == PN_BAKEGANI || q == PN_WHEELMONK || q == PN_NURE_ONNA || (q == PN_SPIDER && kPlType[t].hp >= 2000)) { *rad = 130.0f; *high = 320.0f; } }
static void PlAngles(const uint32_t* a, int n, float dist, float* ang, float* rad) {
    static const float kW[4][4] = {{130, -130, 150, -150}, {95, -95, 75, -75}, {0, 30, -30, 55}, {180, 155, -155, 135}}, kLine[8] = {180, 160, -160, 140, -140, 120, -120, 100}, kOut[8] = {90, -90, 130, -130, 50, -50, 110, -110};
    const float lim = dist >= PL_FRONT_CM ? 180.0f : dist >= 1500.0f ? 100.0f : 70.0f; int c[4] = {0, 0, 0, 0}, f = PlForm(a, n), men = 0, line = 0, lead = -1; if (f == PL_WALL && lim < 180.0f) f = PL_LOOSE;   // too late for a front
    if (f == PL_GUARDED) lead = PlLead(a, n);
    for (int k = 0; k < n; ++k) { const int t = PlFind(a[k]), z = t >= 0 ? PlCls(t) : 0; float w; rad[k] = PL_RING;
        if (f == PL_GUARDED && k == lead) w = 0; else if (f == PL_GUARDED && men < 2) { w = men++ ? -24.0f : 24.0f; rad[k] = PL_RGUARD; } else if (f == PL_WALL && (z == 0 || z == 3)) w = kLine[line++ & 7]; else if (f == PL_WIDE) { w = kOut[line++ & 7]; rad[k] = PL_RWIDE; } else w = kW[z][c[z]++ & 3];
        if (w > lim) w = lim; if (w < -lim) w = -lim; ang[k] = w;
        int ok = 0; for (int pass = 0; pass < 2 && !ok; ++pass) for (int s = 0; s < 60 && !ok; ++s) { float x = w + (s & 1 ? -1.0f : 1.0f) * (pass ? 5.0f : 10.0f) * (float)((s + 1) / 2); if (lim >= 180.0f) { if (x > 180.0f) x -= 360.0f; if (x < -180.0f) x += 360.0f; } else if (x > lim || x < -lim) continue;
            ok = 1; for (int j = 0; j < k && ok; ++j) { float d = fabsf(x - ang[j]); if (d > 180.0f) d = 360.0f - d; ok = d >= (pass ? 13.0f : 19.0f); } if (ok) ang[k] = x; } }   // 20 degrees apart = 3 m; a full event close to you: 2 m
}
static const char* PlSigName(int sig) { return sig < 1 ? "" : sig <= PL_NSIG ? kPlSig[sig - 1].name : sig - PL_NSIG <= PL_NBAND ? kPlBand[sig - PL_NSIG - 1].name : ""; }
// "Ambush: 2x Ninja, Rogue", "Alpha: 2x Gaki + LATER: Enki"
static void PlSay(const PlOut* o, char* out, int cap) {
    int w = snprintf(out, (size_t)cap, "%s%s%s", o->plan == PL_GARR ? PlTheme(o->theme) : o->sig ? PlSigName(o->sig) : kPlPlan[o->plan], o->theme && o->plan != PL_GARR ? " of the " : "", o->theme && o->plan != PL_GARR ? PlTheme(o->theme) : "");
    for (int part = 0; part < 2; ++part) { const int a = part ? o->n - o->late : 0, b = part ? o->n : o->n - o->late; if (part && a < b && w < cap - 1) w += snprintf(out + w, (size_t)(cap - w), " + LATER");
        for (int i = a, c = 0; i < b && w < cap - 1; ++i) { const int nm = kPlType[PlFind(o->a[i])].name, br = o->brute && i == o->n - 1; int n = 0, before = 0;
            for (int j = a; j < b; ++j) if (kPlType[PlFind(o->a[j])].name == nm && (o->brute && j == o->n - 1) == br) { ++n; before |= j < i; }
            if (before) continue; char q[16] = ""; if (n > 1) snprintf(q, sizeof q, "%dx ", n); w += snprintf(out + w, (size_t)(cap - w), "%s%s%s%s", c++ ? ", " : ": ", br ? "BRUTE " : "", q, kPlName[nm]); } }
}
