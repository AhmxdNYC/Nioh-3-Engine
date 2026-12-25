// rl_kit_test.cpp - the kit without a game: which orders it takes, the row it makes gear from, the sums; the real finder on the dumps (paths as arguments,
// a missing one is skipped); and every order against a small made-up game, with one question above all: nothing changes while no run is held.
#include "../rl_kit_game.h"
#include "rl_art_rows.h"
#include <cstdlib>
#include <string>
#include <vector>
using namespace rl;
using namespace rl::kit;
static int bad = 0;
static void Ok(bool c, const char* what) { if (!c) { ++bad; printf("FAIL: %s\n", what); } }

// ---- a small made-up game: the same layout, functions that do what the game's do
static std::vector<uint8_t> save, st, tables, master, status_, chr;
static uint64_t pSave, pSt, items, sys, data, p1, p2, p3;
static bool ownMay = false;  // held 2 ("My build"): this order is one that may change something
static int held = 1, writes = 0, refuse = 0, refills = 0, askedLeft = -1; static bool lie = false, noWear = false;
static uint8_t rows[8][0x1A0]; static uint16_t rowId[8] = {0x1111, 0x2222, 0x3333, 0x05E7, 0x7777, 0x9999, 0x1112, 0x4444};
static const int rowKind[8] = {1, 3, 3, 4, 7, 9, 1, 0x47}; static uint16_t cores[8]; static uint64_t coreRec[8]; static bool learned[0x10000]; static uint16_t btn[23][4]; static uint8_t art[0x100];
static void Wrote() { ++writes; if (held != 1 && !(held == 2 && ownMay)) { ++bad; printf("FAIL: a change while no run is held\n"); } }
static const uint8_t* fLookup(uint64_t, uint32_t id) { for (int i = 0; i < 8; ++i) if (rowId[i] == id) return rows[i]; return nullptr; }
static uint8_t fAllowed(uint16_t id) { return id != refuse; }
static void fMake(const void* row, void* rec, uint16_t, uint32_t, uint32_t, float, uint8_t) { const GearRow* g = (const GearRow*)row; uint16_t* r = (uint16_t*)rec; r[0] = r[1] = g->item; r[4] = (uint16_t)(g->level + lie); r[2] = 1; ((uint32_t*)rec)[0xE8 / 4] = ((uint32_t*)rec)[0xEC / 4] = 0x11; }
static void fFlag(void*, uint8_t) {}
static int fCount(uint64_t r) { return At<uint16_t>(r + 4); }
static void* fAdd(uint64_t, void*, void* rec, uint32_t* at, uint8_t) {
    Wrote(); const uint16_t id = *(uint16_t*)rec; const uint8_t* r = fLookup(0, id);
    if (r[0x182] == 4) { for (int i = 0; i < 50; ++i) { uint8_t* l = save.data() + 0x927D8 + i * 0xE8; if (*(uint16_t*)l == id || !*(uint16_t*)l) { const int c = *(uint16_t*)(l + 4); std::memcpy(l, rec, 0xE8); *(uint16_t*)(l + 4) = (uint16_t)(c + ((uint16_t*)rec)[2]); return nullptr; } } return nullptr; }
    for (uint32_t i = 0; i < 40; ++i) { uint8_t* l = save.data() + 0x10 + i * 0xF0; if (!*(uint16_t*)l) { std::memcpy(l, rec, 0xF0); *at = i; return nullptr; } }
    return nullptr;
}
static void fWear(uint64_t, uint32_t slot, uint32_t i, uint32_t, uint32_t style, uint8_t) {
    Wrote(); if (noWear && *(uint16_t*)(save.data() + 0x10 + i * 0xF0) == 0x2222) return;
    for (int k = 0; k < 40; ++k) { uint32_t& w = *(uint32_t*)(save.data() + 0x10 + k * 0xF0 + 0xE8 + style * 4); if (w == slot) w = 0x11; }
    *(uint32_t*)(save.data() + 0x10 + i * 0xF0 + 0xE8 + style * 4) = slot;
}
static void fDrop(uint64_t, void*, uint32_t i, uint32_t, uint8_t) { Wrote(); std::memset(save.data() + 0x10 + i * 0xF0, 0, 0xE8); *(uint32_t*)(save.data() + 0x10 + i * 0xF0 + 0xE8) = *(uint32_t*)(save.data() + 0x10 + i * 0xF0 + 0xEC) = 0x11; }
static uint8_t fHas(uint64_t, uint16_t s) { return learned[s]; }
static bool real = false; static uint8_t realRow[kArtsAll][0x100]; static uint16_t realBtn[24][4][64];  // the 48 arts with the game's own rows
static uint64_t fSkillRow(uint64_t, uint32_t s) { if (real && ArtNo((uint16_t)s) >= 0) return (uint64_t)realRow[ArtNo((uint16_t)s)]; return s == 0xBAD ? 0 : (uint64_t)art; }
static void fLearn(uint64_t, uint16_t s, uint32_t, uint32_t, uint8_t) { Wrote(); learned[s] = true; }
static uint16_t fGet(uint64_t, uint32_t w, uint32_t p, uint16_t b) { return real ? realBtn[w][p][b] : btn[w][p]; }
static void fSet(uint64_t, uint32_t w, uint32_t p, uint16_t, uint16_t s) { Wrote(); btn[w][p] = s; }
static void fButton(uint16_t s, uint8_t) { Wrote(); if (real) { const uint8_t* r = realRow[ArtNo(s)]; for (int p = 0; p < 4; ++p) if (r[0xBA + p]) realBtn[r[0xAC]][p][*(const uint16_t*)(r + 0x2C)] = s; return; } for (int p = 0; p < 4; ++p) if (art[0xBA + p]) btn[(int)art[0xAC]][p] = s; }
static void fNin(uint64_t, uint8_t k, uint16_t s) { Wrote(); if (k < 3) *(uint16_t*)(st.data() + 0x14A + k * 2) = s; }
static uint64_t fGauge(uint64_t g, uint8_t k) { return g + 0x10 + k * 0x30; }
static uint64_t fMe(uint32_t) { return (uint64_t)chr.data(); }
static void fRe() {}
static void fSpirit(uint64_t, uint8_t s, uint32_t v) { Wrote(); *(uint32_t*)(st.data() + 0x100 + s * 4) = v; }
static uint64_t fReset(uint64_t) { Wrote(); for (int i = 0; i < 14; ++i) *(int*)(st.data() + 0x94 + i * 4) = 5; *(int*)(st.data() + 0x6A50) = 1; return 1234; }
static void* fPlain(void* rec, uint16_t id, uint32_t n) { *(uint16_t*)rec = id; ((uint16_t*)rec)[2] = (uint16_t)n; return rec; }
static int fMagic(uint64_t, void* rec) {
    Wrote(); for (int i = 0; i < 200; ++i) { uint8_t* l = save.data() + 0x1E0AD0 + i * 0xE8; const uint16_t id = *(uint16_t*)rec; if (*(uint16_t*)l == id) { *(uint16_t*)(l + 4) = (uint16_t)(*(uint16_t*)(l + 4) + ((uint16_t*)rec)[2]); return i; } if (!*(uint16_t*)l) { std::memcpy(l, rec, 0xE8); return i; } }
    return -1;
}
static void NoMagic() { std::memset(save.data() + 0x1E0AD0, 0, 200 * 0xE8); }  // the game builds that list again from the cores
static uint64_t fCoreAt(uint64_t, uint8_t s) { return cores[s] ? coreRec[s] : 0; }
static uint8_t fCoreMay(uint8_t s, uint64_t) { return s < 4; }
static void fCoreOff(uint64_t, uint8_t s, uint8_t) { Wrote(); cores[s] = 0; NoMagic(); }
static void fCoreWear(uint64_t, uint8_t s, uint64_t r) { Wrote(); cores[s] = At<uint16_t>(r); coreRec[s] = r; NoMagic(); }
static int fLimit(const uint8_t*) { return 8; }
static int fReady(void*) { if (askedLeft > 0 && !--askedLeft) held = 0; return held; }
static int fRefill(void*, uint32_t p) { ++refills; return p == kFillBody; }
static bool verbose = false;
static void fLog(void*, const char* l) { if (verbose) printf("    %s\n", l); }

static void World() {
    save.assign(0x240000, 0); st.assign(0x8000, 0); tables.assign(0x1000, 0); master.assign(64, 0); status_.assign(0x4000, 0); chr.assign(0x1000, 0);
    std::memset(btn, 0, sizeof btn); std::memset(learned, 0, sizeof learned); std::memset(cores, 0, sizeof cores); std::memset(art, 0, sizeof art);
    pSave = (uint64_t)save.data(); pSt = (uint64_t)st.data(); p1 = (uint64_t)&pSave; p2 = (uint64_t)&pSt; p3 = (uint64_t)tables.data(); items = p1; sys = p2; data = p3;
    *(uint64_t*)(save.data() + 0x10 + 0x927C0) = 2500; *(uint64_t*)(chr.data() + 0x3A0) = (uint64_t)status_.data();
    for (int i = 0; i < 40; ++i) { *(uint32_t*)(save.data() + 0x10 + i * 0xF0 + 0xE8) = *(uint32_t*)(save.data() + 0x10 + i * 0xF0 + 0xEC) = 0x11; }
    for (int i = 0; i < 8; ++i) { std::memset(rows[i], 0, sizeof rows[i]); rows[i][0x182] = (uint8_t)rowKind[i]; rows[i][0x183] = 0x13; }
    for (int i = 0; i < 14; ++i) *(int*)(st.data() + 0x94 + i * 4) = 40;
    *(int*)(st.data() + 0x6A50) = 246; *(uint32_t*)(st.data() + 0x100) = 77; *(uint16_t*)(art + 0x2C) = 3; art[0xAC] = 2; art[0xBA] = art[0xBC] = 1;
    for (int k = 0; k < 6; ++k) *(float*)(status_.data() + 0x37C8 + 0x10 + k * 0x30 + 0x18) = 600.f;
    Offs& o = g_at; std::memset(&o, 0, sizeof o);
    o.items = (uint8_t*)&items; o.player = (uint8_t*)&sys; o.data = (uint8_t*)&data;
    o.make = (uint8_t*)fMake; o.flag = (uint8_t*)fFlag; o.allowed = (uint8_t*)fAllowed; o.add = (uint8_t*)fAdd; o.lookup = (uint8_t*)fLookup; o.wear = (uint8_t*)fWear; o.drop = (uint8_t*)fDrop; o.count = (uint8_t*)fCount;
    o.bag = 0x10; o.bagStep = 0xF0; o.bagN = 0x927C0; o.worn = 0xE8; o.itemTable = 0x68; o.itemKind = 0x182;
    o.has = (uint8_t*)fHas; o.learn = (uint8_t*)fLearn; o.button = (uint8_t*)fButton; o.skillRow = (uint8_t*)fSkillRow; o.buttonGet = (uint8_t*)fGet; o.buttonSet = (uint8_t*)fSet; o.skillTable = 0x130; o.rowButton = 0x2C; o.rowWeapon = 0xAC; o.rowPage = 0xBA;
    o.ninSet = (uint8_t*)fNin; o.ninSlot = 0x14A; o.spiritSet = (uint8_t*)fSpirit; o.recompute = (uint8_t*)fRe; o.spirit = 0x100; o.reset = (uint8_t*)fReset; o.level = 0x6A50; o.stat = 0x94; o.stat2 = 0xB0;
    o.me = (uint8_t*)fMe; o.gaugeAt = (uint8_t*)fGauge; o.status = 0x3A0; o.gauge = 0x37C8; o.gaugeMax = 0x18; o.gaugeNow = 0x14; o.gaugeN = 6;
    o.plain = (uint8_t*)fPlain; o.magicAdd = (uint8_t*)fMagic; o.magic = 0x1E0AD0; o.magicStep = 0xE8; o.magicN = 200;
    o.coreAt = (uint8_t*)fCoreAt; o.coreOff = (uint8_t*)fCoreOff; o.coreAllowed = (uint8_t*)fCoreMay; o.coreWear = (uint8_t*)fCoreWear;
    o.it.list = 0x927D8; o.it.size = 0xE8; o.it.n = 50; o.it.limit = (uint8_t*)fLimit; o.it.elixir = 0x05E7;
    g_can = kCanAll; g_keep.n = 0; held = 1; writes = 0; refuse = 0; refills = 0; askedLeft = -1; lie = noWear = false;
    KitHost h = {nullptr, fReady, fRefill, fLog}; KitInit(h);
}
static Item Gear(int kind, uint16_t id, int where, int level) { Item i; i.kind = (int16_t)kind; i.gameId = id; (kind == kItWeapon ? i.weapon : i.slot) = (int16_t)where; i.level = level; return i; }
static Item Thing(int kind, uint16_t id, uint16_t skill, int amount) { Item i; i.kind = (int16_t)kind; i.gameId = id; i.skillId = skill; i.amount = amount; return i; }
static Item Sup(int s, uint16_t id, int amount) { Item i = Thing(kItSupply, id, 0, amount); i.supply = (int16_t)s; return i; }
static Item St(int s, int amount) { Item i = Thing(kItStat, 0, 0, amount); i.stat = (int16_t)s; return i; }
static bool Do(int op, const Item& i) { Orders o; o.Add(op, i); bool d[kOrdersMax] = {}; const int n = KitDo(o, d); return n == 1 && d[0]; }
static int Bag() { int n = 0; for (int i = 0; i < 40; ++i) n += *(uint16_t*)(save.data() + 0x10 + i * 0xF0) != 0; return n; }
static int WornId(int style, uint32_t slot) { Now n; Look(&n); const int32_t i = FindWorn(n, style, slot, -1); return i < 0 ? 0 : At<uint16_t>(Rec(n, (uint32_t)i)); }
static int StatIs(int i) { return *(int*)(st.data() + 0x94 + i * 4); }
static float Gauge(int k) { return *(float*)(status_.data() + 0x37C8 + 0x10 + k * 0x30 + 0x14); }
static int Magic(uint16_t id) { Now n; Look(&n); const uint64_t l = MagicLine(n, id); return l ? CountOf(l) : 0; }

static void Rules() {
    const GearRow r = RowOf(0x1234, 999); const uint8_t* b = (const uint8_t*)&r; int other = 0;
    Ok(*(uint32_t*)(b + 4) == 200 && *(uint16_t*)(b + 0x54) == 0x1234 && b[0x5B] == 1, "row");
    for (int i = 0; i < 0x5C; ++i) other += b[i] && i != 4 && i != 0x54 && i != 0x55 && i != 0x5B;
    Ok(!other, "nothing else in the row");
    Ok(StatTo(40, kOpGive, 15) == 15 && StatTo(15, kOpRaise, 10) == 25 && StatTo(95, kOpRaise, 10) == 99 && StatTo(5, kOpTake, 1) < 0 && StatTo(0, kOpRaise, 5) < 0, "stats");
    int s[kStats] = {5, 5, 5, 5, 5, 5, 5}; Ok(LevelOf(s) == 1, "level 1"); s[0] = 15; s[3] = 15; Ok(LevelOf(s) == 21, "class level");
    Ok(GaugeBack(0, 600, 6, 1) == 100 && GaugeBack(550, 600, 6, 1) == 600 && GaugeBack(1, 600, 6, 99) == 600 && GaugeBack(-1, 600, 6, 1) == -1 && GaugeBack(5, 0, 6, 1) == 5, "one use");
    Order o; o.op = kOpGive; o.item = Gear(kItWeapon, 0, 0, 10); Ok(Check(o, kCanAll) == kNoId_, "no id");
    o.item = Gear(kItWeapon, 1, 0, 0); Ok(Check(o, kCanAll) == kBadOrder, "no level"); o.item.level = 5; Ok(Check(o, kCanAll) == kOk && Check(o, kCanAll & ~kCanGear) == kNoPart, "part");
    o.item = Sup(kSupHealth, 0, 50); Ok(Check(o, kCanAll) == kBadOrder, "part of the health"); o.item = Thing(kItCard, 0, 0, 0); Ok(Check(o, 0) == kNothing, "card");
}
static void Gates() {  // no run: no order, no clear, no core changes anything; and when the run ends in the middle, the rest does not
    const Order all[] = {{kOpGive, Gear(kItWeapon, 0x1111, 0, 5)}, {kOpGive, Gear(kItArmour, 0x2222, 0, 5)}, {kOpGive, Thing(kItArt, 0, 0x500, 0)}, {kOpGive, Thing(kItTool, 0x600, 0x601, 3)}, {kOpGive, Thing(kItTalisman, 0x7777, 0, 3)},
                         {kOpGive, St(1, 20)}, {kOpGive, Sup(kSupElixir, 0x5E7, 3)}, {kOpGive, Sup(kSupHealth, 0, 100)}, {kOpGive, Sup(kSupUses, 0, 99)}};
    for (int stop = 0; stop < 12; ++stop) {
        World(); if (stop) askedLeft = stop; else held = 0;
        Orders l; for (const Order& o : all) l.Add(o.op, o.item);
        bool d[kOrdersMax] = {}; const int n = KitDo(l, d); KitClear(); KitCore(0x9999, 0, 5);
        Ok(n < 9 && held != 1, "a run that ended"); if (!stop) Ok(!n && !writes && !refills && StatIs(1) == 40, "no run, nothing");
    }
    World(); KitHost none = {nullptr, nullptr, nullptr, fLog}; KitInit(none); Ok(!Do(kOpGive, St(1, 20)) && !KitClear() && !writes, "no host, nothing");
    World(); g_can = 0; Ok(!Do(kOpGive, St(1, 20)) && !KitClear() && !writes, "nothing found, nothing");
}
static void Own() {  // "My build": ready says 2. Nothing of his is given, taken, raised or cleared; a stat step, elixirs, uses and health come through
    const Item things[] = {Gear(kItWeapon, 0x1111, 0, 5), Gear(kItArmour, 0x2222, 0, 5), Thing(kItArt, 0, 0x500, 0), Thing(kItTool, 0x600, 0x601, 3), Thing(kItTalisman, 0x7777, 0, 3), St(1, 20), Sup(kSupItem, 0x5E7, 3)};
    for (const Item& t : things) for (int op : {kOpGive, kOpRaise, kOpTake}) {
        World(); btn[2][0] = 0x500; learned[0x500] = true; *(uint16_t*)(st.data() + 0x14A) = 0x601; *(uint16_t*)(save.data() + 0x1E0AD0) = 0x7777; *(uint16_t*)(save.data() + 0x1E0AD0 + 4) = 2; *(uint16_t*)(save.data() + 0x10) = 0x1111; *(uint32_t*)(save.data() + 0x10 + 0xE8) = 0;
        const auto a = save, b = st, c = status_; held = 2;
        if (t.kind == kItStat && op == kOpRaise) continue;
        const bool said = Do(op, t); Ok(!writes && a == save && b == st && c == status_ && btn[2][0] == 0x500, "his own things stay"); (void)said;
        Ok(!KitClear() && !KitCore(0x9999, 0, 5) && !KitCore(0, 0, 0) && !writes && a == save && b == st, "no clear, no core");
    }
    World(); held = 2; ownMay = true; *(int*)(st.data() + 0x6A50) = 300;
    Ok(Do(kOpRaise, St(1, 5)) && StatIs(1) == 45 && *(int*)(st.data() + 0x6A50) == 305, "a stat step: his level goes up by it");
    Ok(Do(kOpGive, Sup(kSupElixir, 0x5E7, 2)) && Do(kOpGive, Sup(kSupHealth, 0, 100)) && refills == 1, "elixirs and health");
    // what he came with: read only, and from then on "uses back" knows it
    for (int i = 0; i < 4; ++i) btn[2][i] = 0;
    { const AoSkillName* m = nullptr; for (const AoSkillName& s : k_ao_skills) if (s.kind == AO_K_MA) { m = &s; break; } btn[2][0] = btn[2][2] = m->id; }
    *(uint16_t*)(st.data() + 0x14C) = 0x611; *(uint16_t*)(save.data() + 0x1E0AD0) = 0x7777; *(uint16_t*)(save.data() + 0x1E0AD0 + 4) = 5; cores[2] = 0x9999; coreRec[2] = (uint64_t)rows[5]; *(uint16_t*)rows[5] = 0x9999;
    ownMay = false; writes = 0; OwnNow o; const auto a = save, b = st;
    Ok(KitOwn(&o) && !writes && a == save && b == st && o.level == 305 && o.stat[1] == 45 && o.own.known && o.own.arts == 1 && o.own.ninjutsu == 1 && o.own.talismans == 1 && o.own.cores == 1, "read"); Ok(g_keep.n == 2, "remembered");
    ownMay = true; *(uint16_t*)(save.data() + 0x1E0AD0 + 4) = 1; Ok(Do(kOpGive, Sup(kSupUses, 0, 1)) && Magic(0x7777) == 2 && Gauge(1) == 150 && Gauge(0) == 0, "one use of each back, a quarter of the gauge");
    Ok(Do(kOpGive, Sup(kUseAny, 0, 1)) && Do(kOpGive, Sup(kSupUses, 0, 99)) && Magic(0x7777) == 5 && Gauge(1) == 600, "all back, never more than he had");
    // outside of a run it reads too and remembers nothing; and a run with a class after it is the normal kind again
    held = 0; ownMay = false; g_keep.n = 0; writes = 0; Ok(KitOwn(&o) && !writes && !g_keep.n && o.own.known, "read without a run");
    held = 1; World(); Ok(KitClear() && Do(kOpGive, Gear(kItWeapon, 0x1111, kSwitchglaive, 5)), "a class run after it");
    World(); *(int*)(st.data() + 0x94) = 0; Ok(!KitOwn(&o), "a character that cannot be read");
    // the run ends in the middle of an order
    for (int stop = 1; stop < 5; ++stop) { World(); held = 2; askedLeft = stop; ownMay = true; const int w = writes; Do(kOpRaise, St(1, 5)); Do(kOpGive, Sup(kSupElixir, 0x5E7, 2)); Ok(held == 0 && writes - w < 2 + stop, "ended in the middle"); ownMay = false; }
}
static void Start() {
    World();
    { Now n; Look(&n); *(uint16_t*)(save.data() + 0x10) = 0x1112; *(uint32_t*)(save.data() + 0x10 + 0xE8) = 0; }
    Ok(KitClear() && Bag() == 0 && StatIs(0) == 5 && *(int*)(st.data() + 0x6A50) == 1 && !*(uint32_t*)(st.data() + 0x100), "clear");
    for (int i = 0; i < 70; ++i) *(uint16_t*)(save.data() + 0x10 + i * 0xF0) = 0x1112;
    writes = 0; Ok(!KitClear() && !writes, "a full bag is somebody's: hands off");
    World(); KitClear();
    Ok(Do(kOpGive, Gear(kItWeapon, 0x1111, kSwitchglaive, 5)) && WornId(0, 0) == 0x1111 && !WornId(1, 0) && Bag() == 1, "samurai weapon");
    Ok(Do(kOpGive, Gear(kItWeapon, 0x1112, kTonfa, 5)) && WornId(1, 0) == 0x1112 && WornId(0, 0) == 0x1111 && Bag() == 2, "ninja weapon");
    Ok(Do(kOpRaise, Gear(kItWeapon, 0x1111, kSwitchglaive, 8)) && Bag() == 2 && WornId(0, 0) == 0x1111, "better level, no second copy");
    writes = 0; Ok(Do(kOpRaise, Gear(kItWeapon, 0x1111, kSwitchglaive, 8)) && !writes, "already so");
    {   // the second place of a style: nothing of the first is lost; whatever the player did with the order of the two, the right one goes
        const auto arm = [](uint16_t id, int place, uint16_t mate, int level) { Item i = Gear(kItWeapon, id, kSwitchglaive, level); i.place = (int16_t)place; i.mateId = mate; return i; };
        const auto turn = [] { Now n; Look(&n); for (uint32_t i = 0; i < BagN(n); ++i) { uint32_t& w = At<uint32_t>(Rec(n, i) + g_at.worn); if (At<uint16_t>(Rec(n, i)) && w < 2) w ^= 1; } };
        rows[3][0x182] = 1; const uint16_t two = 0x05E7;
        Ok(Do(kOpGive, arm(two, 1, 0x1111, 9)) && WornId(0, 0) == 0x1111 && WornId(0, 1) == two && WornId(1, 0) == 0x1112 && Bag() == 3, "a second weapon, the first stays");
        Ok(Do(kOpRaise, arm(two, 1, 0x1111, 12)) && WornId(0, 1) == two && WornId(0, 0) == 0x1111 && Bag() == 3, "the second made better");
        writes = 0; Ok(Do(kOpRaise, arm(two, 1, 0x1111, 12)) && !writes, "the second is so already");
        turn(); Ok(WornId(0, 0) == two && Do(kOpRaise, arm(two, 1, 0x1111, 15)) && WornId(0, 0) == two && WornId(0, 1) == 0x1111 && Bag() == 3, "order changed: made better where it is");
        Ok(Do(kOpGive, arm(0x1112, 1, 0x1111, 15)) && WornId(0, 0) == 0x1112 && WornId(0, 1) == 0x1111 && Bag() == 3, "order changed: the new one takes the place of the one that goes");
        Ok(Do(kOpTake, arm(0x1112, 1, 0, 1)) && !WornId(0, 0) && WornId(0, 1) == 0x1111 && Bag() == 2, "the second taken away");
        turn(); Ok(WornId(0, 0) == 0x1111 && Do(kOpGive, arm(two, 1, 0x1111, 9)) && Do(kOpRaise, arm(0x1111, 0, 0, 9)) && WornId(0, 0) == 0x1111 && !WornId(0, 1) && Bag() == 2, "one the run knows nothing of goes");
        rows[3][0x182] = 4;
    }
    Ok(Do(kOpGive, Gear(kItArmour, 0x2222, kBody, 5)) && WornId(0, 5) == 0x2222 && WornId(1, 5) == 0x2222 && Bag() == 3, "armour, both styles");
    Ok(Do(kOpGive, Gear(kItArmour, 0x3333, kBody, 5)) && WornId(0, 5) == 0x3333 && WornId(1, 5) == 0x3333 && Bag() == 3, "the old piece is gone");
    noWear = true; Ok(!Do(kOpGive, Gear(kItArmour, 0x2222, kBody, 5)) && WornId(0, 5) == 0x3333 && Bag() == 3, "could not be put on: as before"); noWear = false;
    lie = true; writes = 0; Ok(!Do(kOpGive, Gear(kItArmour, 0x2222, kBody, 5)) && !writes, "the game made something else"); lie = false;
    refuse = 0x2222; Ok(!Do(kOpGive, Gear(kItArmour, 0x2222, kBody, 5)) && !KitMayHave(0x2222) && KitMayHave(0x3333) && !KitMayHave(0x5555) && !writes, "not allowed");
    Ok(!Do(kOpGive, Gear(kItWeapon, 0x3333, kSpear, 5)) && !writes, "armour is no weapon");
    Ok(Do(kOpTake, Gear(kItArmour, 0x3333, kBody, 5)) && !WornId(0, 5) && Bag() == 2 && Do(kOpTake, Gear(kItArmour, 0x3333, kBody, 5)), "take");
}
static void Skills() {
    World();
    Ok(Do(kOpGive, Thing(kItArt, 0, 0x500, 0)) && btn[2][0] == 0x500 && !btn[2][1] && btn[2][2] == 0x500, "art on its button");
    Ok(Do(kOpTake, Thing(kItArt, 0, 0x500, 0)) && !btn[2][0] && !btn[2][2] && Do(kOpGive, Thing(kItArt, 0, 0x500, 0)) && btn[2][0] == 0x500, "off and on again");
    Ok(!Do(kOpGive, Thing(kItArt, 0, 0xBAD, 0)), "no such skill");
    Ok(Do(kOpGive, Thing(kItTool, 0x600, 0x601, 6)) && Do(kOpGive, Thing(kItTool, 0x610, 0x611, 3)) && Gauge(0) == 600 && Gauge(1) == 600, "tools");
    Ok(Do(kOpGive, Thing(kItTool, 0x620, 0x621, 3)) && !Do(kOpGive, Thing(kItTool, 0x630, 0x631, 3)), "a slot that is still locked");
    *(float*)(status_.data() + 0x37C8 + 0x10 + 0x14) = 0; Ok(Do(kOpGive, Sup(kSupUses, 0, 1)) && Gauge(0) == 100 && Do(kOpGive, Sup(kSupUses, 0, 99)) && Gauge(0) == 600, "uses back");
    Ok(Do(kOpTake, Thing(kItTool, 0x610, 0x611, 3)) && !*(uint16_t*)(st.data() + 0x14C) && Do(kOpGive, Thing(kItTool, 0x640, 0x641, 3)), "the free place is used");
    Ok(Do(kOpGive, Thing(kItTalisman, 0x7777, 0, 3)) && Magic(0x7777) == 3 && Do(kOpRaise, Thing(kItTalisman, 0x7777, 0, 4)) && Magic(0x7777) == 4, "talisman");
    Ok(!Do(kOpGive, Thing(kItTalisman, 0x05E7, 0, 3)), "an elixir is no talisman");
    *(uint16_t*)(save.data() + 0x1E0AD0 + 4) = 1; Ok(Do(kOpGive, Sup(kSupUses, 0, 1)) && Magic(0x7777) == 2, "one talisman back");
    Ok(KitCore(0x9999, 0, 10) && cores[0] == 0x9999 && Magic(0x7777) == 2 && !KitCore(0x9999, 6, 10) && KitCore(0, 0, 0) && !cores[0] && Magic(0x7777) == 2, "soul core");
    Ok(Do(kOpTake, Thing(kItTalisman, 0x7777, 0, 3)) && !Magic(0x7777) && Do(kOpGive, Sup(kSupUses, 0, 99)) && !Magic(0x7777), "a talisman that is gone stays gone");
}
static uint8_t setMem[0x4000]; static uint64_t pSet; static int show_ = 1;
static int fShow() { return show_; }
static const uint32_t kScans[] = {0x99, 0x12, 0x69, 0x13, 0x96, 0x39, 0x88, 0x21, 0x0D, 0x2A};
static void Bind(uint32_t off, int act, uint32_t shift, uint32_t key) { uint32_t* p = (uint32_t*)(setMem + off + kKeyId[act] * kKeyStep); p[0] = shift; p[1] = key; }
static void Controls() {  // the game's own defaults
    const uint32_t no = kNoKey, pad = 0x2870, kb = 0x2880;
    const uint32_t p[kKeyActs][2] = {{no, 0x30}, {no, 0x7A}, {no, 0x21}, {no, 0x58}, {0x46, 0x30}, {0x1B, 0x30}, {no, 0x02}}, q[kKeyActs][2] = {{no, 0x0B}, {no, 0xB5}, {no, 0x96}, {no, 0x88}, {0x99, 0xB5}, {0x99, 0x0B}, {no, 0x0D}};
    for (int i = 0; i < kKeyActs; ++i) { Bind(pad, i, p[i][0], p[i][1]); Bind(kb, i, q[i][0], q[i][1]); }
    pSet = (uint64_t)setMem; g_keys = KeyOffs{(const uint8_t*)&pSet, (const uint8_t*)fShow, pad, kb, kScans, 5}; g_keysOk = true; show_ = 1;
}
static bool Is(const Combos& c, const char* what, const char* want) {
    for (int i = 0; i < kArtsAll; ++i) if (!std::strcmp(ArtAt(i / 3, i % 3).name, what)) { if (!std::strcmp(c.t[i], want)) return true; printf("  %s: \"%s\", not \"%s\"\n", what, c.t[i], want); return false; }
    return false;
}
static void Combo() {  // the shown combo is the place the kit uses, for every art of all 16 weapons
    World(); real = true; Controls(); std::memset(realBtn, 0, sizeof realBtn); std::memset(realRow, 0, sizeof realRow);
    for (int i = 0; i < kArtsAll; ++i) { realRow[i][0xAC] = (uint8_t)kArtRows[i].weapon; *(uint16_t*)(realRow[i] + 0x2C) = (uint16_t)kArtRows[i].button; std::memcpy(realRow[i] + 0xBA, kArtRows[i].page, 4); }
    Combos c, d; writes = 0; held = 0;
    Ok(KitCombos(&c, 0) && !writes, "read without a run, nothing written"); held = 1;
    for (int i = 0; i < kArtsAll; ++i) Ok(c.t[i][0] && !c.over[i], ArtAt(i / 3, i % 3).name);
    Ok(Is(c, "Swirling Snow", "Hold Triangle (High or Mid Stance)") && Is(c, "Sword Ki", "Hold Triangle") && Is(c, "Water Wheel", "Square, then Triangle (High Stance)") && Is(c, "Flying Monkey", "Square, then Forward + Triangle (Low Stance)") &&
       Is(c, "Thunder Strike", "In the air: hold Triangle") && Is(c, "Ocean Zephyr", "L1 and hold Circle (Low Stance)") && Is(c, "Falcon Kick", "In the air: Back + Triangle") && Is(c, "Demon Dance", "R1 after an attack") && Is(c, "Reedcutter", "Circle, then Triangle"), "the default controls");
    for (int w = 0; w < kWeapons; ++w) {  // one after the other as in a run: each is where its words say, whoever stood there says so and loses it
        for (int i = 0; i < kArtsEach; ++i) {
            const int n = w * kArtsEach + i; const ArtRow& a = ArtAt(w, i);
            KitCombos(&c, 0); const uint16_t was = c.over[n]; const std::string t = c.t[n];
            Item it = Thing(kItArt, 0, a.skill, 0); Ok(Do(kOpGive, it), a.name);
            int on = 0; for (int p = 0; p < 4; ++p) for (int b = 0; b < 64; ++b) if (realBtn[kArtRows[n].weapon][p][b] == a.skill) { ++on; Ok(b == kArtRows[n].button && kArtRows[n].page[p], "the kit's place"); }
            Ok(on == kArtRows[n].page[0] + kArtRows[n].page[1] + kArtRows[n].page[2] + kArtRows[n].page[3], "all its stances");
            KitCombos(&d, 0); Ok(t == d.t[n] && !d.over[n], "the same words after it was given");
            if (was) { const int o = ArtNo(was); Ok(o >= 0 && o / kArtsEach == w && OverOf(c, a.skill)[0], "whose button it was"); }
        }
        for (int i = 0; i < kArtsEach; ++i) for (int k = 0; k < i; ++k) {  // two on the same button in the same stances: the last one has it
            const ArtRowReal &x = kArtRows[w * kArtsEach + k], &y = kArtRows[w * kArtsEach + i]; bool all = x.button == y.button; for (int p = 0; p < 4; ++p) all = all && (!x.page[p] || y.page[p]);
            if (all) Ok(d.over[w * kArtsEach + k] != 0, "the first one says that it lost its button");
        }
    }
    show_ = 2; Ok(KitCombos(&c, 0) && Is(c, "Ocean Zephyr", "LB and hold B (Low Stance)") && KitCombos(&c, kKsPlayStation) && Is(c, "Ocean Zephyr", "L1 and hold Circle (Low Stance)") && KitCombos(&c, kKsNintendo) && Is(c, "Ocean Zephyr", "L and hold A (Low Stance)"), "another pad");
    show_ = 3; Ok(KitCombos(&c, kKsPlayStation) && Is(c, "Sword Ki", "Hold Right Click") && Is(c, "Reedcutter", "Space, then Right Click") && Is(c, "Demon Dance", "Left Shift after an attack"), "a keyboard");
    { char e[8]; snprintf(e, sizeof e, "%c", KeyChar(0x12)); Ok(Is(c, "Heaven Flash", (std::string(e) + " + Left Click (High or Low Stance)").c_str()), "a letter"); }
    show_ = 1; Bind(0x2870, kKaArt1, 0x02, 0x7A); Ok(KitCombos(&c, 0) && Is(c, "Wagon Kick", "R1 + Square"), "changed controls");
    Bind(0x2870, kKaArt1, 0x02, 0x99); Ok(KitCombos(&c, 0) && Is(c, "Wagon Kick", "") && Is(c, "Flying Monkey", "") && Is(c, "Sword Ki", "Hold Triangle"), "an unknown button: nothing, never a guess");
    Bind(0x2870, kKaArt1, 0x40, 0x7A); Ok(KitCombos(&c, 0) && Is(c, "Wagon Kick", ""), "an unknown second button"); Bind(0x2870, kKaArt1, kNoKey, kNoKey); Ok(KitCombos(&c, 0) && Is(c, "Wagon Kick", ""), "nothing bound");
    *(uint16_t*)(realRow[0] + 0x2C) = 77; Ok(KitCombos(&c, 0) && Is(c, "Twisting Spear", ""), "a command nobody knows");
    show_ = 0; Ok(KitCombos(&c, 0) && Is(c, "Sword Ki", ""), "no device"); show_ = 1;
    g_keys.pad = 0x7FFFFFF0; const LONG can = g_can; Ok(!KitCombos(&c, 0) && g_can == can && !g_keysOk && !KitCombos(&c, 0), "a fault takes only the words away"); real = false;
}
static void OneUse() {
    World();
    Ok(Do(kOpGive, Sup(kUseAny, 0, 1)), "nothing there, nothing to refill");
    Do(kOpGive, Thing(kItTool, 0x600, 0x601, 6)); Do(kOpGive, Thing(kItTool, 0x610, 0x611, 3)); Do(kOpGive, Thing(kItTalisman, 0x7777, 0, 4));
    writes = 0; Ok(Do(kOpGive, Sup(kUseAny, 0, 5)) && !writes && Gauge(0) == 600 && Magic(0x7777) == 4, "all full");
    *(float*)(status_.data() + 0x37C8 + 0x10 + 0x14) = 300; *(float*)(status_.data() + 0x37C8 + 0x40 + 0x14) = 100; *(uint16_t*)(save.data() + 0x1E0AD0 + 4) = 1;
    Ok(Do(kOpGive, Sup(kUseTool, 0, 1)) && Gauge(1) == 300 && Gauge(0) == 300 && Magic(0x7777) == 1, "the emptiest tool");
    Ok(Do(kOpGive, Sup(kUseAny, 0, 1)) && Magic(0x7777) == 2 && Gauge(1) == 300, "the emptiest of all");
    Ok(Do(kOpGive, Sup(kUseTalisman, 0, 9)) && Magic(0x7777) == 4 && Gauge(0) == 300, "never above full");
    held = 0; writes = 0; Ok(!Do(kOpGive, Sup(kUseTool, 0, 1)) && Gauge(0) == 300 && !writes, "no run, no use");
}
static void Rest() {
    World();
    Ok(Do(kOpGive, St(kStrength, 15)) && StatIs(3) == 15 && *(int*)(st.data() + 0xB0 + 12) == 15 && Do(kOpRaise, St(kStrength, 10)) && StatIs(3) == 25, "stat");
    Now n; Look(&n);
    Ok(Do(kOpGive, Sup(kSupElixir, 0x5E7, 3)) && CountItem(n, 0x5E7) == 3 && Do(kOpGive, Sup(kSupElixir, 0, 7)) && CountItem(n, 0x5E7) == 8 && Do(kOpGive, Sup(kSupElixir, 0x5E7, 1)), "elixirs up to the limit");
    Ok(!Do(kOpGive, Sup(kSupItem, 0x1111, 1)), "gear is no supply");
    Ok(Do(kOpGive, Sup(kSupHealth, 0, 100)) && refills == 1, "health");
    tables.clear(); g_at.items = (uint8_t*)16; const int w = writes; Ok(!Do(kOpGive, St(kStrength, 20)) && g_can == 0 && writes == w, "a fault turns it off");
}
static void OnDump(const char* path) {
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) { printf("  dump not found - SKIP\n"); return; }
    HANDLE h = CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr); LARGE_INTEGER z; GetFileSizeEx(f, &z);
    Image im; im.at = h ? (const uint8_t*)MapViewOfFile(h, FILE_MAP_READ, 0, 0, 0) : nullptr; im.size = (uint32_t)z.QuadPart;
    if (im.at) {
        uint32_t pe; std::memcpy(&pe, im.at + 0x3C, 4); std::memcpy(&im.q, im.at + pe + 48, 8);
        const uint8_t* m[kPlaceCount]; Offs o; int k = 0; const DWORD t = GetTickCount();
        FindPlaces(im, m); int can = Decode(m, im.at, im.at + im.size, &o);
        for (int i = 0; i < kPlaceCount; ++i) k += m[i] != nullptr;
        if (DecodeSupplies(m[kPlRecover], im.at, im.at + im.size, &o)) can |= kCanSupplies;
        printf("  dump: %d of %d places, can %d of %d, %u ms: make %X drop %X buttonSet %X coreWear %X level +%X elixir %X, %d ninjutsu slots\n", k, (int)kPlaceCount, can, (int)kCanAll, (unsigned)(GetTickCount() - t), (unsigned)(o.make - im.at),
               (unsigned)(o.drop - im.at), (unsigned)(o.buttonSet - im.at), (unsigned)(o.coreWear - im.at), o.level, o.it.elixir, o.gaugeN);
        Ok(k == kPlaceCount && can == kCanAll, path);
        Ok(o.bag == 0x10 && o.bagStep == 0xF0 && o.worn == 0xE8 && o.stat == 0x94 && o.stat2 == 0xB0 && o.spirit == 0x100 && o.ninSlot == 0x14A && o.itemKind == 0x182 && o.skillTable == 0x130 && o.magicN == 200 && o.it.elixir == 0x5E7, "fields");
        KeyOffs ko; const DWORD t2 = GetTickCount(); const bool kf = KeyFind(im, &ko);
        printf("  the player's buttons: %s, %u ms, pad +%X, keyboard +%X, %d keys\n", kf ? "found" : "NOT found", (unsigned)(GetTickCount() - t2), ko.pad, ko.kb, ko.nScan); Ok(kf && ko.nScan > 90 && ko.kb == ko.pad + 16, "buttons");
        if (kf) { char nm[24]; const auto on = [](uint32_t s) { return s == 0x12 ? 'E' : 0; }; KeyName(ko, kKsKeyboard, 0x99, on, nm); Ok(!std::strcmp(nm, "E"), "E"); KeyName(ko, kKsKeyboard, 0x96, on, nm); Ok(!std::strcmp(nm, "Space"), "Space"); KeyName(ko, kKsKeyboard, 0xF0, on, nm); Ok(!std::strcmp(nm, "Esc"), "Esc"); }
        UnmapViewOfFile(im.at);
    }
    if (h) CloseHandle(h);
    CloseHandle(f);
}
int main(int argc, char** argv) {
    Rules(); Gates(); Own(); Start(); Skills(); Combo(); OneUse(); Rest();
    for (int i = 1; i < argc; ++i) OnDump(argv[i]);
    printf("rl_kit_test: %s\n", bad ? "FAILED" : "ok");
    return bad ? 1 : 0;
}
