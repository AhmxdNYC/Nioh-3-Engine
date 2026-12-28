// rl_kit_game.h - Roguelike kit, the part in the running game: carries out what the run content decides (rl_item.h Orders) and brings the character to a class
// start. It decides nothing itself.
// The rule over everything: the character on the field is only touched while the host says that a run is held, that is, while everything the player really owns
// is put away (KitHost.ready). It is asked directly before EVERY change, not once per order. No answer, no host, a place that was not found, an item the game
// itself would not hand out, a result that does not read back: refuse, say so in the log, and a new piece that went wrong is taken out again. After one fault
// nothing is touched for the rest of the session.
// Everything goes through the game's own functions (rl_kit_calc.h: found by script name), but the stats, which the game's level-up writes the same way, the
// ninjutsu gauges, and an emptied line of the talisman list.
// "My build": his own things stay where they are, and run_ready says 2 instead of 1. Then only a stat step, elixirs, uses and health are his to get (OwnMay); every
// other order and KitClear find no run, by the same question that guards each single change.
// KitFind: any thread, once. All the rest: the game's own thread, never during a load.
#pragma once
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "rl_kit_calc.h"
#include "rl_kit_keys.h"
#include "rl_arts_calc.h"
#include "../common/run_cards_own_calc.h"
#include "../common/move_names/an_names_gen.h"

namespace rl {
namespace kit {

// What the kit needs from the outside. ready: the Trips tool's run_ready(owner) (1 = this owner's run, held and put away; 2 = held, and he keeps what is his). refill: its refill_parts(owner, parts).
struct KitHost {
    void* me;
    int (*ready)(void* me);
    int (*refill)(void* me, uint32_t parts);
    void (*log)(void* me, const char* line);
    int (*dlc)(void* me) = nullptr;  // bit 0, 1: he owns the first, the second DLC. Without it: neither
};
constexpr uint32_t kFillBody = 1, kFillCores = 4;  // N3REFILL_BODY, N3REFILL_CORES

static KitHost g_host;
static Offs g_at;
static KeyOffs g_keys; static bool g_keysOk;  // written before g_can
static volatile LONG g_can = -1;  // Can, -1 = not looked yet
static Keep g_keep;               // tools and talismans of this run
struct MadeGear { uint16_t id, level; };
static MadeGear g_made[256]; static uint32_t g_madeN;  // the gear the kit gave in this run. Everything else in the bag he picked up himself: it is never thrown away in place of a run's piece
static int64_t g_purse[2];        // Amrita and money at the first clear of this hold: what a run adds goes when the next one starts on it. My build: as he came
static bool g_purseOk;            // g_purse is of the run that is on
static int64_t g_paid;            // the last price, until the next one: only that much can be given back
static uint16_t g_had[kThingsMost]; static int g_hadN = -1;  // the things (elixirs, stones) that were there at the first clear of this hold; -1 = no clear on it yet
static uint8_t g_art[kFullArts];  // by line of kFull, what the kit did with it: kArtRun = given in this run, kArtHold = given since his things were put away: the next run on the same hold takes it off the buttons
constexpr uint8_t kArtRun = 1, kArtHold = 2;

inline void Say(const char* f, ...) {
    char b[400]; va_list a;
    if (!g_host.log) return;
    va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
    g_host.log(g_host.me, b);
}
inline void KitInit(const KitHost& h) { g_host = h; }
inline int KitCan() { const LONG c = g_can; return c < 0 ? 0 : (int)c; }
inline int KitFind() {
    if (g_can >= 0) return (int)g_can;
    int can = 0; const uint8_t* m[kPlaceCount] = {}; Offs o; std::memset(&o, 0, sizeof o);
    __try {
        Image im; im.at = (const uint8_t*)GetModuleHandleW(nullptr); im.q = (uint64_t)im.at;
        uint32_t pe; std::memcpy(&pe, im.at + 0x3C, 4); std::memcpy(&im.size, im.at + pe + 80, 4);
        FindPlaces(im, m);
        can = Decode(m, im.at, im.at + im.size, &o);
        if ((can & kCanTalismans) && DecodeSupplies(m[kPlRecover], im.at, im.at + im.size, &o)) can |= kCanSupplies;
        g_keysOk = KeyFind(im, &g_keys);
    } __except (EXCEPTION_EXECUTE_HANDLER) { can = 0; }
    g_at = o;
    InterlockedExchange(&g_can, can);
    Say("RUN KIT found: gear %d, arts %d, ninjutsu %d, stats %d, talismans %d, elixirs %d, soul cores %d, ninjutsu uses %d, Amrita and money %d, paying %d, Guardian Spirits %d, Amrita and Spirit gauge %d, skills to switch on %d, quick slots %d", !!(can & kCanGear), !!(can & kCanSkills), !!(can & kCanNinjutsu),
        !!(can & kCanStats), !!(can & kCanTalismans), !!(can & kCanSupplies), !!(can & kCanCores), !!(can & kCanGauge), !!(can & kCanPurse), !!(can & kCanPay), !!(can & kCanSpirits), !!(can & kCanSpiritGauge), !!(can & kCanSkillActive), !!(can & kCanQuick));
    Say("RUN KIT the player's buttons: %s", g_keysOk ? "found" : "not found, no combos are shown");
    return can;
}

// ---- small readers. Inside the __try of the caller
inline int Ready() { return g_host.ready ? g_host.ready(g_host.me) : 0; }
static bool g_ownOk;  // game thread: the order that runs now is one his own character may get
inline bool OwnRun() { return Ready() == 2; }
inline bool Held() { const int r = Ready(); return r == 1 || (r == 2 && g_ownOk); }
inline bool OwnMay(const Order& o) { return o.item.kind == kItStat ? o.op == kOpRaise : o.item.kind == kItSupply && o.op == kOpGive && o.item.supply != kSupItem; }
inline uint64_t Q(uint64_t a) { return *(const volatile uint64_t*)a; }
template <class T> inline T& At(uint64_t a) { return *(T*)a; }
struct Now { uint64_t items, save, sys, st, data; };  // the player's items and their data, his skills and stats and their data, the game's tables
inline bool Look(Now* n) {
    n->items = Q((uint64_t)g_at.items); n->sys = Q((uint64_t)g_at.player); n->data = Q((uint64_t)g_at.data);
    n->save = n->items ? Q(n->items) : 0; n->st = n->sys ? Q(n->sys) : 0;
    return n->save && n->st && n->data;
}
inline uint64_t Me() { return g_at.me ? ((uint64_t(*)(uint32_t))g_at.me)(0) : 0; }
inline const uint8_t* RowOfItem(const Now& n, uint16_t id) { return ((const uint8_t* (*)(uint64_t, uint32_t))g_at.lookup)(Q(n.data + g_at.itemTable), id); }
inline bool Allowed(uint16_t id) { return ((uint8_t(*)(uint16_t))g_at.allowed)(id) != 0; }
inline int CountOf(uint64_t rec) { return ((int (*)(uint64_t))g_at.count)(rec); }
inline uint32_t BagN(const Now& n) { const uint64_t c = Q(n.save + g_at.bag + g_at.bagN); return c > kGearMax + 1 ? kGearMax + 1 : (uint32_t)c; }
inline uint64_t Rec(const Now& n, uint32_t i) { return n.save + g_at.bag + (uint64_t)i * g_at.bagStep; }
inline uint32_t Worn(uint64_t rec, int style) { return At<uint32_t>(rec + g_at.worn + (uint64_t)style * 4); }
inline int32_t FindWorn(const Now& n, int style, uint32_t slot, int32_t not_) {
    for (uint32_t i = 0; i < BagN(n); ++i) if ((int32_t)i != not_ && At<uint16_t>(Rec(n, i)) && Worn(Rec(n, i), style) == slot) return (int32_t)i;
    return -1;
}

// ---- gear ----
inline bool ByKit(uint64_t rec) {
    const uint16_t id = At<uint16_t>(rec), level = At<uint16_t>(rec + 8);
    for (uint32_t i = 0; i < g_madeN && i < 256; ++i) if (g_made[i].id == id && g_made[i].level == level) return true;
    return false;
}
inline bool Free(const Now& n, uint64_t rec) {  // nobody misses it: not worn, and not a soul core that is on (the game notes those elsewhere)
    if (!At<uint16_t>(rec) || Worn(rec, 0) != (uint32_t)kNotWorn || Worn(rec, 1) != (uint32_t)kNotWorn) return false;
    for (int i = 0; i < kCoreSlots; ++i) if (!(KitCan() & kCanCores) || ((uint64_t(*)(uint64_t, uint8_t))g_at.coreAt)(n.items, (uint8_t)i) == rec) return false;
    return true;
}
inline bool Lies(uint64_t rec) { return At<uint16_t>(rec) && Worn(rec, 0) == (uint32_t)kNotWorn && Worn(rec, 1) == (uint32_t)kNotWorn; }
inline int DropAt(const Now& n, uint32_t i) {
    alignas(16) uint8_t out[0x200] = {};
    if (!Held()) return kNotHeld;
    const int c = CountOf(Rec(n, i));
    ((void (*)(uint64_t, void*, uint32_t, uint32_t, uint8_t))g_at.drop)(n.items, out, i, (uint32_t)(c < 1 ? 1 : c), 0);
    return At<uint16_t>(Rec(n, i)) ? kNotRight : kOk;
}
inline bool Wear(const Now& n, uint32_t slot, uint32_t i, int style) {
    if (!Held()) return false;
    ((void (*)(uint64_t, uint32_t, uint32_t, uint32_t, uint32_t, uint8_t))g_at.wear)(n.items, slot, i, 0, (uint32_t)style, 1);
    return Worn(Rec(n, i), style) == slot;
}
// a bag that is nearly full after very many rooms: what he picked up and does not wear goes, the lowest first, so that the run's next piece has room
inline void Tidy(const Now& n, int level) {
    int things = 0, gone = 0;
    for (uint32_t i = 0; i < BagN(n); ++i) things += At<uint16_t>(Rec(n, i)) != 0;
    if (things <= kBagTidy) return;
    for (int most = level / 2; gone < kTidyAtOnce; most = kLevelTop) {
        for (uint32_t i = 0; i < BagN(n) && gone < kTidyAtOnce; ++i) if (Free(n, Rec(n, i)) && !ByKit(Rec(n, i)) && At<uint16_t>(Rec(n, i) + 8) <= most) { if (DropAt(n, i)) return; ++gone; }
        if (most >= kLevelTop) break;
    }
    Say("RUN KIT %d things in the bag: %d that he picked up and does not wear are thrown away", things, gone);
}
// makes exactly this item and puts it into the bag. *at = its place there
inline int MakeGear(const Now& n, uint16_t id, int level, int kind, uint32_t* at) {
    alignas(16) uint8_t rec[0x200] = {}, out[0x200] = {};
    alignas(16) const GearRow row = RowOf(id, level);
    const uint8_t* r = RowOfItem(n, id); Made m;
    if (!r || r[g_at.itemKind] != kind) return kBadOrder;
    if (!Allowed(id)) return kNotAllowed;
    ((void (*)(const void*, void*, uint16_t, uint32_t, uint32_t, float, uint8_t))g_at.make)(&row, rec, 0, row.level, 8, 0.f, 0);
    ((void (*)(void*, uint8_t))g_at.flag)(rec, 0);
    std::memcpy(&m, rec, sizeof m);
    if (!MadeRight(m, row)) { Say("RUN KIT item 0x%X level %u: the game made 0x%X level %u plus %u instead, not used", id, row.level, m.id, m.level, m.plus); return kNotRight; }
    if (!Held()) return kNotHeld;
    Tidy(n, level);
    if (!Held()) return kNotHeld;
    *at = ~0u;
    ((void* (*)(uint64_t, void*, void*, uint32_t*, uint8_t))g_at.add)(n.items, out, rec, at, 1);
    if (*at > kGearMax || *at >= BagN(n)) return kNoRoom;
    if (At<uint16_t>(Rec(n, *at)) != id || At<uint16_t>(Rec(n, *at) + 8) != row.level) return kNotRight;
    g_made[g_madeN++ % 256] = {id, (uint16_t)row.level};
    return kOk;
}
// the game's slot for a weapon of the run. The player may have changed the order of his two in the game's own menu: the place of the same weapon, or the one where the
// weapon that stays is not; else the run's own place
inline uint32_t WeaponSlot(const Now& n, const Item& it) {
    const int s = StyleOf(it.weapon); uint32_t to = it.place > 0 ? kGsWeapon2 : kGsWeapon;
    static_assert(kGsWeapon == 0 && kGsWeapon2 == 1, "the two places");
    for (uint32_t k = kGsWeapon; k <= kGsWeapon2; ++k) {
        const int32_t i = FindWorn(n, s, k, -1); const uint16_t id = i >= 0 ? At<uint16_t>(Rec(n, (uint32_t)i)) : (uint16_t)0;
        if (id && id == it.mateId) to = k == kGsWeapon ? kGsWeapon2 : kGsWeapon;
        else if (id && id == it.gameId) to = k;
    }
    return to;
}
inline int GiveGear(const Now& n, const Item& it, int op) {
    const bool weapon = it.kind == kItWeapon, ranged = it.kind == kItRanged, acc = it.kind == kItAccessory;
    const uint32_t slot = weapon ? WeaponSlot(n, it) : ranged ? (uint32_t)kGsRanged : acc ? (uint32_t)(kGsAcc + it.slot) : (uint32_t)GameSlotOf(it.slot), beside = slot == kGsWeapon ? kGsWeapon2 : kGsWeapon;
    const int rowKind = weapon ? kRowWeapon : ranged ? kRowRanged : kRowArmour;
    const int from = weapon ? (int)StyleOf(it.weapon) : 0, to = weapon ? from : 1;  // armour, ranged & accessories go into both styles' sets
    int32_t old[2] = {-1, -1}; uint32_t at = 0; bool on = true;
    for (int s = from; s <= to; ++s) old[s] = FindWorn(n, s, slot, -1);
    if (op == kOpRaise) {  // already as good as asked
        for (int s = from; s <= to; ++s) on = on && old[s] >= 0 && At<uint16_t>(Rec(n, (uint32_t)old[s])) == it.gameId && At<uint16_t>(Rec(n, (uint32_t)old[s]) + 8) >= it.level;
        if (on) return kOk;
        on = true;
    }
    const int made = MakeGear(n, it.gameId, it.level, rowKind, &at);
    if (made) return made;
    for (int s = from; s <= to && on; ++s) on = Wear(n, slot, at, s);
    if (!on) {  // back to what he wore; the new one goes
        for (int s = from; s <= to; ++s) if (old[s] >= 0) Wear(n, slot, (uint32_t)old[s], s);
        const int gone = DropAt(n, at);
        Say("RUN KIT item 0x%X could not be put on (slot %u): taken out again: %s", it.gameId, slot, WhyText(gone));
        return gone == kNotHeld ? kNotHeld : kNotRight;
    }
    // the old piece, and for a weapon also what stands beside it when the run knows nothing of it. Only the kit's own: a piece he picked up and put on stays in his bag
    for (int s = from; s <= to; ++s) {
        if (old[s] >= 0 && (uint32_t)old[s] != at && ByKit(Rec(n, (uint32_t)old[s]))) { const int d = DropAt(n, (uint32_t)old[s]); if (d) return d; }
        const int32_t two = weapon ? FindWorn(n, s, beside, (int32_t)at) : -1;
        if (two >= 0 && At<uint16_t>(Rec(n, (uint32_t)two)) != it.mateId && ByKit(Rec(n, (uint32_t)two))) { const int d = DropAt(n, (uint32_t)two); if (d) return d; }
    }
    for (uint32_t i = 0; i < BagN(n); ++i)  // the run's older copy of it, if he had taken that off for something he found
        if (i != at && At<uint16_t>(Rec(n, i)) == it.gameId && ByKit(Rec(n, i)) && Lies(Rec(n, i))) { const int d = DropAt(n, i); if (d) return d; }
    return kOk;
}
inline int TakeGear(const Now& n, const Item& it) {  // the one he wears, else one in the bag. Not there = done
    const uint32_t slot = it.kind == kItWeapon ? WeaponSlot(n, it) : it.kind == kItRanged ? (uint32_t)kGsRanged : it.kind == kItAccessory ? (uint32_t)(kGsAcc + it.slot) : (uint32_t)GameSlotOf(it.slot); int32_t at = -1;
    for (uint32_t i = 0; i < BagN(n); ++i) {
        if (At<uint16_t>(Rec(n, i)) != it.gameId || !ByKit(Rec(n, i))) continue;  // his own find of the same kind stays
        const bool on = it.kind == kItWeapon ? Worn(Rec(n, i), StyleOf(it.weapon)) == slot : Worn(Rec(n, i), 0) == slot || Worn(Rec(n, i), 1) == slot;
        if (at < 0 || on) at = (int32_t)i;
        if (on) break;
    }
    return at < 0 ? kOk : DropAt(n, (uint32_t)at);
}

// ---- Martial Arts, ninjutsu ----
inline bool Has(const Now& n, uint16_t skill) { return ((uint8_t(*)(uint64_t, uint16_t))g_at.has)(n.sys, skill) != 0; }
inline int Learn(const Now& n, uint16_t skill, uint8_t mark = 1) {  // mark: the game shows it as new in its own menu
    if (Has(n, skill)) return kOk;
    if (!((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), skill)) return kBadOrder;
    if (!Held()) return kNotHeld;
    ((void (*)(uint64_t, uint16_t, uint32_t, uint32_t, uint8_t))g_at.learn)(n.sys, skill, 1, 0, mark);
    return Has(n, skill) ? kOk : kNotAllowed;  // the game says nothing when it does not want to
}
// on how many buttons the art is; off = take it from them; other = the art that stands there instead. Each art has one button of its own in the game's table, so
// two arts of a weapon with the same one cannot both be on
inline int Buttons(const Now& n, uint16_t skill, bool off, uint16_t* other = nullptr) {
    const uint64_t row = ((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), skill); int k = 0;
    if (!row) return -1;
    const uint16_t b = At<uint16_t>(row + g_at.rowButton); const int w = At<int8_t>(row + g_at.rowWeapon);
    if (!b || w < 0) return 0;
    for (int i = w < kButtonWeapons ? w : 0; i <= (w < kButtonWeapons ? w : kButtonWeapons - 1); ++i)
        for (int p = 0; p < kPages; ++p) {
            if (!At<uint8_t>(row + g_at.rowPage + (uint64_t)p)) continue;
            const uint16_t on = ((uint16_t(*)(uint64_t, uint32_t, uint32_t, uint16_t))g_at.buttonGet)(n.sys, (uint32_t)i, (uint32_t)p, b);
            if (on != skill) { if (on && other) *other = on; continue; }
            if (off) { if (!Held()) return -2; ((void (*)(uint64_t, uint32_t, uint32_t, uint16_t, uint16_t))g_at.buttonSet)(n.sys, (uint32_t)i, (uint32_t)p, b, 0); }
            ++k;
        }
    return k;
}
// Read only: the command and the stances of an art, by the same rows and the same question as above
inline void SpotOf(const Now& n, uint16_t skill, ArtSpot* a) {
    *a = ArtSpot{};
    const uint64_t row = ((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), skill);
    if (!row) return;
    uint16_t other = 0; const int on = Buttons(n, skill, false, &other);
    a->button = At<uint16_t>(row + g_at.rowButton);
    for (int p = 0; p < kPages; ++p) a->page[p] = At<uint8_t>(row + g_at.rowPage + (uint64_t)p);
    a->over = on > 0 ? 0 : other;
}
inline int KeyChar(uint32_t scan) { const UINT vk = MapVirtualKeyW(scan, MAPVK_VSC_TO_VK), c = vk ? MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) : 0; return c & 0x80000000u ? 0 : (int)c; }
inline int ReadCombosRaw(const Now& n, int padShow, Combos* c) {
    static ArtSpot spot[kArtsAll]; Keys k;  // game thread
    const uint64_t set = Q((uint64_t)g_keys.settings); if (!set) return kNotThere;
    int show = ((int (*)())g_keys.show)();
    if (show != kKsKeyboard && padShow) show = padShow;
    KeysRead(g_keys, set, show, KeyChar, &k);
    for (int i = 0; i < kArtsAll; ++i) SpotOf(n, ArtAt(i / kArtsEach, i % kArtsEach).skill, &spot[i]);
    CombosFill(spot, k, c);
    return kOk;
}
inline int ReadCombos(const Now& n, int padShow, Combos* c) {
    if (!(KitCan() & kCanSkills) || !g_keysOk) return kNoPart;
    __try { return ReadCombosRaw(n, padShow, c); } __except (EXCEPTION_EXECUTE_HANDLER) { g_keysOk = false; return kFault; }  // only the words are gone, not the kit
}
// The Martial Arts of a run (rl_learn_calc.h: three with a weapon, the others one by one). The game has no level number for an art: each further level, follow-up and other
// form is a skill of its own (rl_arts_gen.h root), so an art comes with all of them. It goes only into the empty places of its button: what the player has set in the game's
// own menu stays. Later the buttons are not touched, unless the character was loaded anew and had lost the arts. Arts of a DLC he does not have stay away; a kind of weapon
// that is of a DLC itself was handed out by the game, so its own arts come with it.
inline const char* SkillName(uint16_t id) { for (const AoSkillName& s : k_ao_skills) if (s.id == id) return s.name; return "?"; }
inline int LineOf(uint16_t skill) { const FullArt* a = FullArtOf(skill); return a ? (int)(a - kFull) : -1; }
inline int GroupOf(int line) { int g = 0; while (g < kFullGroups - 1 && line >= kFullAt[g + 1]) ++g; return g; }
inline int ArtOwns(int group) { return (g_host.dlc ? g_host.dlc(g_host.me) : 0) | kFull[kFullAt[group]].dlc; }
// its empty places get it; put = how many
inline int ArtPut(const Now& n, uint16_t id, int* put) {
    const uint64_t row = ((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), id); if (!row) return kBadOrder;
    const uint16_t b = At<uint16_t>(row + g_at.rowButton); const int w = At<int8_t>(row + g_at.rowWeapon);  // the game's own row says where it can lie
    if (!b || w < 0 || w >= kButtonWeapons) return kOk;
    for (int p = 0; p < kPages; ++p) {
        if (!At<uint8_t>(row + g_at.rowPage + (uint64_t)p) || ((uint16_t(*)(uint64_t, uint32_t, uint32_t, uint16_t))g_at.buttonGet)(n.sys, (uint32_t)w, (uint32_t)p, b)) continue;
        if (!Held()) return kNotHeld;
        ((void (*)(uint64_t, uint32_t, uint32_t, uint16_t, uint16_t))g_at.buttonSet)(n.sys, (uint32_t)w, (uint32_t)p, b, id); ++*put;
    }
    return kOk;
}
// the game's own way of putting an art on, once more for one that has all its places already: it makes the character take the new buttons over
inline int ArtsTaken(const Now& n, int group) {
    for (int i = kFullAt[group]; i < kFullAt[group + 1]; ++i) {
        if (!(g_art[i] & kArtRun) || !kFull[i].command || kFull[i].root) continue;
        const uint64_t row = ((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), kFull[i].id); int places = 0;
        for (int p = 0; row && p < kPages; ++p) places += At<uint8_t>(row + g_at.rowPage + (uint64_t)p) != 0;
        if (!places || Buttons(n, kFull[i].id, false) != places) continue;
        if (!Held()) return kNotHeld;
        ((void (*)(uint16_t, uint8_t))g_at.button)(kFull[i].id, 1);
        return kOk;
    }
    return kOk;
}
// one art with its levels, follow-ups and other forms. known = he had the art itself already
inline int ArtTeach(const Now& n, int line, uint8_t mark, bool* known) {
    const uint16_t id = kFull[line].id; const int g = GroupOf(line), owns = ArtOwns(g);
    *known = Has(n, id);
    if (const int w = Learn(n, id, mark)) return w;
    g_art[line] |= kArtRun | kArtHold;
    for (int i = kFullAt[g]; i < kFullAt[g + 1]; ++i) {
        if (kFull[i].root != id || (kFull[i].dlc & ~owns)) continue;
        const int w = Learn(n, kFull[i].id, 0);
        if (w == kNotHeld) return w;
        if (w == kOk) g_art[i] |= kArtRun | kArtHold; else Say("RUN KIT %s: a further level (0x%X) was not given: %s", SkillName(id), kFull[i].id, WhyText(w));
    }
    return kOk;
}
inline int ArtGive(const Now& n, int line, uint8_t mark, bool always) {  // always: also when he has it already (a new run on the same hold)
    bool known = false; int put = 0;
    if (const int w = ArtTeach(n, line, mark, &known)) return w;
    if (known && !always) return kOk;
    if (const int w = ArtPut(n, kFull[line].id, &put)) return w;
    if (put && ArtsTaken(n, GroupOf(line)) == kNotHeld) return kNotHeld;
    Say("RUN KIT %s: on %d places of its button%s", SkillName(kFull[line].id), Buttons(n, kFull[line].id, false), put ? "" : ", none of them was free: what he has set there stays");
    return kOk;
}
// with a weapon that is put on: what works by itself for it, and the arts of this run that the character has lost since (it was loaded anew)
inline int WeaponArts(const Now& n, int weapon) {
    if (!(KitCan() & kCanSkills) || weapon < 0 || weapon >= kWeapons) return kNoPart;
    const int groups[2] = {weapon, StyleOf(weapon) ? -1 : kFullSamurai};
    for (int g : groups) for (int i = g < 0 ? 0 : kFullAt[g]; g >= 0 && i < kFullAt[g + 1]; ++i) {
        const FullArt& a = kFull[i];
        if (a.root || Has(n, a.id)) continue;
        int w = kOk;
        if (g_art[i] & kArtRun) w = ArtGive(n, i, 0, false);
        else if (!a.command && !(a.dlc & ~ArtOwns(g))) w = Learn(n, a.id, 0);
        if (w == kNotHeld) return w;
    }
    return kOk;
}
inline int DoArt(const Now& n, const Item& it, int op) {
    const int line = LineOf(it.skillId);
    if (op == kOpTake) {
        const int k = Buttons(n, it.skillId, true);
        if (line >= 0) g_art[line] &= (uint8_t)~kArtRun;
        return k == -2 ? kNotHeld : k < 0 ? kBadOrder : Buttons(n, it.skillId, false) ? kNotRight : kOk;
    }
    if (line < 0) return kBadOrder;
    return ArtGive(n, line, 1, op == kOpGive && !(g_art[line] & kArtRun));  // better, or said twice: the buttons are the player's by now
}
inline int NinN() { return KitCan() & kCanGauge ? g_at.gaugeN : 3; }
inline void NinRead(const Now& n, uint16_t s[kNinSlots]) { for (int i = 0; i < kNinSlots; ++i) s[i] = i < NinN() ? At<uint16_t>(n.st + g_at.ninSlot + (uint64_t)i * 2) : 0; }
inline void NinPut(const Now& n, int slot, uint16_t skill) { ((void (*)(uint64_t, uint8_t, uint16_t))g_at.ninSet)(n.sys, (uint8_t)slot, skill); }
inline int GaugeUp(int slot, int uses, int back) {
    const uint64_t me = Me(); if (!(KitCan() & kCanGauge) || !me || slot < 0 || slot >= g_at.gaugeN) return kNoPart;
    const uint64_t st = Q(me + g_at.status); if (!st) return kNotThere;
    const uint64_t g = ((uint64_t(*)(uint64_t, uint8_t))g_at.gaugeAt)(st + g_at.gauge, (uint8_t)slot); if (!g) return kNotThere;
    if (!Held()) return kNotHeld;
    float& now = At<float>(g + g_at.gaugeNow); now = GaugeBack(now, At<float>(g + g_at.gaugeMax), uses, back);
    return kOk;
}
// a skill of the game that works by itself. Nothing takes one away again, so a run that taught one is not followed by another on the same hold (KitStays)
static bool g_taught;
inline bool SkillOn(const Now& n, uint16_t skill) { return ((uint8_t(*)(uint64_t, uint16_t))g_at.skillActiveGet)(n.sys, skill) != 0; }
inline int DoSkill(const Now& n, const Item& it, int op) {
    if (op == kOpTake) return kOk;
    if (it.amount > 0 && !(KitCan() & kCanSkillActive)) return kNoPart;
    if (!Has(n, it.skillId)) { const int l = Learn(n, it.skillId); if (l) return l; Say("RUN KIT he did not have \"%s\" before", it.name); if (it.amount >= 0) g_taught = true; }
    if (it.amount <= 0 || SkillOn(n, it.skillId)) return kOk;
    if (!Held()) return kNotHeld;
    ((void (*)(uint64_t, uint16_t, uint16_t))g_at.skillActiveSet)(n.sys, it.skillId, 1);  // one of the Skill Management page: learned is not yet switched on
    ((void (*)())g_at.recompute)();
    return SkillOn(n, it.skillId) ? kOk : kNotRight;
}
constexpr uint16_t kSecretArts = 0xAE3E;  // Secret Ninja Arts
inline int DoTool(const Now& n, const Item& it, int op) {
    uint16_t s[kNinSlots]; NinRead(n, s);
    int at = SlotWith(s, NinN(), it.skillId, it.gameId);
    if (op == kOpTake) {
        if (at >= 0) { if (!Held()) return kNotHeld; NinPut(n, at, 0); NinRead(n, s); if (SlotWith(s, NinN(), it.skillId, it.gameId) >= 0) return kNotRight; }
        g_keep.Drop(kItTool, it.gameId, it.skillId);
        return kOk;
    }
    if (at < 0) {
        const int free = SlotFree(s, NinN());
        if (free < 0) return kNoRoom;
        const int l = Learn(n, it.skillId); if (l) return l;  // the game puts a new one into the first free slot by itself
        NinRead(n, s); at = SlotWith(s, NinN(), it.skillId, it.gameId);
        if (at < 0) {
            const int f = SlotFree(s, NinN()); if (f < 0) return kNoRoom;
            if (f >= 3) (void)Learn(n, kSecretArts);  // slots 4 to 6. A game without that skill refuses, then there is no room as before
            if (!Held()) return kNotHeld;
            NinPut(n, f, it.skillId); NinRead(n, s); at = SlotWith(s, NinN(), it.skillId, it.gameId);
            if (at < 0) return kNoRoom;  // slots 4 to 6 want a skill of their own first
        }
        GaugeUp(at, it.amount, 99);
    }
    return g_keep.Set(kItTool, it.gameId, it.skillId, it.amount) ? kOk : kNoRoom;
}

// ---- talismans, elixirs, uses, health ----
inline uint64_t MagicLine(const Now& n, uint16_t id) {
    for (int i = 0; i < g_at.magicN; ++i) { const uint64_t r = n.save + g_at.magic + (uint64_t)i * g_at.magicStep; if (At<uint16_t>(r) == id) return r; }
    return 0;
}
inline int TalismanTo(const Now& n, uint16_t id, int want) {
    const uint64_t l = MagicLine(n, id); const int have = l ? CountOf(l) : 0;
    if (have >= want) return kOk;
    alignas(16) uint8_t rec[0x200] = {};
    if (!Held()) return kNotHeld;
    ((void* (*)(void*, uint16_t, uint32_t))g_at.plain)(rec, id, (uint32_t)(want - have));
    ((void (*)(void*, uint8_t))g_at.flag)(rec, 0);
    if (((int (*)(uint64_t, void*))g_at.magicAdd)(n.items, rec) < 0) return kNoRoom;
    const uint64_t a = MagicLine(n, id);
    return a && CountOf(a) == want ? kOk : kNotRight;
}
// ---- the quick slots: what is thrown, drunk or used from the d-pad has to lie on one. The kit takes the first free one of each style; what he moves himself stays where he put it ----
constexpr int kQuickSlots = 16;
static uint16_t g_quick[32]; static int g_quickN;  // what the kit put there: gone again with the next clear
inline uint16_t QuickAt(const Now& n, int style, int i) { return ((uint16_t(*)(uint64_t, int, int))g_at.quickGet)(n.items, i, style); }
inline void QuickPut(int style, int i, uint16_t id) { ((void (*)(uint64_t, int, int, uint16_t))g_at.quickPut)(0, i, style, id); }
inline void QuickOn(const Now& n, uint16_t id) {  // no part of the order: without it he can still set it in the game's own menu
    if (!(KitCan() & kCanQuick) || OwnRun() || !id) return;
    int at[2] = {-1, -1};
    for (int s = 0; s < 2; ++s) {
        for (int i = 0; i < kQuickSlots && at[s] < 0; ++i) if (QuickAt(n, s, i) == id) at[s] = i;
        for (int i = 0; i < kQuickSlots && at[s] < 0; ++i) if (!QuickAt(n, s, i)) { if (!Held()) return; QuickPut(s, i, id); if (QuickAt(n, s, i) != id) break; at[s] = i; }
    }
    bool known = false; for (int i = 0; i < g_quickN; ++i) known = known || g_quick[i] == id;
    if (!known && g_quickN < 32) g_quick[g_quickN++] = id;
    Say("RUN KIT 0x%X lies on quick slot %d (Samurai) and %d (Ninja), -1 = on none", id, at[0], at[1]);
}
inline int QuickOff(const Now& n) {  // before a run on the same hold
    if (KitCan() & kCanQuick) for (int s = 0; s < 2; ++s) for (int i = 0; i < kQuickSlots; ++i) {
        const uint16_t id = QuickAt(n, s, i); bool ours = false; for (int k = 0; k < g_quickN; ++k) ours = ours || (id && g_quick[k] == id);
        if (ours) { if (!Held()) return kNotHeld; QuickPut(s, i, 0); }
    }
    g_quickN = 0; return kOk;
}
inline uint16_t CoreThrows(uint16_t seal, int slot) {  // the item of a worn soul core that is used from the d-pad
    if (!(KitCan() & kCanQuick)) return 0;
    const uint64_t row = ((uint64_t(*)(uint16_t))g_at.quickRow)(seal);
    return row ? (uint16_t)((uint32_t(*)(uint64_t, uint8_t))g_at.quickUse)(row, slot >= 2) : (uint16_t)0;
}
inline int DoTalisman(const Now& n, const Item& it, int op) {
    if (op == kOpTake) {
        const uint64_t l = MagicLine(n, it.gameId);
        if (l) { if (!Held()) return kNotHeld; At<uint16_t>(l) = 0; }  // no id = a free line, as the game itself asks
        g_keep.Drop(kItTalisman, it.gameId, 0);
        return kOk;
    }
    const uint8_t* r = RowOfItem(n, it.gameId);
    if (!r || r[g_at.itemKind] != kRowMagic || r[g_at.itemKind + 1] != kMagicTalisman) return kBadOrder;
    if (!Allowed(it.gameId)) return kNotAllowed;
    const int w = TalismanTo(n, it.gameId, it.amount);
    if (!w) QuickOn(n, it.gameId);
    return w ? w : g_keep.Set(kItTalisman, it.gameId, 0, it.amount) ? kOk : kNoRoom;
}
inline int UsesBack(const Now& n, int back) {
    int bad = kOk;
    if (KitCan() & kCanNinjutsu) {
        uint16_t s[kNinSlots]; NinRead(n, s);
        for (int i = 0; i < NinN(); ++i) {
            if (!s[i]) continue;
            int uses = 0; for (int k = 0; k < g_keep.n; ++k) if (g_keep.k[k].kind == kItTool && (g_keep.k[k].skill == s[i] || g_keep.k[k].id == s[i])) uses = g_keep.k[k].uses;
            const int w = GaugeUp(i, uses, back); if (w) bad = w;
        }
    }
    if (KitCan() & kCanTalismans)
        for (int k = 0; k < g_keep.n; ++k) {
            if (g_keep.k[k].kind != kItTalisman) continue;
            const uint64_t l = MagicLine(n, g_keep.k[k].id); const int have = l ? CountOf(l) : 0;
            const int want = back >= 99 || have + back > g_keep.k[k].uses ? g_keep.k[k].uses : have + back;
            const int w = TalismanTo(n, g_keep.k[k].id, want); if (w) bad = w;
        }
    return bad;
}
// how full a kept tool or talisman is, 0..1; 2 = it cannot be said (not in a slot now), so it gets nothing
inline float FullOf(const Now& n, const Kept& k, const uint16_t slots[kNinSlots], int* slot) {
    if (k.kind == kItTalisman) { const uint64_t l = MagicLine(n, k.id); return KitCan() & kCanTalismans && k.uses > 0 ? (float)(l ? CountOf(l) : 0) / (float)k.uses : 2.f; }
    *slot = SlotWith(slots, NinN(), k.skill, k.id);
    const uint64_t me = Me(), st = me ? Q(me + g_at.status) : 0;
    if (*slot < 0 || !(KitCan() & kCanGauge) || !st) return 2.f;
    const uint64_t g = ((uint64_t(*)(uint64_t, uint8_t))g_at.gaugeAt)(st + g_at.gauge, (uint8_t)*slot);
    const float most = g ? At<float>(g + g_at.gaugeMax) : 0, now = g ? At<float>(g + g_at.gaugeNow) : 0;
    return most > 0 && most <= 100000.f && now >= 0 && now <= most ? now / most : 2.f;
}
inline int OneBack(const Now& n, int which, int amount) {  // nothing to refill = done
    uint16_t s[kNinSlots]; NinRead(n, s);
    for (; amount > 0; --amount) {
        const Kept* low = nullptr; float least = 1.f; int slot = -1;
        for (int k = 0; k < g_keep.n; ++k) {
            const Kept& e = g_keep.k[k]; int at = -1;
            if ((which == kUseTool && e.kind != kItTool) || (which == kUseTalisman && e.kind != kItTalisman)) continue;
            const float f = FullOf(n, e, s, &at);
            if (f < least) { least = f; low = &e; slot = at; }
        }
        if (!low) return kOk;
        int w;
        if (low->kind == kItTool) w = GaugeUp(slot, low->uses, 1);
        else { const uint64_t l = MagicLine(n, low->id); w = TalismanTo(n, low->id, (l ? CountOf(l) : 0) + 1); }
        if (w) return w;
    }
    return kOk;
}
inline int CountItem(const Now& n, uint16_t id) {
    const N3ItOffs& t = g_at.it;
    for (uint32_t i = 0; i < t.n; ++i) { const uint64_t r = n.save + t.list + (uint64_t)i * t.size; if (At<uint16_t>(r) == id) return CountOf(r); }
    return 0;
}
// ---- the Amrita gauge and the Spirit gauge, the Guardian Spirits ----
struct Gauges { float amrita = -1, force = -1, amritaMost = 0, forceMost = 0; uint64_t amritaAt = 0, forceAt = 0; };  // below 0 = it cannot be said
inline Gauges ReadGauges() {
    Gauges g; const uint64_t me = Me(), st = me ? Q(me + g_at.status) : 0;
    if (!(KitCan() & kCanSpiritGauge) || !st) return g;
    g.amritaAt = st + g_at.amritaGauge; g.forceAt = st + g_at.forceGauge;
    const float a = At<float>(g.amritaAt + 0x14), am = (float)At<int32_t>(st + g_at.amritaMax);
    if (am > 0 && am < 1000000.f && a >= 0 && a <= am) { g.amrita = a; g.amritaMost = am; }
    const uint64_t e = ((uint64_t(*)(uint64_t))g_at.forceEntry)(g.forceAt);  // {now, most}, the one the game itself uses at the moment
    const float f = e ? At<float>(e) : -1, fm = e ? At<float>(e + 4) : 0;
    if (fm > 0 && fm < 1000000.f && f >= 0 && f <= fm * 1.01f) { g.force = f; g.forceMost = fm; }
    return g;
}
inline int SetGauges(const Gauges& g, float amrita, float force) {  // by the game's own functions; below 0 = leave it
    if (g.amrita >= 0 && amrita >= 0 && (uint32_t)amrita != (uint32_t)g.amrita) { if (!Held()) return kNotHeld; ((void (*)(uint64_t, uint32_t))g_at.amritaGaugeSet)(g.amritaAt, (uint32_t)(amrita > g.amritaMost ? g.amritaMost : amrita)); }
    if (g.force >= 0 && force >= 0 && force != g.force) { if (!Held()) return kNotHeld; ((void (*)(uint64_t, float))g_at.forceFill)(g.forceAt, force > g.forceMost ? g.forceMost : force); }
    return kOk;
}
inline int GaugesUp(int pct) {
    const Gauges g = ReadGauges();
    if (g.amrita < 0 && g.force < 0) return kNotThere;
    return SetGauges(g, g.amrita < 0 ? -1 : g.amrita + g.amritaMost * (float)pct / 100.f, g.force < 0 ? -1 : g.force + g.forceMost * (float)pct / 100.f);
}
// Only the place of the spirit in his character is written. He does not get it into his collection: the game counts that for its titles, and those are not in the save.
inline int DoSpirit(const Now& n, const Item& it, int op) {
    const uint32_t id = op == kOpTake ? 0u : (uint32_t)it.gameId;
    if (id) {
        const uint64_t row = ((uint64_t(*)(uint64_t, uint32_t))g_at.spiritRow)(Q(n.data + g_at.spiritTable), id);
        if (!row || !(At<uint8_t>(row + g_at.spiritStyle) & (it.slot ? 2 : 1))) return kNotAllowed;  // the game has no such spirit, or it is not one for this style
    }
    if (!Held()) return kNotHeld;
    ((void (*)(uint64_t, uint8_t, uint32_t))g_at.spiritSet)(n.sys, (uint8_t)it.slot, id);
    ((void (*)())g_at.recompute)();
    return At<uint32_t>(n.st + g_at.spirit + (uint64_t)it.slot * 4) == id ? kOk : kNotRight;
}
inline int CoresBack(const Now& n);
inline int DoSupply(const Now& n, const Item& it) {
    if (it.supply == kSupUses) { const int c = CoresBack(n), u = UsesBack(n, it.amount); return u ? u : c; }
    if (it.supply == kSupGauge) return GaugesUp(it.amount);
    if (it.supply >= kUseTool && it.supply <= kUseAny) return OneBack(n, it.supply, it.amount);
    if (it.supply == kSupHealth) return !g_host.refill ? kNoPart : !Held() ? kNotHeld : g_host.refill(g_host.me, kFillBody) == 1 ? kOk : kNotRight;
    const N3ItOffs& t = g_at.it; const uint16_t id = it.supply == kSupElixir && !it.gameId ? t.elixir : it.gameId;
    if (t.other && At<uint8_t>(n.save + t.other)) return kNotAllowed;  // a mode of the game with its own elixir
    const uint8_t* r = RowOfItem(n, id);
    if (!r || (it.supply == kSupElixir && id != t.elixir)) return kBadOrder;
    const int kind = r[g_at.itemKind];
    if (kind == kRowWeapon || kind == kRowWeapon + 1 || kind == kRowArmour || kind == kRowMagic || kind == kRowCore) return kBadOrder;
    if (!Allowed(id)) return kNotAllowed;
    const int most = ((int (*)(const uint8_t*))t.limit)(r), have = CountItem(n, id), give = have + it.amount > most ? most - have : it.amount;
    if (most <= 0 || most > 9999) return kNotRight;
    if (it.supply == kSupElixir) QuickOn(n, id);
    if (give <= 0) return kOk;  // he carries all he can
    alignas(16) uint8_t rec[0x200] = {}, out[0x200] = {};
    if (!Held()) return kNotHeld;
    ((void* (*)(void*, uint16_t, uint32_t))g_at.plain)(rec, id, (uint32_t)give);
    ((void* (*)(uint64_t, void*, void*, void*, uint8_t))g_at.add)(n.items, out, rec, nullptr, 1);
    return CountItem(n, id) == have + give ? kOk : kNotRight;
}

// ---- stats ----
inline void ReadStats(const Now& n, int s[kStats]) { for (int i = 0; i < kStats; ++i) s[i] = At<int32_t>(n.st + g_at.stat + (uint64_t)i * 4); }
inline int DoStat(const Now& n, const Item& it, int op) {
    int s[kStats]; ReadStats(n, s);
    for (int i = 0; i < kStats; ++i) if (s[i] < 1 || s[i] > 999) return kNotRight;
    const int to = StatTo(s[it.stat], op, it.amount);
    if (to < 0) return kBadOrder;
    if (!Held()) return kNotHeld;
    const int was = s[it.stat]; s[it.stat] = to;
    At<int32_t>(n.st + g_at.stat + (uint64_t)it.stat * 4) = to; At<int32_t>(n.st + g_at.stat2 + (uint64_t)it.stat * 4) = to;  // the game keeps two copies and its reset writes both
    At<int32_t>(n.st + g_at.level) = OwnRun() ? At<int32_t>(n.st + g_at.level) + to - was : LevelOf(s);  // his own level stays his own, plus the steps
    ((void (*)())g_at.recompute)();
    return At<int32_t>(n.st + g_at.stat + (uint64_t)it.stat * 4) == to ? kOk : kNotRight;
}

// ---- soul cores: not in rl_item.h, so a call of their own. slot 0..7; a fight has the uses of the cores that are on ----
inline int CoreAt(const Now& n, int slot) { const uint64_t r = ((uint64_t(*)(uint64_t, uint8_t))g_at.coreAt)(n.items, (uint8_t)slot); return r ? At<uint16_t>(r) : 0; }
inline int CoreOff(const Now& n, int slot) {
    if (!CoreAt(n, slot)) return kOk;
    if (!Held()) return kNotHeld;
    ((void (*)(uint64_t, uint8_t, uint8_t))g_at.coreOff)(n.items, (uint8_t)slot, 1);
    return CoreAt(n, slot) ? kNotRight : kOk;
}
inline int CoreOn(const Now& n, uint16_t id, int slot, int level) {
    uint32_t at = 0;
    const int off = CoreOff(n, slot); if (off) return off;
    const int made = MakeGear(n, id, level, kRowCore, &at); if (made) return made;
    const uint64_t rec = Rec(n, at);
    if (!((uint8_t(*)(uint8_t, uint64_t))g_at.coreAllowed)((uint8_t)slot, rec)) { DropAt(n, at); return kNotAllowed; }
    if (!Held()) return kNotHeld;
    ((void (*)(uint64_t, uint8_t, uint64_t))g_at.coreWear)(n.items, (uint8_t)slot, rec);
    if (CoreAt(n, slot) != id) { DropAt(n, at); return kNotRight; }
    return kOk;
}
// the game builds its list of uses again whenever a core changes: the talismans are put back as many as they were
inline void TalismansHad(const Now& n, int had[kKeepMax]) { for (int k = 0; k < kKeepMax; ++k) { const uint64_t l = k < g_keep.n && g_keep.k[k].kind == kItTalisman ? MagicLine(n, g_keep.k[k].id) : 0; had[k] = l ? CountOf(l) : 0; } }
inline void TalismansPut(const Now& n, const int had[kKeepMax]) { for (int k = 0; k < g_keep.n; ++k) if (had[k] > 0) TalismanTo(n, g_keep.k[k].id, had[k]); }
inline int CoreJob(const Now& n, uint16_t id, int slot, int level) {
    int had[kKeepMax]; TalismansHad(n, had);
    const int w = id ? CoreOn(n, id, slot, level) : CoreOff(n, slot);
    TalismansPut(n, had);
    if (id && !w) QuickOn(n, CoreThrows(id, slot));
    return w;
}

// after a room: the soul cores the run gave have their uses again. The shared refill builds that list anew too. Not with his own build: his own cores and talismans are filled as before
inline int CoresBack(const Now& n) {
    if (OwnRun() || !(KitCan() & kCanCores) || !g_host.refill) return kOk;
    bool any = false; for (int i = 0; i < kCoreSlots; ++i) any = any || CoreAt(n, i);
    if (!any) return kOk;
    if (!Held()) return kNotHeld;
    int had[kKeepMax]; TalismansHad(n, had);
    const int w = g_host.refill(g_host.me, kFillCores) == 1 ? kOk : kNotRight;
    TalismansPut(n, had);
    return w;
}

// ---- "My build": what he came with. Reads the character only; keep: remembered as the run's tools and talismans, so that "uses back" has something to fill ----
struct OwnNow { n3run::PickOwn own; int level = 0, stat[kStats] = {}; };
inline int ReadOwn(const Now& n, OwnNow* o, bool keep) {
    const int can = KitCan(); n3run::PickOwn w; Keep k;
    o->level = At<int32_t>(n.st + g_at.level); ReadStats(n, o->stat);
    if (o->level < 1 || o->level > 9999) return kNotRight;
    for (int i = 0; i < kStats; ++i) if (o->stat[i] < 1 || o->stat[i] > 999) return kNotRight;
    w.arts = w.ninjutsu = w.talismans = w.cores = -1;
    if (can & kCanSkills) { w.arts = 0; for (const AoSkillName& s : k_ao_skills) if (s.kind == AO_K_MA && Buttons(n, s.id, false) > 0) ++w.arts; }
    if (can & kCanNinjutsu) {
        uint16_t s[kNinSlots]; NinRead(n, s); w.ninjutsu = 0;
        for (int i = 0; i < NinN(); ++i) if (s[i]) { ++w.ninjutsu; k.Set(kItTool, s[i], s[i], kOwnUses); }
    }
    if (can & kCanTalismans) {
        w.talismans = 0;
        for (int i = 0; i < g_at.magicN; ++i) {
            const uint64_t l = n.save + g_at.magic + (uint64_t)i * g_at.magicStep; const uint16_t id = At<uint16_t>(l);
            const uint8_t* r = id ? RowOfItem(n, id) : nullptr; const int c = r ? CountOf(l) : 0;
            if (c < 1 || r[g_at.itemKind] != kRowMagic || r[g_at.itemKind + 1] != kMagicTalisman) continue;
            ++w.talismans; k.Set(kItTalisman, id, 0, c);
        }
    }
    if (can & kCanCores) { w.cores = 0; for (int i = 0; i < kCoreSlots; ++i) w.cores += CoreAt(n, i) != 0; }
    w.known = 1; o->own = w;
    if (keep) { g_keep = k; g_paid = 0; g_purseOk = (can & kCanPurse) != 0; for (int i = 0; i < 2 && g_purseOk; ++i) g_purse[i] = At<int64_t>(n.st + (i ? g_at.money : g_at.amrita)); }
    return kOk;
}

// ---- the class start ----
// again: straight after a run on the same hold. Then the bag was emptied by us before and all that is in it was found in that run, however much it is
static float g_gauge[2] = {-1, -1};
inline int Clear(const Now& n, bool again) {
    int things = 0, s[kStats], w;
    again = again && g_hadN >= 0 && Ready() == 1;
    if (again && g_taught) return kNotAllowed;  // the driver has the character loaded again before (KitStays)
    if (!again) { g_hadN = -1; g_taught = false; g_quickN = 0; }
    else if ((w = QuickOff(n)) != 0) return w;
    for (uint32_t i = 0; i < BagN(n); ++i) things += At<uint16_t>(Rec(n, i)) != 0;
    if (things > kStrangers && !again) { Say("RUN KIT clear: %d things in the bag: that is not a run's bag, nothing touched", things); return kNotRight; }
    for (int i = 0; i < kCoreSlots && (KitCan() & kCanCores); ++i) if ((w = CoreOff(n, i)) != 0) return w;
    for (uint32_t i = 0; i < BagN(n); ++i) if (At<uint16_t>(Rec(n, i)) && (w = DropAt(n, i)) != 0) return w;
    for (int k = g_keep.n - 1; k >= 0; --k) if (g_keep.k[k].kind == kItTalisman) { Item t; t.gameId = g_keep.k[k].id; if ((w = DoTalisman(n, t, kOpTake)) != 0) return w; }
    for (int i = 0; i < 2; ++i) { if (!Held()) return kNotHeld; ((void (*)(uint64_t, uint8_t, uint32_t))g_at.spiritSet)(n.sys, (uint8_t)i, 0); if (At<uint32_t>(n.st + g_at.spirit + (uint64_t)i * 4)) return kNotRight; }
    if (KitCan() & kCanNinjutsu) {
        uint16_t t[kNinSlots]; NinRead(n, t);
        for (int i = 0; i < NinN(); ++i) if (t[i]) { if (!Held()) return kNotHeld; NinPut(n, i, 0); }
        NinRead(n, t); for (int i = 0; i < NinN(); ++i) if (t[i]) return kNotRight;
    }
    // a run before this one on the same hold (a new run straight after a death): its Martial Arts and elixirs. A fresh start has neither
    for (int i = 0; i < kFullArts; ++i) {
        if ((g_art[i] & kArtHold) && kFull[i].command && Buttons(n, kFull[i].id, true) == -2) return kNotHeld;
        g_art[i] &= again ? kArtHold : 0;
    }
    if (KitCan() & kCanSupplies) for (uint32_t i = 0; i < g_at.it.n; ++i) {
        const uint64_t r = n.save + g_at.it.list + (uint64_t)i * g_at.it.size;
        bool found = again; for (int k = 0; k < g_hadN && found; ++k) found = g_had[k] != At<uint16_t>(r);  // stones and the like out of the last run
        if (At<uint16_t>(r) && (At<uint16_t>(r) == g_at.it.elixir || found)) { if (!Held()) return kNotHeld; At<uint16_t>(r) = 0; }  // no id = a free line, as in the list of talismans
    }
    if (!Held()) return kNotHeld;
    ((uint64_t(*)(uint64_t))g_at.reset)(n.sys);  // the game's own: level 1, every stat at its start. What it returns (the Amrita of the old levels) is not paid out
    ((void (*)())g_at.recompute)();
    ReadStats(n, s);
    for (int i = 0; i < kStats; ++i) if (s[i] < kStatLow || s[i] > kStatLow + 2) return kNotRight;
    if (At<int32_t>(n.st + g_at.level) != 1) return kNotRight;
    g_keep.n = 0; g_madeN = 0; g_paid = 0; g_purseOk = (KitCan() & kCanPurse) != 0;
    if (KitCan() & kCanPurse) for (int i = 0; i < 2; ++i) {
        int64_t& have = At<int64_t>(n.st + (i ? g_at.money : g_at.amrita));
        if (!again) { g_purse[i] = have; continue; }
        if (!Held()) return kNotHeld;
        have = g_purse[i];
    }
    const Gauges g = ReadGauges();  // the two gauges: as the first run on this hold found them
    if (!again) { g_gauge[0] = g.amrita; g_gauge[1] = g.force; }
    else if ((w = SetGauges(g, g_gauge[0], g_gauge[1])) != 0) return w;
    if (!again) {
        g_hadN = 0;
        if ((KitCan() & kCanSupplies) && g_at.it.n <= kThingsMost) for (uint32_t i = 0; i < g_at.it.n; ++i) if (const uint16_t id = At<uint16_t>(n.save + g_at.it.list + (uint64_t)i * g_at.it.size)) g_had[g_hadN++] = id;
        if (g_at.it.n > kThingsMost) g_hadN = -1;
    }
    return kOk;
}

// ---- the Amrita of the run: what it added to what was there when it began. Only that can be spent, so in "My build" nothing of his own ----
inline int ReadPurse(const Now& n, int64_t* have, bool* room) {
    if (!g_purseOk) return kNotHeld;
    const int64_t v = At<int64_t>(n.st + g_at.amrita) - g_purse[0]; const N3ItOffs& t = g_at.it;
    *have = v > 0 ? v : 0; *room = false;
    if (!(KitCan() & kCanSupplies) || (t.other && At<uint8_t>(n.save + t.other))) return kOk;
    const uint8_t* r = RowOfItem(n, t.elixir);
    *room = r && Allowed(t.elixir) && CountItem(n, t.elixir) < ((int (*)(const uint8_t*))t.limit)(r);
    return kOk;
}
inline int Pay(const Now& n, int64_t price) {  // by the game's own function, as for a level. Below 0: the last price comes back
    if (!g_purseOk) return kNotHeld;
    const int64_t have = At<int64_t>(n.st + g_at.amrita), to = have - price;
    if (!price || (price < 0 && price != -g_paid) || to < g_purse[0]) return kBadOrder;
    if (!Held()) return kNotHeld;
    ((void (*)(uint64_t, int64_t))g_at.amritaSet)(n.sys, to);
    if (At<int64_t>(n.st + g_at.amrita) != to) return kNotRight;
    g_paid = price > 0 ? price : 0;
    return kOk;
}

inline int One(const Now& n, const Order& o) {
    switch (o.item.kind) {
        case kItWeapon: case kItArmour: case kItRanged: case kItAccessory: {
            const int w = o.op == kOpTake ? TakeGear(n, o.item) : GiveGear(n, o.item, o.op);
            if (!w && o.op != kOpTake && o.item.kind == kItWeapon && WeaponArts(n, o.item.weapon) == kNotHeld) return kNotHeld;  // an art the game refuses does not cost him the weapon
            return w;
        }
        case kItArt: return DoArt(n, o.item, o.op);
        case kItSkill: return DoSkill(n, o.item, o.op);
        case kItTool: return DoTool(n, o.item, o.op);
        case kItTalisman: return DoTalisman(n, o.item, o.op);
        case kItCore: return o.op == kOpRaise ? kOk : CoreJob(n, o.op == kOpTake ? 0 : o.item.gameId, o.item.slot, o.item.level);
        case kItSpirit: return DoSpirit(n, o.item, o.op);
        case kItStat: return DoStat(n, o.item, o.op);
        case kItSupply: return DoSupply(n, o.item);
        default: return kBadOrder;
    }
}
enum Job : int { kJobOrder, kJobClear, kJobCore, kJobPay, kJobMay, kJobOwn, kJobCombos, kJobPurse };  // from kJobMay on they only read
struct Work { Job job; const Order* o; uint16_t id; int slot, level; OwnNow* own = nullptr; Combos* combos = nullptr; int64_t* amrita = nullptr; bool* room = nullptr; };
inline int RunJob(const Work& w) {
    __try {
        Now n;
        if (w.job < kJobMay && !Held()) return kNotHeld;
        if (!Look(&n) || !Me()) return kNotThere;
        switch (w.job) {
            case kJobOrder: return One(n, *w.o);
            case kJobClear: return Clear(n, w.slot != 0);
            case kJobCore: return CoreJob(n, w.id, w.slot, w.level);
            case kJobPay: return Pay(n, *w.amrita);
            case kJobPurse: return ReadPurse(n, w.amrita, w.room);
            case kJobOwn: return ReadOwn(n, w.own, OwnRun());
            case kJobCombos: return ReadCombos(n, w.slot, w.combos);
            case kJobMay: return !RowOfItem(n, w.id) ? kNoId_ : Allowed(w.id) ? kOk : kNotAllowed;
        }
        return kBadOrder;
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_can, 0); return kFault; }
}
inline int Run(const Work& w) {
    g_ownOk = (w.job == kJobOrder && OwnMay(*w.o)) || w.job == kJobPay;
    const int r = RunJob(w);
    g_ownOk = false;
    return r;
}

// ---- what the run loop calls. Game thread ----
// Read only, no run needed: would the game hand him this item at all (story flags, DLC)? Ask before it is offered.
inline bool KitMayHave(uint16_t id) { Work w = {kJobMay, nullptr, id, 0, 0}; return (KitCan() & kCanGear) && (KitCan() & kCanGauge) && id && Run(w) == kOk; }
// Read only, no run needed: his own build. In a run with it, "uses back" fills what it finds here from now on. False = it cannot be read.
inline bool KitOwn(OwnNow* o) {
    const int need = kCanStats | kCanGauge; Work w = {kJobOwn, nullptr, 0, 0, 0, o};
    const int r = (KitCan() & need) != need ? kNoPart : Run(w);
    Say("RUN KIT his own build: %s: level %d, %d Martial Arts, %d ninjutsu, %d talismans, %d soul cores (-1 = not readable)", WhyText(r), o->level, o->own.arts, o->own.ninjutsu, o->own.talismans, o->own.cores);
    return r == kOk;
}
// Read only, no run needed: the button combo of every art as the player's controls are now. padShow: the look of a controller's buttons (KeyShow), 0 = as the game shows them.
inline bool KitCombos(Combos* c, int padShow) { Work w = {kJobCombos, nullptr, 0, padShow, 0, nullptr, c}; return (KitCan() & kCanGauge) && Run(w) == kOk; }
// Read only: the Amrita this run has earned and not spent, and whether he can carry one more elixir. False = this game version cannot be paid, or no run.
inline bool KitPurse(int64_t* have, bool* room) { Work w = {kJobPurse, nullptr, 0, 0, 0, nullptr, nullptr, have, room}; const int need = kCanPay | kCanPurse | kCanGauge; return (KitCan() & need) == need && Ready() && Run(w) == kOk; }
// Takes that much of it. Below 0: gives the last price back, when what was bought could not be handed over.
inline bool KitPay(int64_t price) {
    Work w = {kJobPay, nullptr, 0, 0, 0, nullptr, nullptr, &price}; const int need = kCanPay | kCanPurse | kCanGauge;
    const int r = (KitCan() & need) != need ? kNoPart : Run(w);
    Say("RUN KIT pay %lld Amrita: %s", (long long)price, WhyText(r));
    return r == kOk;
}
// Before the first order of a run: an empty bag, no cores, no spirits, no ninjutsu, level 1, every stat at its start. False = do not start this run.
// again: the run before this one ran on the same hold.
inline bool KitClear(bool again = false) {
    const int need = kCanGear | kCanStats | kCanGauge; Work w = {kJobClear, nullptr, 0, again, 0};
    const int r = (KitCan() & need) != need ? kNoPart : Run(w);
    Say("RUN KIT clear: %s", WhyText(r));
    return r == kOk;
}
// Each order in turn; done[i] = it is so now (also for a card or a trait, where the kit has nothing to do). Returns how many are.
inline int KitDo(const Orders& list, bool* done) {
    int good = 0;
    for (int i = 0; i < list.n && i < kOrdersMax; ++i) {
        const Order& o = list.o[i]; Work w = {kJobOrder, &o, 0, 0, 0};
        int r = Check(o, KitCan());
        if (r == kOk) r = KitCan() & kCanGauge ? Run(w) : kNoPart;  // no way to see whether there is a player: nothing
        const bool ok = r == kOk || r == kNothing;
        if (done) done[i] = ok;
        good += ok;
        if (r != kNothing) Say("RUN KIT %s \"%s\" (item 0x%X, skill 0x%X, level %d, amount %d): %s", o.op == kOpGive ? "give" : o.op == kOpRaise ? "raise" : "take", o.item.name, o.item.gameId, o.item.skillId, (int)o.item.level, (int)o.item.amount, WhyText(r));
    }
    return good;
}
inline bool KitCore(uint16_t id, int slot, int level) {  // id 0 = take the one there off
    Work w = {kJobCore, nullptr, id, slot, level};
    const int r = slot < 0 || slot >= kCoreSlots || (id && (level < 1 || level > kLevelTop)) ? kBadOrder : (KitCan() & (kCanCores | kCanGauge)) != (kCanCores | kCanGauge) ? kNoPart : Run(w);
    Say("RUN KIT soul core 0x%X into slot %d, level %d: %s", id, slot, level, WhyText(r));
    return r == kOk;
}
// Read only, every frame of a fight: one of the two gauges is at least half full.
inline bool KitSpiritHigh() {
    __try { const Gauges g = ReadGauges(); return (g.amrita >= 0 && g.amrita * 2 >= g.amritaMost) || (g.force >= 0 && g.force * 2 >= g.forceMost); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// Read only, every frame of a fight: which talisman of the run has fewer uses than at the last look. After a pause (a room, a load, a new run) it only looks.
inline uint16_t KitUsedTalisman() {
    static struct { uint16_t id; int n; } was[kKeepMax]; static int wasN; static ULONGLONG at;
    const ULONGLONG t = GetTickCount64(); const bool on = at && t - at < 1000; uint16_t used = 0;
    at = t;
    if (!(KitCan() & kCanTalismans) || !(KitCan() & kCanGauge)) return 0;
    __try {
        Now n; if (!Look(&n)) return 0;
        int k = 0;
        for (int i = 0; i < g_keep.n; ++i) {
            if (g_keep.k[i].kind != kItTalisman) continue;
            const uint16_t id = g_keep.k[i].id; const uint64_t l = MagicLine(n, id); const int now = l ? CountOf(l) : 0;
            if (on && k < wasN && was[k].id == id && now < was[k].n) used = id;
            was[k].id = id; was[k++].n = now;
        }
        wasN = k;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return used;
}
// Read only, no run needed: a skill he does not have yet
inline bool KitSkillNew(uint16_t skill) {
    if (!(KitCan() & kCanSkills)) return false;
    __try { Now n; return skill && Look(&n) && !Has(n, skill) && ((uint64_t(*)(uint64_t, uint32_t))g_at.skillRow)(Q(n.data + g_at.skillTable), skill); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// Reads only: a piece in the bag of a class run that the kit did not give and that is above the room by more than the game's own spread. Each one once. For the log: whatever
// it came from, it did not go by the level of the room.
inline bool KitAbove(int level, int over, int* id, int* is) {
    static uint64_t said[32]; static int n = 0; static uint64_t hold = 0;
    if (!(KitCan() & kCanGear) || Ready() != 1 || level < 1) return false;
    __try {
        Now w; if (!Look(&w)) return false;
        if (hold != w.save) { hold = w.save; n = 0; }
        for (uint32_t i = 0; i < BagN(w); ++i) {
            const uint64_t r = Rec(w, i); const uint16_t a = At<uint16_t>(r), l = At<uint16_t>(r + 6);
            if (!a || l <= level + over || l > 1000 || (At<uint32_t>(r + 0x18) & 1u << 21) || ByKit(r)) continue;
            const uint64_t k = (uint64_t)i << 32 | (uint32_t)a << 16 | l; bool old = n >= 32; for (int j = 0; j < n && !old; ++j) old = said[j] == k;
            if (old) continue;
            said[n++] = k; *id = a; *is = l; return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
inline uint32_t KitLostAt() { return KitCan() ? g_at.lost : 0; }  // any thread
inline bool KitStays() { return g_taught; }

}  // namespace kit
}  // namespace rl
