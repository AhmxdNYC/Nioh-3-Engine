// rl_kit_test.cpp - the kit without a game: which orders it takes, the row it makes gear from, the sums; the real finder on the dumps (paths as arguments,
// a missing one is skipped); and every order against a small made-up game, with one question above all: nothing changes while no run is held.
#include "../rl_kit_game.h"
#include "../rl_moves_game.h"
#include "../rl_run_calc.h"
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
static uint8_t rows[10][0x1A0]; static uint16_t rowId[10] = {0x1111, 0x2222, 0x3333, 0x05E7, 0x7777, 0x9999, 0x1112, 0x4444, 0x3009, 0xD4C8};
static const int rowKind[10] = {1, 3, 3, 4, 7, 9, 1, 0x47, 2, 3}; static uint16_t cores[8]; static uint64_t coreRec[8]; static bool learned[0x10000]; static uint16_t activeLvl[0x10000]; static uint16_t btn[23][4]; static uint8_t art[0x100];
static void Wrote() { ++writes; if (held != 1 && !(held == 2 && ownMay)) { ++bad; printf("FAIL: a change while no run is held\n"); } }
static const uint8_t* fLookup(uint64_t, uint32_t id) { for (int i = 0; i < 10; ++i) if (rowId[i] == id) return rows[i]; return nullptr; }
static uint8_t fAllowed(uint16_t id) { return id != refuse; }
static void fMake(const void* row, void* rec, uint16_t, uint32_t, uint32_t, float, uint8_t) { const GearRow* g = (const GearRow*)row; uint16_t* r = (uint16_t*)rec; r[0] = r[1] = g->item; r[4] = (uint16_t)(g->level + lie); r[2] = 1; ((uint32_t*)rec)[0xE8 / 4] = ((uint32_t*)rec)[0xEC / 4] = 0x11; }
static void fFlag(void*, uint8_t) {}
static int fCount(uint64_t r) { return At<uint16_t>(r + 4); }
static void* fAdd(uint64_t, void*, void* rec, uint32_t* at, uint8_t) {
    Wrote(); const uint16_t id = *(uint16_t*)rec; const uint8_t* r = fLookup(0, id);
    if (r[0x182] == 4) { for (int i = 0; i < 50; ++i) { uint8_t* l = save.data() + 0x927D8 + i * 0xE8; if (*(uint16_t*)l == id || !*(uint16_t*)l) { const int c = *(uint16_t*)l ? *(uint16_t*)(l + 4) : 0; std::memcpy(l, rec, 0xE8); *(uint16_t*)(l + 4) = (uint16_t)(c + ((uint16_t*)rec)[2]); return nullptr; } } return nullptr; }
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
static bool full = false; static uint8_t fullRow[kFullArts][0x100]; static uint16_t noLearn;  // all of them, as the game's table has them
static uint64_t fSkillRow(uint64_t, uint32_t s) { if (full) { const FullArt* a = FullArtOf((uint16_t)s); return a ? (uint64_t)fullRow[a - kFull] : 0; } if (real && ArtNo((uint16_t)s) >= 0) return (uint64_t)realRow[ArtNo((uint16_t)s)]; return s == 0xBAD ? 0 : (uint64_t)art; }
static void fLearn(uint64_t, uint16_t s, uint32_t, uint32_t, uint8_t) { Wrote(); learned[s] = !full || s != noLearn; }
static void fSkillActiveSet(uint64_t, uint16_t s, uint16_t lvl) { Wrote(); if (learned[s]) activeLvl[s] = lvl; }
static uint8_t fSkillActiveGet(uint64_t, uint16_t s) { return activeLvl[s] != 0; }
static uint16_t fGet(uint64_t, uint32_t w, uint32_t p, uint16_t b) { return real || full ? realBtn[w][p][b] : btn[w][p]; }
static void fSet(uint64_t, uint32_t w, uint32_t p, uint16_t b, uint16_t s) { Wrote(); if (real || full) { realBtn[w][p][b] = s; return; } btn[w][p] = s; }
static void fButton(uint16_t s, uint8_t) { Wrote(); if (full) { const uint8_t* r = (const uint8_t*)fSkillRow(0, s); for (int p = 0; p < 4; ++p) if (r[0xBA + p]) realBtn[r[0xAC]][p][*(const uint16_t*)(r + 0x2C)] = s; return; } if (real) { const uint8_t* r = realRow[ArtNo(s)]; for (int p = 0; p < 4; ++p) if (r[0xBA + p]) realBtn[r[0xAC]][p][*(const uint16_t*)(r + 0x2C)] = s; return; } for (int p = 0; p < 4; ++p) if (art[0xBA + p]) btn[(int)art[0xAC]][p] = s; }
static void fNin(uint64_t, uint8_t k, uint16_t s) { Wrote(); if (k < 3) *(uint16_t*)(st.data() + 0x14A + k * 2) = s; }
static uint64_t fGauge(uint64_t g, uint8_t k) { return g + 0x10 + k * 0x30; }
static uint64_t fMe(uint32_t) { return (uint64_t)chr.data(); }
static void fRe() {}
static void fSpirit(uint64_t, uint8_t s, uint32_t v) { Wrote(); *(uint32_t*)(st.data() + 0x100 + s * 4) = v; }
static uint8_t spiritRows[3][0x110];  // 219 for the Samurai style, 391 for the Ninja style, 77 for both
static uint64_t fSpiritRow(uint64_t, uint32_t id) { const int i = id == 219 ? 0 : id == 391 ? 1 : id == 77 ? 2 : -1; if (i < 0) return 0; spiritRows[i][0xFC] = (uint8_t)(i + 1); return (uint64_t)spiritRows[i]; }
static void fAmritaGaugeSet(uint64_t g, uint32_t v) { Wrote(); *(float*)(g + 0x14) = (float)v; }
static float g_force[2] = {0, 100};  // now, most
static uint64_t fForceEntry(uint64_t) { return (uint64_t)g_force; }
static void fForceWrite(uint64_t e, float v) { Wrote(); *(float*)e = v; }
static void fForceFill(uint64_t g, float v) { fForceWrite(fForceEntry(g), v); }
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
static uint16_t quick[2][16];
static uint64_t fQuickRow(uint16_t id) { return id == 0x9999 ? 1 : 0; }
static uint32_t fQuickUse(uint64_t, uint8_t yin) { return yin ? 0u : 0x9A9Au; }
static uint16_t fQuickGet(uint64_t, int i, int s) { return i < 16 && s < 2 ? quick[s][i] : (uint16_t)0; }
static void fQuickPut(uint64_t, int i, int s, uint16_t id) { Wrote(); quick[s][i] = id; }
static void fCoreWear(uint64_t, uint8_t s, uint64_t r) { Wrote(); cores[s] = At<uint16_t>(r); coreRec[s] = r; NoMagic(); }
static void fAmrita(uint64_t s, int64_t v) { Wrote(); *(int64_t*)(*(uint64_t*)s + 0x10) = v > 9999999999999 ? 9999999999999 : v < 0 ? 0 : v; }
static int fLimit(const uint8_t*) { return 8; }
static int fReady(void*) { if (askedLeft > 0 && !--askedLeft) held = 0; return held; }
static int fRefill(void*, uint32_t p) { ++refills; if (p == kFillCores) NoMagic(); return p == kFillBody || p == kFillCores; }
static bool verbose = false;
static void fLog(void*, const char* l) { if (verbose) printf("    %s\n", l); }

static void World() {
    save.assign(0x240000, 0); st.assign(0x8000, 0); tables.assign(0x1000, 0); master.assign(64, 0); status_.assign(0x4000, 0); chr.assign(0x1000, 0);
    std::memset(btn, 0, sizeof btn); std::memset(learned, 0, sizeof learned); std::memset(activeLvl, 0, sizeof activeLvl); std::memset(cores, 0, sizeof cores); std::memset(art, 0, sizeof art);
    pSave = (uint64_t)save.data(); pSt = (uint64_t)st.data(); p1 = (uint64_t)&pSave; p2 = (uint64_t)&pSt; p3 = (uint64_t)tables.data(); items = p1; sys = p2; data = p3;
    *(uint64_t*)(save.data() + 0x10 + 0x927C0) = 2500; *(uint64_t*)(chr.data() + 0x3A0) = (uint64_t)status_.data();
    for (int i = 0; i < 40; ++i) { *(uint32_t*)(save.data() + 0x10 + i * 0xF0 + 0xE8) = *(uint32_t*)(save.data() + 0x10 + i * 0xF0 + 0xEC) = 0x11; }
    for (int i = 0; i < 10; ++i) { std::memset(rows[i], 0, sizeof rows[i]); rows[i][0x182] = (uint8_t)rowKind[i]; rows[i][0x183] = 0x13; }
    for (int i = 0; i < 14; ++i) *(int*)(st.data() + 0x94 + i * 4) = 40;
    *(int*)(st.data() + 0x6A50) = 246; *(uint32_t*)(st.data() + 0x100) = 77; *(uint16_t*)(art + 0x2C) = 3; art[0xAC] = 2; art[0xBA] = art[0xBC] = 1;
    for (int k = 0; k < 6; ++k) *(float*)(status_.data() + 0x37C8 + 0x10 + k * 0x30 + 0x18) = 600.f;
    Offs& o = g_at; std::memset(&o, 0, sizeof o);
    o.items = (uint8_t*)&items; o.player = (uint8_t*)&sys; o.data = (uint8_t*)&data;
    o.make = (uint8_t*)fMake; o.flag = (uint8_t*)fFlag; o.allowed = (uint8_t*)fAllowed; o.add = (uint8_t*)fAdd; o.lookup = (uint8_t*)fLookup; o.wear = (uint8_t*)fWear; o.drop = (uint8_t*)fDrop; o.count = (uint8_t*)fCount;
    o.bag = 0x10; o.bagStep = 0xF0; o.bagN = 0x927C0; o.worn = 0xE8; o.itemTable = 0x68; o.itemKind = 0x182;
    o.has = (uint8_t*)fHas; o.learn = (uint8_t*)fLearn; o.button = (uint8_t*)fButton; o.skillRow = (uint8_t*)fSkillRow; o.buttonGet = (uint8_t*)fGet; o.buttonSet = (uint8_t*)fSet; o.skillActiveSet = (uint8_t*)fSkillActiveSet; o.skillActiveGet = (uint8_t*)fSkillActiveGet; o.skillTable = 0x130; o.rowButton = 0x2C; o.rowWeapon = 0xAC; o.rowPage = 0xBA;
    o.ninSet = (uint8_t*)fNin; o.ninSlot = 0x14A; o.spiritSet = (uint8_t*)fSpirit; o.spiritRow = (uint8_t*)fSpiritRow; o.spiritTable = 0x3F0; o.spiritStyle = 0xFC; o.recompute = (uint8_t*)fRe; o.spirit = 0x100; o.reset = (uint8_t*)fReset; o.level = 0x6A50; o.amrita = 0x10; o.money = 0x18; o.amritaSet = (uint8_t*)fAmrita; g_purseOk = false; g_paid = 0; o.stat = 0x94; o.stat2 = 0xB0;
    o.me = (uint8_t*)fMe; o.gaugeAt = (uint8_t*)fGauge; o.status = 0x3A0; o.gauge = 0x37C8; o.gaugeMax = 0x18; o.gaugeNow = 0x14; o.gaugeN = 6;
    o.amritaGauge = 0x148; o.amritaMax = 0x160; o.amritaGaugeSet = (uint8_t*)fAmritaGaugeSet;
    o.forceGauge = 0x1D8; o.forceFill = (uint8_t*)fForceFill; o.forceEntry = (uint8_t*)fForceEntry;
    *(uint32_t*)(status_.data() + 0x160) = 1000; *(float*)(status_.data() + 0x148 + 0x14) = 0.f; g_force[0] = 0.f; g_force[1] = 100.f; g_taught = false;
    o.plain = (uint8_t*)fPlain; o.magicAdd = (uint8_t*)fMagic; o.magic = 0x1E0AD0; o.magicStep = 0xE8; o.magicN = 200;
    o.quickRow = (uint8_t*)fQuickRow; o.quickUse = (uint8_t*)fQuickUse; o.quickGet = (uint8_t*)fQuickGet; o.quickPut = (uint8_t*)fQuickPut; std::memset(quick, 0, sizeof quick); g_quickN = 0;
    o.coreAt = (uint8_t*)fCoreAt; o.coreOff = (uint8_t*)fCoreOff; o.coreAllowed = (uint8_t*)fCoreMay; o.coreWear = (uint8_t*)fCoreWear;
    o.it.list = 0x927D8; o.it.size = 0xE8; o.it.n = 1500; o.it.limit = (uint8_t*)fLimit; o.it.elixir = 0x05E7;
    g_can = kCanAll; g_keep.n = 0; std::memset(g_art, 0, sizeof g_art); held = 1; writes = 0; refuse = 0; refills = 0; askedLeft = -1; lie = noWear = false;
    KitHost h = {nullptr, fReady, fRefill, fLog}; KitInit(h);
}
static Item Gear(int kind, uint16_t id, int where, int level) { Item i; i.kind = (int16_t)kind; i.gameId = id; (kind == kItWeapon ? i.weapon : i.slot) = (int16_t)where; i.level = level; return i; }
static Item Thing(int kind, uint16_t id, uint16_t skill, int amount) { Item i; i.kind = (int16_t)kind; i.gameId = id; i.skillId = skill; i.amount = amount; return i; }
static Item Sup(int s, uint16_t id, int amount) { Item i = Thing(kItSupply, id, 0, amount); i.supply = (int16_t)s; return i; }
static Item St(int s, int amount) { Item i = Thing(kItStat, 0, 0, amount); i.stat = (int16_t)s; return i; }
static bool Do(int op, const Item& i) { Orders o; o.Add(op, i); bool d[kOrdersMax] = {}; const int n = KitDo(o, d); return n == 1 && d[0]; }
static int64_t& Purse(int i) { return *(int64_t*)(st.data() + 0x10 + i * 8); }  // Amrita, money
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
    const Order all[] = {{kOpGive, Gear(kItWeapon, 0x1111, 0, 5)}, {kOpGive, Gear(kItArmour, 0x2222, 0, 5)}, {kOpGive, Thing(kItArt, 0, 0x5766, 0)}, {kOpGive, Thing(kItTool, 0x600, 0x601, 3)}, {kOpGive, Thing(kItTalisman, 0x7777, 0, 3)},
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
    const Item things[] = {Gear(kItWeapon, 0x1111, 0, 5), Gear(kItArmour, 0x2222, 0, 5), Thing(kItArt, 0, 0x5766, 0), Thing(kItTool, 0x600, 0x601, 3), Thing(kItTalisman, 0x7777, 0, 3), St(1, 20), Sup(kSupItem, 0x5E7, 3)};
    for (const Item& t : things) for (int op : {kOpGive, kOpRaise, kOpTake}) {
        World(); btn[2][0] = 0x5766; learned[0x5766] = true; *(uint16_t*)(st.data() + 0x14A) = 0x601; *(uint16_t*)(save.data() + 0x1E0AD0) = 0x7777; *(uint16_t*)(save.data() + 0x1E0AD0 + 4) = 2; *(uint16_t*)(save.data() + 0x10) = 0x1111; *(uint32_t*)(save.data() + 0x10 + 0xE8) = 0;
        Purse(0) = 5000000; Purse(1) = 777; cores[1] = 0x9999; coreRec[1] = (uint64_t)rows[5]; g_hadN = 0; g_purse[0] = g_purse[1] = 1; ++g_madeN;  // also when a class run on the hold before it remembered something
        const auto a = save, b = st, c = status_; held = 2;
        if (t.kind == kItStat && op == kOpRaise) continue;
        const bool said = Do(op, t); Ok(!writes && a == save && b == st && c == status_ && btn[2][0] == 0x5766, "his own things stay"); (void)said;
        Ok(!KitClear() && !KitClear(true) && cores[1] == 0x9999 && Purse(0) == 5000000 && Purse(1) == 777 && !KitCore(0x9999, 0, 5) && !KitCore(0, 0, 0) && !writes && a == save && b == st, "no clear, no core");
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
static void Spend() {  // the shop pays with what the run earned, never with what was there before it
    int64_t have = -1; bool room = false;
    World(); Purse(0) = 1000; held = 0; Ok(!KitPurse(&have, &room) && !KitPay(1) && !writes, "no run, no purse"); held = 1; Ok(!KitPurse(&have, &room) && !KitPay(1) && !writes, "before the run began");
    Ok(KitClear() && KitPurse(&have, &room) && !have && room && !KitPay(1) && Purse(0) == 1000, "nothing earned, nothing to spend");
    Purse(0) += 500; writes = 0; Ok(KitPurse(&have, &room) && have == 500 && !writes, "earned"); Ok(!KitPay(501) && !KitPay(0) && !KitPay(-1) && !writes, "too much");
    Ok(KitPay(200) && Purse(0) == 1300 && writes == 1 && !KitPay(-201) && KitPay(-200) && Purse(0) == 1500 && !KitPay(-200) && KitPay(500) && Purse(0) == 1000 && !KitPay(1), "paid, given back once, never below the start");
    Purse(0) = 900; Ok(KitPurse(&have, &room) && !have && !KitPay(1), "less than at the start");
    Purse(0) = 1400; g_can = kCanAll & ~kCanPay; Ok(!KitPurse(&have, &room) && !KitPay(1) && Purse(0) == 1400, "not found in this game: no shop"); g_can = kCanAll;
    Do(kOpGive, Sup(kSupElixir, 0, 8)); Ok(KitPurse(&have, &room) && !room, "all elixirs he can carry");
    // My build: 5,000,000 of his own. The shop reaches what the run added and nothing else of him; money, stats, bag, everything but the Amrita of the run stays as it was
    World(); held = 2; Purse(0) = 5000000; Purse(1) = 777; OwnNow o; Ok(!KitPay(1) && !writes && KitOwn(&o), "his own build"); const auto a = save, b = st, c = status_;
    Ok(KitPurse(&have, &room) && !have && !KitPay(1) && !KitPay(5000000) && !KitPay(-1) && !writes && a == save && b == st && c == status_, "his own Amrita cannot be spent");
    Purse(0) += 300; Ok(KitPurse(&have, &room) && have == 300 && !KitPay(301) && !writes, "not more than that"); ownMay = true; Ok(KitPay(300) && !KitPay(1) && Purse(0) == 5000000 && a == save && b == st && c == status_, "only what the run added");
    ownMay = false; held = 0; writes = 0; Purse(0) += 300; Ok(!KitPay(100) && !KitPurse(&have, &room) && !writes && Purse(0) == 5000300, "the run is over");
    World(); held = 2; KitOwn(&o); Purse(0) += 300; for (int stop = 1; stop < 3; ++stop) { held = 2; askedLeft = stop; writes = 0; Ok(!KitPay(100) && !held && !writes && Purse(0) == 300, "ended while paying: nothing is taken"); }
}
static void Start() {
    World();
    { Now n; Look(&n); *(uint16_t*)(save.data() + 0x10) = 0x1112; *(uint32_t*)(save.data() + 0x10 + 0xE8) = 0; }
    Ok(KitClear() && Bag() == 0 && StatIs(0) == 5 && *(int*)(st.data() + 0x6A50) == 1 && !*(uint32_t*)(st.data() + 0x100), "clear");
    for (int i = 0; i < 70; ++i) *(uint16_t*)(save.data() + 0x10 + i * 0xF0) = 0x1112;
    writes = 0; Ok(!KitClear() && !writes, "a full bag is somebody's: hands off");
    writes = 0; g_hadN = -1; Ok(!KitClear(true) && !writes, "also when it was never cleared on this hold");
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
    refuse = 0;
    Ok(Do(kOpGive, Gear(kItRanged, 0x3009, 0, 10)) && WornId(0, 13) == 0x3009 && WornId(1, 13) == 0x3009, "ranged weapon, both styles");
    Ok(Do(kOpGive, Gear(kItAccessory, 0xD4C8, 0, 10)) && WornId(0, 9) == 0xD4C8 && WornId(1, 9) == 0xD4C8, "accessory slot 9, both styles");
    Ok(Do(kOpGive, Gear(kItAccessory, 0x3333, 1, 10)) && WornId(0, 10) == 0x3333 && WornId(1, 10) == 0x3333, "accessory slot 10, both styles");
}
static void Again() {  // a second run on the same hold: nothing the first one gave is left
    World(); Purse(0) = 1000; Purse(1) = 20; Ok(KitClear() && Purse(0) == 1000 && Purse(1) == 20, "the first run"); const uint8_t* other = save.data() + 0x927D8 + 7 * 0xE8; *(uint16_t*)other = 0x4444; *(uint16_t*)(other + 4) = 9; btn[3][1] = 0x700; Ok(KitClear(), "with his own thing there"); const uint8_t* found = other + 0xE8; *(uint16_t*)found = 0x4445; for (int i = 5; i < 40; ++i) *(uint16_t*)(save.data() + 0x10 + i * 0xF0) = 0x1112;
    Ok(Do(kOpGive, Thing(kItArt, 0, 0x5766, 0)) && Do(kOpGive, Thing(kItTool, 0x600, 0x601, 6)) && Do(kOpGive, Thing(kItTalisman, 0x7777, 0, 3)) && Do(kOpGive, Sup(kSupElixir, 0, 7)) && Do(kOpGive, Gear(kItWeapon, 0x1111, kSwitchglaive, 5)) && Do(kOpRaise, St(1, 20)), "its things");
    Purse(0) += 400; Purse(1) = 5; { uint8_t* c = save.data() + 0x10 + 39 * 0xF0; *(uint16_t*)c = 0x9999; cores[3] = 0x9999; coreRec[3] = (uint64_t)c; }  // Amrita, money spent, a soul core he found and put on
    Now n; Look(&n); Ok(KitClear(true) && !cores[3] && Purse(0) == 1000 && Purse(1) == 20 && !*(uint16_t*)found && !btn[2][0] && !btn[2][2] && !(g_art[LineOf(0x5766)] & kArtRun) && !CountItem(n, 0x5E7) && !Magic(0x7777) && !*(uint16_t*)(st.data() + 0x14A) && !Bag() && StatIs(1) == 5, "all gone");
    Ok(btn[3][1] == 0x700 && *(uint16_t*)other == 0x4444 && *(uint16_t*)(other + 4) == 9, "what the run did not give stays");
    Ok(Do(kOpGive, Sup(kSupElixir, 0, 3)) && CountItem(n, 0x5E7) == 3 && Do(kOpGive, Thing(kItArt, 0, 0x5766, 0)) && btn[2][0] == 0x5766 && (g_art[LineOf(0x5766)] & kArtRun), "the second run has its own");
    // what a run gave of the new things: spirits, soul cores, the two gauges, a skill. A second run on the same hold begins as the first did
    const auto Amr = []() -> float& { return *(float*)(status_.data() + 0x148 + 0x14); };
    const auto Spi = [](int s) { return *(uint32_t*)(st.data() + 0x100 + s * 4); };
    const auto Spirit = [](uint16_t id, int s) { Item i = Thing(kItSpirit, id, 0, 0); i.slot = (int16_t)s; return i; };
    World(); Amr() = 250.f; g_force[0] = 30.f; Ok(KitClear() && !Spi(0) && !Spi(1), "a class run begins without spirits");
    Ok(Do(kOpGive, Spirit(219, 0)) && Do(kOpGive, Spirit(391, 1)) && Spi(0) == 219 && Spi(1) == 391, "the two spirits");
    writes = 0; Ok(!Do(kOpGive, Spirit(219, 1)) && !Do(kOpGive, Spirit(391, 0)) && !Do(kOpGive, Spirit(500, 0)) && !writes && Spi(0) == 219 && Spi(1) == 391, "a spirit of the other style or none at all: nothing is written");
    Ok(Do(kOpGive, Sup(kSupGauge, 0, 40)) && Amr() == 650.f && g_force[0] == 70.f && KitSpiritHigh() && Do(kOpGive, Sup(kSupGauge, 0, 40)) && Amr() == 1000.f && g_force[0] == 100.f, "the gauges, never above full");
    { Item c = Thing(kItCore, 0x9999, 0, 1); c.slot = 1; c.level = 5; Ok(Do(kOpGive, Thing(kItTalisman, 0x7777, 0, 2)) && Do(kOpGive, c) && cores[1] == 0x9999, "a soul core"); }
    { const int r = refills; Ok(KitUsedTalisman() == 0 && Do(kOpGive, Sup(kSupUses, 0, 1)) && refills == r + 1, "after a room the cores have their uses again"); Now n2; Look(&n2); Ok(MagicLine(n2, 0x7777) && CountOf(MagicLine(n2, 0x7777)) == 2, "and the talismans are still there");
      KitUsedTalisman(); *(uint16_t*)(MagicLine(n2, 0x7777) + 4) = 1; Ok(KitUsedTalisman() == 0x7777 && KitUsedTalisman() == 0, "one of them is used: seen once"); }
    Ok(KitClear(true) && !Spi(0) && !Spi(1) && !cores[1] && Amr() == 250.f && g_force[0] == 30.f, "the next run on this hold: no spirits, no cores, the gauges as at the first start");
    g_can &= ~kCanSpiritGauge; Ok(!Do(kOpGive, Sup(kSupGauge, 0, 40)) && Amr() == 250.f && !KitSpiritHigh(), "a game without the gauges"); g_can = kCanAll;
    held = 2; writes = 0; Ok(!Do(kOpGive, Spirit(219, 0)) && !Do(kOpGive, Thing(kItSkill, 0, 0x500, 0)) && !writes, "his own build gets no spirit and no skill"); { Item c = Thing(kItCore, 0x9999, 0, 1); c.level = 5; Ok(!Do(kOpGive, c) && !writes, "and no soul core"); } held = 1;
    World(); Ok(KitClear() && KitSkillNew(0x500) && !KitStays() && Do(kOpGive, Thing(kItSkill, 0, 0x500, 0)) && !KitSkillNew(0x500) && KitStays(), "a skill he did not have");
    writes = 0; Ok(!KitClear(true) && !writes, "no second run on this hold: nothing takes a skill away"); Ok(KitClear() && !KitStays(), "after the load it may");
    World(); KitClear(); Do(kOpGive, Thing(kItArt, 0, 0x5766, 0)); Do(kOpGive, Sup(kSupElixir, 0, 3)); Look(&n);
    held = 0; writes = 0; Ok(!KitClear() && !writes && btn[2][0] == 0x5766 && CountItem(n, 0x5E7) == 3, "no run, nothing");
}
static void Found() {  // gear he picked up from an enemy and put on himself, in the game's own menu
    const auto put = [](int i, uint16_t id, int level, int style, uint32_t slot) { uint8_t* r = save.data() + 0x10 + i * 0xF0; *(uint16_t*)r = id; *(uint16_t*)(r + 4) = 1; *(uint16_t*)(r + 8) = (uint16_t)level; if (style >= 0) fWear(0, slot, (uint32_t)i, 0, (uint32_t)style, 1); };
    const auto has = [](uint16_t id, int level) { int n = 0; for (int i = 0; i < 40; ++i) { const uint8_t* r = save.data() + 0x10 + i * 0xF0; n += *(const uint16_t*)r == id && *(const uint16_t*)(r + 8) == level; } return n; };
    World(); KitClear(); Do(kOpGive, Gear(kItWeapon, 0x1111, kSwitchglaive, 5)); put(20, 0x1112, 9, 0, 0); put(21, 0x1112, 8, 0, 1);
    Ok(Do(kOpRaise, Gear(kItWeapon, 0x1111, kSwitchglaive, 12)) && WornId(0, 0) == 0x1111 && has(0x1111, 12) == 1 && !has(0x1111, 5), "reforged: the run's weapon is back in his hand, no second copy");
    Ok(has(0x1112, 9) == 1 && has(0x1112, 8) == 1 && WornId(0, 1) == 0x1112, "both finds are still his, the one beside it stays on");
    put(22, 0x2222, 9, 0, 5); fWear(0, 5, 22, 0, 1, 1); Ok(Do(kOpGive, Gear(kItArmour, 0x3333, kBody, 5)) && WornId(0, 5) == 0x3333 && has(0x2222, 9) == 1, "armour he found stays in the bag");
    put(23, 0x3333, 7, 0, 5); Ok(Do(kOpTake, Gear(kItArmour, 0x3333, kBody, 5)) && has(0x3333, 7) == 1 && !has(0x3333, 5), "taken away: the run's own, not his find");
    // a bag that is nearly full: his unworn finds go, the lowest first; what is worn and what the run gave stays
    World(); save.assign(0x240000, 0); for (int i = 0; i < 2500; ++i) { uint8_t* r = save.data() + 0x10 + i * 0xF0; *(uint32_t*)(r + 0xE8) = *(uint32_t*)(r + 0xEC) = 0x11; }
    *(uint64_t*)(save.data() + 0x10 + 0x927C0) = 2500; Do(kOpGive, Gear(kItWeapon, 0x1111, kSwitchglaive, 20));
    for (int i = 30; i < 30 + kBagTidy; ++i) put(i, 0x1112, i % 2 ? 3 : 30, -1, 0);
    put(1000, 0x1112, 3, 1, 0); put(40, 0x9999, 3, -1, 0); /* a core that is on: the bag does not say so */ cores[2] = 0x9999; coreRec[2] = (uint64_t)(save.data() + 0x10 + 40 * 0xF0); const auto count = [](int level) { int n = 0; for (int i = 0; i < 2500; ++i) { const uint8_t* r = save.data() + 0x10 + i * 0xF0; n += *(const uint16_t*)r && *(const uint16_t*)(r + 8) == level; } return n; };
    const int high = count(30), low = count(3);
    Ok(Do(kOpGive, Gear(kItArmour, 0x2222, kBody, 20)) && *(uint16_t*)coreRec[2] == 0x9999 && count(30) == high && count(3) == low - kTidyAtOnce && WornId(1, 0) == 0x1112 && WornId(0, 0) == 0x1111 && WornId(0, 5) == 0x2222, "room is made");
}
static void Skills() {
    World();
    Ok(Do(kOpGive, Thing(kItArt, 0, 0x5766, 0)) && btn[2][0] == 0x5766 && !btn[2][1] && btn[2][2] == 0x5766, "art on its button");
    Ok(Do(kOpTake, Thing(kItArt, 0, 0x5766, 0)) && !btn[2][0] && !btn[2][2] && Do(kOpGive, Thing(kItArt, 0, 0x5766, 0)) && btn[2][0] == 0x5766, "off and on again");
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
    Ok(Do(kOpGive, Thing(kItSkill, 0, 0x2E34, 1)) && learned[0x2E34] && activeLvl[0x2E34] == 1, "passive skill learned and activated");
    Ok(KitStays(), "a skill that was switched on stays until the character is loaded again");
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
    for (int w = 0; w < kWeapons; ++w) {  // the three a weapon comes with: a button each, so all three are on at once; a Samurai weapon has one for the High Stance
        const ArtRowReal* const x = kArtRows + w * kArtsEach; const auto apart = [&](int a, int b) { bool meet = x[a].button == x[b].button; if (meet) { meet = false; for (int p = 0; p < 4; ++p) meet = meet || (x[a].page[p] && x[b].page[p]); } return !meet; };
        Ok(apart(0, 1) && apart(0, 2) && apart(1, 2), "a button each"); Ok(w >= kNinjaSword || x[0].page[0] || x[1].page[0] || x[2].page[0], "one for the High Stance");
    }
    for (int i = 0; i < kArtsAll; ++i) { realRow[i][0xAC] = (uint8_t)kArtRows[i].weapon; *(uint16_t*)(realRow[i] + 0x2C) = (uint16_t)kArtRows[i].button; std::memcpy(realRow[i] + 0xBA, kArtRows[i].page, 4); }
    Combos c, d; writes = 0; held = 0;
    Ok(KitCombos(&c, 0) && !writes, "read without a run, nothing written"); held = 1;
    for (int i = 0; i < kArtsAll; ++i) Ok(c.t[i][0] && !c.over[i], ArtAt(i / 3, i % 3).name);
    Ok(Is(c, "Swirling Snow", "Hold Triangle (High or Mid Stance)") && Is(c, "Sword Ki", "Hold Triangle") && Is(c, "Water Wheel", "Square, then Triangle (High Stance)") && Is(c, "Flying Monkey", "Square, then Forward + Triangle (Low Stance)") &&
       Is(c, "Swallow's Wing", "Square, then Triangle (Mid or Low Stance)") && Is(c, "Ocean Zephyr", "L1 and hold Circle (Low Stance)") && Is(c, "Haze", "Back + Triangle") && Is(c, "Demon Dance", "R1 after an attack") && Is(c, "Reedcutter", "Circle, then Triangle"), "the default controls");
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
static void Quick() {  // a soul core and a talisman lie on the d-pad, for both styles, once, on free places only; the next run on the same hold starts without them
    World(); quick[1][0] = 0x5555; Ok(KitClear(), "clear");
    Ok(Do(kOpGive, Gear(kItCore, 0x9999, 0, 10)) && quick[0][0] == 0x9A9A && quick[1][0] == 0x5555 && quick[1][1] == 0x9A9A, "the core");
    Ok(Do(kOpGive, Thing(kItTalisman, 0x7777, 0, 3)) && quick[0][1] == 0x7777 && quick[1][2] == 0x7777, "the talisman");
    Ok(Do(kOpGive, Thing(kItTalisman, 0x7777, 0, 4)) && !quick[0][2] && !quick[1][3], "once");
    Ok(KitClear(true) && !quick[0][0] && !quick[0][1] && quick[1][0] == 0x5555 && !quick[1][1] && !quick[1][2], "the next run");
    { Item e; e.kind = kItSupply; e.supply = kSupElixir; e.amount = 1; World(); Ok(KitClear() && Do(kOpGive, e) && Do(kOpGive, e) && quick[0][0] == 0x05E7 && quick[1][0] == 0x05E7 && !quick[0][1], "the elixirs, once"); }
    World(); g_can = kCanAll & ~kCanQuick; Ok(KitClear() && Do(kOpGive, Gear(kItCore, 0x9999, 0, 10)) && !quick[0][0], "not found: the core is there all the same");
}
static int owns; static int fDlc(void*) { return owns; }
static int g_gw; static int OnButtons(uint16_t id) { int k = 0; for (const auto& w : realBtn) for (const auto& p : w) for (const uint16_t s : p) k += s == id; return k; }
static int AllButtons() { int k = 0; for (const auto& w : realBtn) for (const auto& p : w) for (const uint16_t s : p) k += s != 0; return k; }
static Item MoveOf(int line) { Item i = Thing(kItArt, 0, kFull[line].id, 0); i.weapon = (int16_t)(FactOf(line).group < kWeapons ? FactOf(line).group : 0); return i; }
static void Full() {  // a weapon comes with three Martial Arts, the others one by one, each with all its levels, only on empty buttons; what the player sets is his
    std::memset(fullRow, 0, sizeof fullRow);
    for (int g = 0; g < kFullGroups; ++g) for (int i = kFullAt[g]; i < kFullAt[g + 1]; ++i) { fullRow[i][0xAC] = (uint8_t)(g == kFullSamurai ? 21 : kArtRows[g * kArtsEach].weapon); *(uint16_t*)(fullRow[i] + 0x2C) = kFull[i].command; for (int p = 0; p < 4; ++p) fullRow[i][0xBA + p] = kFull[i].pages >> p & 1; }
    KitHost h = {nullptr, fReady, fRefill, fLog, fDlc}; static rl::Run r; static uint16_t keep[24][4][64]; static MvNow now; int most = 0, least = 99;
    for (int w = 0; w < kWeapons; ++w) for (owns = 0; owns < 4; ++owns) {
        World(); KitInit(h); full = true; noLearn = 0; std::memset(realBtn, 0, sizeof realBtn); g_gw = kArtRows[w * kArtsEach].weapon;
        r = rl::Run{}; r.weapon[StyleOf(w)] = MakeWeapon(w, 0, 5); r.can.own = owns; r.code = 1 + w * 4 + owns;
        const auto start = [&]() { Ok(Do(kOpGive, Gear(kItWeapon, 0x1111, w, 5)) && !AllButtons(), "the weapon alone puts nothing on a button"); for (int i = 0; i < kArtsEach; ++i) { r.rank[w * kArtsEach + i] = 1; Ok(Do(kOpGive, MoveOf(kFullAt[w] + i)), "one of the three"); } };
        const auto right = [&]() {  // exactly what the run knows is learned, with every level of it, and what works by itself
            for (int g = 0; g < kFullGroups; ++g) for (int i = kFullAt[g]; i < kFullAt[g + 1]; ++i) {
                const FullArt& a = kFull[i]; const bool mine = g == w || (g == kFullSamurai && w < 8), dlc = !(a.dlc & ~(owns | kFull[kFullAt[g]].dlc));
                int root = i; if (a.root) root = (int)(FullArtOf(a.root) - kFull);
                Ok(learned[a.id] == (mine && dlc && (a.root ? Learned(r, root) : a.command ? Learned(r, i) : true)), "the arts the run knows and their levels, nothing else");
            } };
        Ok(KitClear(), "clear"); start(); right();
        int three = 0; for (int i = 0; i < kArtsEach; ++i) { const ArtRowReal& q = kArtRows[w * kArtsEach + i]; for (int p = 0; p < 4; ++p) if (q.page[p]) { ++three; Ok(realBtn[g_gw][p][q.button] == ArtAt(w, i).skill, "the three have all their places"); } }
        Ok(AllButtons() == three, "and nothing else is on a button");
        std::memset(&now, 0, sizeof now); now.weapon = w; now.style = w >= 8; Now n; Look(&n); MvArtsRead(n, &now); Ok(now.arts == kArtsEach, "the moves on the screen read them");
        int more = 0;
        for (int k = 0; k < 60; ++k) {  // one after the other, until there is nothing left
            Dice d(r.code, k, 1); const int m = PickMove(r, d, nullptr, 0); if (m < 0) break;
            const uint8_t open = PagesFree(r, m); int places = 0; for (int p = 0; p < 4; ++p) places += open >> p & 1; more += open != 0;
            std::memcpy(keep, realBtn, sizeof keep); LearnMove(r, m); Ok(Do(kOpGive, MoveItem(r, m)), "a new move");
            int other = 0; for (int x = 0; x < 24; ++x) for (int p = 0; p < 4; ++p) for (int b = 0; b < 64; ++b) other += keep[x][p][b] && keep[x][p][b] != realBtn[x][p][b];
            Ok(!other && OnButtons(kFull[m].id) == places, "on its empty places, nothing else moves");
        }
        right(); if (more > most) most = more; if (more < least) least = more; Ok(more >= 7, "enough to learn for a long run");
        std::memset(&now, 0, sizeof now); now.weapon = w; now.style = w >= 8; MvArtsRead(n, &now); Ok(now.arts >= 10 && now.arts <= kMvArts, "the moves on the screen read them all"); for (int i = 0; i < now.arts; ++i) Ok(MvCommandKnown(now.art[i].command) && now.art[i].page && now.art[i].id, "with their buttons");
        // the player's own choice stays, whatever comes after it: a better weapon, a better art, the same order again
        const int p0 = w < 8 ? 2 : 3; uint16_t* const b = realBtn[g_gw][p0]; int at = 0; while (!b[at]) ++at; const uint16_t was = b[at]; b[at] = 0x7777;
        std::memcpy(keep, realBtn, sizeof keep); Ok(Do(kOpRaise, Gear(kItWeapon, 0x1111, w, 9)) && Do(kOpRaise, MoveOf(LineOf(was))) && Do(kOpGive, MoveOf(LineOf(was))) && !std::memcmp(keep, realBtn, sizeof keep), "his own choice of buttons stays");
        b[at] = was; std::memcpy(keep, realBtn, sizeof keep); std::memset(learned, 0, sizeof learned); std::memset(realBtn, 0, sizeof realBtn);  // the character was loaded anew
        Ok(Do(kOpRaise, Gear(kItWeapon, 0x1111, w, 12)), "a better weapon after it"); right(); { int lost = 0; for (int i = 0; i < kFullArts; ++i) lost += (g_art[i] & kArtRun) && kFull[i].command && !kFull[i].root && !OnButtons(kFull[i].id) && kFull[i].pages && PagesFree(r, i); Ok(!lost, "all of them are back on their buttons"); }
        Ok(KitClear(true) && !AllButtons(), "a run on the same hold starts with empty buttons");
        r = rl::Run{}; r.weapon[StyleOf(w)] = MakeWeapon(w, 0, 5); r.can.own = owns; start(); Ok(AllButtons() == three, "and with the three again, not with what the last one had");
    }
    printf("  moves a weapon can learn on empty buttons: %d to %d\n", least, most);
    World(); KitInit(h); full = true; owns = 3; noLearn = 0x4F07; Ok(KitClear() && Do(kOpGive, Gear(kItWeapon, 0x1111, 0, 5)) && !Do(kOpGive, MoveOf(LineOf(0x4F07))) && !learned[0x4F07] && Do(kOpGive, MoveOf(LineOf(0x5766))), "one the game refuses costs neither the weapon nor the others"); noLearn = 0;
    for (int k = 1; k < 40; k += 2) { World(); KitInit(h); full = true; KitClear(); askedLeft = k; Do(kOpGive, Gear(kItWeapon, 0x1111, 1, 5)); for (int i = 0; i < 3; ++i) Do(kOpGive, MoveOf(kFullAt[1] + i)); held = 1; }  // the hold goes in the middle: Wrote() watches
    // his own character: what is on his buttons and what he knows is never touched, neither without a run nor in a run with his own build, also after a run that gave arts
    World(); KitInit(h); full = true; std::memset(realBtn, 0, sizeof realBtn); Ok(KitClear(), "a run"); for (int i = 0; i < 9; ++i) Do(kOpGive, MoveOf(kFullAt[kSword] + i));
    static uint8_t knows[sizeof learned]; std::memset(realBtn, 0, sizeof realBtn); std::memset(learned, 0, sizeof learned);
    for (int i = 0; i < 9; ++i) { const FullArt& a = kFull[kFullAt[kSword] + i]; learned[a.id] = 1; if (a.command) realBtn[0][i % 3][a.command] = a.id; }  // the hold gives his own things back: some of the very same arts, laid out his way
    std::memcpy(knows, learned, sizeof knows); std::memcpy(keep, realBtn, sizeof keep);
    for (int own : {0, 2}) {
        held = own; writes = 0; for (int i = 0; i < 20; ++i) Ok(!Do(kOpGive, MoveOf(kFullAt[kSword] + i)) && !Do(kOpTake, MoveOf(kFullAt[kSword] + i)), "no art for his own character"); Ok(!Do(kOpGive, Gear(kItWeapon, 0x1111, kSword, 5)) && !KitClear() && !KitClear(true), "no weapon and no clear either");
        Ok(!writes && !std::memcmp(knows, learned, sizeof knows) && !std::memcmp(keep, realBtn, sizeof keep), "his arts and buttons are exactly what they were");
    }
    full = false; World();
}
int main(int argc, char** argv) {
    Rules(); Full(); Gates(); Own(); Spend(); Start(); Again(); Found(); Skills(); Combo(); OneUse(); Rest(); Quick();
    for (int i = 1; i < argc; ++i) OnDump(argv[i]);
    printf("rl_kit_test: %s\n", bad ? "FAILED" : "ok");
    return bad ? 1 : 0;
}
