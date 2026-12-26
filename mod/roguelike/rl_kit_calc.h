// rl_kit_calc.h - Roguelike kit, the part without a running game: where the game's own functions for gear, skills, ninjutsu, stats and soul cores are, the row
// a piece of gear is made from, and the rules of what an order may ask for. Every place is found from the NAME of a script function of the game and the bytes
// around the call (kPlaces: every ?? is a displacement or a call), one (the game's own level reset) by its bytes alone. No game address, no version.
// Pure. Tests: tests/rl_kit_test.cpp (rules, and the finder on the dumps), tests/rl_kit_patterns_test.py (the same table, read independently).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "rl_item.h"
#pragma warning(push)
#pragma warning(disable : 4996)  // strncpy, in headers that C uses too
#include "../common/player_refill_calc.h"
#include "../common/player_items_calc.h"
#pragma warning(pop)

namespace rl {
namespace kit {

// ---- where things are ----
enum PlaceId : int {
    kPlMake = 0, kPlWear, kPlDrop, kPlDropBag, kPlDropCount, kPlDropWorn, kPlBag, kPlSkill, kPlButton, kPlButtonPage, kPlButtonGet, kPlButtonSet,
    kPlNin, kPlNinSlot, kPlSpirit, kPlSpiritSet, kPlGauge, kPlMagic, kPlMagicList, kPlPreset, kPlCore, kPlRecover, kPlReset, kPlAmrita, kPlMoney, kPlAmritaSet,
    kPlSpiritRow, kPlAmritaGauge, kPlSpiritForce, kPlSpiritForceEnt, kPlSkillActiveSet, kPlSkillActiveGet, kPlQuick, kPlQuickPut, kPlaceCount
};
// name: a script function. Else up / call: the function that the call at this offset of an earlier place goes to. look: the place is this near its start.
// Neither (kPlReset): the one place in all code. alt: the same place as another compiler run wrote it.
struct Place { const char* name; int up, call, look; const char* pat; const char* alt; };
static const Place kPlaces[kPlaceCount] = {
    {"Item::AddEquipment", -1, 0, 0x240, "C7 44 24 20 08 00 00 00 48 8B C8 E8 ?? ?? ?? ?? 41 8A D7 48 8D 4D ?? E8 ?? ?? ?? ?? 0F B7 4D ?? E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8B 0D ?? ?? ?? ?? 4C 8D 4C 24 ?? 4C 8D 45 ?? C6 44 24 20 01 48 8D 95 ?? ?? ?? ?? E8 ?? ?? ?? ?? 81 7C 24 ?? C3 09 00 00 77 ??", nullptr},
    {"Item::AddEquipment", -1, 0, 0x240, "48 8B 0D ?? ?? ?? ?? 0F B7 55 ?? 48 8B 49 ?? E8 ?? ?? ?? ?? 48 85 C0 74 ?? 80 B8 ?? ?? ?? ?? 09 74 ?? 44 8B 44 24 ?? 8B D6 48 8B 0D ?? ?? ?? ?? C6 44 24 28 01 44 89 74 24 20 E8 ?? ?? ?? ??", nullptr},
    {"Item::DecItemByBagIndex", -1, 0, 0xE0, "41 81 F8 C3 09 00 00 77 ?? 48 8B 0D ?? ?? ?? ?? 48 8D 94 24 ?? ?? ?? ?? 44 8B C8 C6 44 24 20 00 E8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlDrop, 33, 0x80, "48 8B 09 41 8B D0 48 83 C1 ?? E8 ?? ?? ?? ?? 45 33 E4", nullptr},
    {nullptr, kPlDrop, 33, 0x120, "48 8B CB E8 ?? ?? ?? ?? 41 3B C1 7D ?? 48 8B CB", nullptr},
    {nullptr, kPlDrop, 33, 0x220, "4C 8D B3 ?? ?? ?? ?? 41 83 3E 11 74 ?? 41 8B 16", "4C 8D BB ?? ?? ?? ?? 41 83 3F 11 74 ?? 41 8B 17"},
    {nullptr, kPlDropBag, 11, 0x20, "8B C2 48 3B 81 ?? ?? ?? ?? 73 ?? 48 69 C0 F0 00 00 00 48 03 C1 C3", nullptr},
    {"Player::AddSkill", -1, 0, 0x120, "48 8B 3D ?? ?? ?? ?? 0F B7 D0 48 8B CF 8B D8 E8 ?? ?? ?? ?? 84 C0 0F 85 ?? ?? ?? ?? BE 01 00 00 00 45 33 C9 44 8B C6 40 88 74 24 20 0F B7 D3 48 8B CF E8 ?? ?? ?? ?? 40 8A D6 0F B7 CB E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 45 33 C0 0F B7 D3 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 0F B7 D3 48 8B 89 ?? ?? ?? ?? E8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlSkill, 62, 0x80, "0F B7 70 ?? 41 BC 01 00 00 00 0F BE B8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlSkill, 62, 0x100, "80 B8 ?? ?? ?? ?? 00 74 ?? 44 0F B7 CD 44 88 74 24 20 44 0F B7 C6 33 D2 8B CF E8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlButtonPage, 27, 0x60, "49 8B CE E8 ?? ?? ?? ?? 80 7C 24 60 00 74 ??", nullptr},
    {nullptr, kPlButtonPage, 27, 0xA0, "44 8B C6 66 89 5C 24 20 8B D5 49 8B CE E8 ?? ?? ?? ??", nullptr},
    {"Player::EquipNinjutsu", -1, 0, 0xC0, "66 85 C0 74 ?? 48 8B 0D ?? ?? ?? ?? 41 8A D1 E8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlNin, 16, 0x60, "66 39 BC 59 ?? ?? ?? ?? 74 ?? 66 89 BC 59 ?? ?? ?? ??", "66 44 39 84 41 ?? ?? ?? ?? 74 ?? 66 44 89 84 41 ?? ?? ?? ??"},
    {"Player::EquipGuardianSpirit", -1, 0, 0xE0, "48 8B 0D ?? ?? ?? ?? 44 8B C7 33 D2 E8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlSpirit, 13, 0x40, "41 8B D8 39 9C 81 ?? ?? ?? ?? 74 ?? 89 9C 81 ?? ?? ?? ?? E8 ?? ?? ?? ??", nullptr},
    {"Player::FullNinjutsuGauge", -1, 0, 0xA0, "33 C9 E8 ?? ?? ?? ?? 45 33 C0 48 85 C0 74 ?? 48 8B 80 ?? ?? ?? ?? 48 85 C0 74 ?? 4C 8D 88 ?? ?? ?? ?? 41 8A D0 49 8B C9 E8 ?? ?? ?? ?? 41 FF C0 8B 48 ?? 89 48 ?? 41 83 F8 ??", nullptr},
    {"Item::AddMagicItem", -1, 0, 0xC0, "41 0F B7 D1 48 8D 4D ?? 8A D8 E8 ?? ?? ?? ?? 8A D3 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8D 55 ?? E8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlMagic, 38, 0x60, "48 81 C1 ?? ?? ?? ?? E8 ?? ?? ?? ?? 4C 8B D8 33 DB 0F B7 06 BA ?? ?? ?? ?? 44 8B CB 44 8B D3 4D 8B C3 8D 6A E0", nullptr},
    {"Item::AddEquipmentPreset", -1, 0, 0x190, "44 89 7C 24 20 E8 ?? ?? ?? ?? 48 83 C7 04", nullptr},
    {nullptr, kPlPreset, 6, 0x280, "8A D3 48 8B F8 E8 ?? ?? ?? ?? 66 44 3B E0 75 ?? 48 8B D7 8A CB E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8B 0D ?? ?? ?? ?? 4C 8B C7 8A D3 E8 ?? ?? ?? ??", nullptr},
    {"Player::RecoverFullAndItem", -1, 0, 0xE0, "48 8B 0D ?? ?? ?? ?? 45 33 C0 B2 01 E8 ?? ?? ?? ??", nullptr},
    {nullptr, -1, 0, 0, "48 89 5C 24 08 57 48 83 EC 20 4C 8B 19 33 FF 4C 8B D1 45 8B 8B ?? ?? ?? ?? 41 83 F9 01 7E ?? 48 8B 05 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ?? 41 8D 51 FF E8 ?? ?? ?? ?? 48 03 F8 41 FF C9 41 83 F9 01 7F ?? 8B 0D ?? ?? ?? ?? 0F 10 15 ?? ?? ?? ?? 41 C7 83 ?? ?? ?? ?? 01 00 00 00 49 8B 02 F2 0F 10 0D ?? ?? ?? ?? 0F 11 90 ?? ?? ?? ?? F2 0F 11 88 ?? ?? ?? ?? 89 88 ?? ?? ?? ?? 49 8B 02 0F 11 90 ?? ?? ?? ?? F2 0F 11 88 ?? ?? ?? ?? 89 88 ?? ?? ?? ?? 49 8B CA 49 8B 02 C6 80 ?? ?? ?? ?? 00 E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 DB 48 8B 0D ?? ?? ?? ?? 8A D3 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B D0 8A CB E8 ?? ?? ?? ?? 84 C0 75 ?? 48 8B 0D ?? ?? ?? ?? 41 B0 01 8A D3 E8 ?? ?? ?? ??", nullptr},
    {nullptr, -1, 0, 0, "48 8B 0D ?? ?? ?? ?? 48 8B 01 48 01 50 ?? 4C 8B 01 48 B9 FF 9F 72 4E 18 09 00 00", nullptr},
    {nullptr, -1, 0, 0, "48 01 50 ?? 48 8B 11 B9 FF C9 9A 3B", nullptr},
    {nullptr, -1, 0, 0, "48 8B 01 48 89 50 ?? 48 8B 11 48 B9 FF 9F 72 4E 18 09 00 00 48 39 4A ?? 7F ?? 48 8B 42 ??", nullptr},
    {"Player::EquipGuardianSpirit", -1, 0, 0xE0, "48 8B 0D ?? ?? ?? ?? 8B D7 48 8B 89 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B D8 48 85 C0 74 ?? 8A 88 ?? ?? ?? ?? F6 C1 01 74 ??", nullptr},
    {"Player::FillAmritaGauge", -1, 0, 0xA0, "33 C9 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 98 ?? ?? ?? ?? 48 85 DB 74 ?? 8B 93 ?? ?? ?? ?? 48 8D 8B ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 8B ?? ?? ?? ?? E8 ?? ?? ?? ??", nullptr},
    {"Player::RecoverGuardianAction", -1, 0, 0xA0, "33 C9 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 80 ?? ?? ?? ?? 48 85 C0 74 ?? F3 0F 10 88 ?? ?? ?? ?? 48 8D 88 ?? ?? ?? ?? E8 ?? ?? ?? ??", nullptr},
    {nullptr, kPlSpiritForce, 40, 0x60, "48 8B D9 E8 ?? ?? ?? ?? 83 B8 ?? ?? ?? ?? 00 75 ?? 48 8B 0D ?? ?? ?? ?? 45 33 C0 41 8D 50 0F E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ??", nullptr},
    {nullptr, -1, 0, 0, "48 8B C4 48 89 58 18 66 89 50 10 56 57 41 56 48 81 EC B0 00 00 00 48 8B 19 4C 8B F1 41 0F B7 F8 0F B7 F2 4C 8D 40 10 48 8D 50 08 48 8D 8B ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 84 24 D0 00 00 00 48 3B 83 ?? ?? ?? ?? 74 ?? 66 39 78 1C 74 ?? 49 8B CE 66 89 78 1C E8 ?? ?? ?? ?? B8 7F EE 00 00 66 3B C6 75 ?? 33 C9 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B 98 ?? ?? ?? ?? 48 85 DB 74 ??", nullptr},
    {"Player::GetSkillLevel", -1, 0, 0x90, "48 8B 0D ?? ?? ?? ?? 0F B7 D0 83 64 24 ?? 00 8B D8 E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 0F B7 D0 89 54 24 ??", nullptr},
    {nullptr, -1, 0, 0, "48 8B D0 41 8A C8 E8 ?? ?? ?? ?? 84 C0 74 ?? 0F B7 0B E8 ?? ?? ?? ?? 48 85 C0 74 ?? 40 80 FF 02 48 8B C8 0F 93 C2 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 0F B7 D0 0F B7 D8 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8B CD E8 ?? ?? ?? ?? 44 8B C0 0F B7 D3 48 8B CE 8B F8 E8 ?? ?? ?? ?? 84 C0 75 ?? 44 0F B7 CB 45 8B C6 8B D7 48 8B CE E8 ?? ?? ?? ??", nullptr},
    {"Item::SetShortCut", -1, 0, 0xA0, "44 0F B7 CE 44 8B C3 8B D7 E8 ?? ?? ?? ??", nullptr},
};

// the game's image in memory. q = what to take off a pointer stored in it to get an offset (loaded: the image itself; a dump: the base it was taken at)
struct Image { const uint8_t* at; uint32_t size; uint64_t q; };
struct Span { uint32_t lo, hi; bool code; };
inline int Spans(const Image& im, Span* o, int cap) {
    uint32_t pe, n = 0; std::memcpy(&pe, im.at + 0x3C, 4);
    if (pe > 0x1000) return 0;
    const uint8_t* h = im.at + pe; uint16_t secs, opt; std::memcpy(&secs, h + 6, 2); std::memcpy(&opt, h + 20, 2);
    for (int i = 0; i < secs && (int)n < cap && pe + 24u + opt + (i + 1) * 40u < 0x2000; ++i) {
        const uint8_t* s = h + 24 + opt + i * 40; uint32_t size, va, ch; std::memcpy(&size, s + 8, 4); std::memcpy(&va, s + 12, 4); std::memcpy(&ch, s + 36, 4);
        if (!(ch & 1u << 30) || va >= im.size || size < 64) continue;  // not readable
        if (size > im.size - va) size = im.size - va;
        o[n].lo = va; o[n].hi = va + size; o[n].code = (ch & 1u << 29) != 0; ++n;
    }
    return (int)n;
}
// m[i] = the places, nullptr = not on this game version (or more than one)
inline void FindPlaces(const Image& im, const uint8_t* m[kPlaceCount]) {
    Span sp[32]; const int ns = Spans(im, sp, 32);
    const uint8_t* str[kPlaceCount] = {}; const uint8_t* const end = im.at + im.size;
    for (int i = 0; i < kPlaceCount; ++i) m[i] = nullptr;
    for (int s = 0; s < ns; ++s) {
        if (sp[s].code) continue;
        const uint8_t* const e = im.at + sp[s].hi - 40;
        for (const uint8_t* p = im.at + sp[s].lo + 1; p < e; ++p) {
            if ((*p != 'P' && *p != 'I') || p[-1] || (std::memcmp(p, "Player::", 8) && std::memcmp(p, "Item::", 6))) continue;
            for (int i = 0; i < kPlaceCount; ++i) if (kPlaces[i].name && !str[i] && !std::strcmp((const char*)p, kPlaces[i].name)) str[i] = p;
        }
    }
    for (int s = 0; s < ns; ++s) {
        if (sp[s].code) continue;
        for (uint32_t a = (sp[s].lo + 7) & ~7u; a + 16 <= sp[s].hi; a += 8) {
            uint64_t v, f; std::memcpy(&v, im.at + a, 8); v -= im.q;
            if (v >= im.size) continue;
            for (int i = 0; i < kPlaceCount; ++i) {
                if (m[i] || !str[i] || im.at + v != str[i]) continue;
                std::memcpy(&f, im.at + a + 8, 8); f -= im.q;
                if (f < 0x1000 || f >= im.size - 0x1000) continue;
                m[i] = N3PsPlace(im.at + f, kPlaces[i].look, kPlaces[i].pat);
            }
        }
    }
    for (int i = 0; i < kPlaceCount; ++i) {
        const Place& p = kPlaces[i];
        if (p.up >= 0 && m[p.up]) {
            const uint8_t* f = N3PsCall(m[p.up], p.call);
            if (f < im.at + 0x1000 || f >= end - 0x1000) continue;
            m[i] = N3PsPlace(f, p.look, p.pat);
            if (!m[i] && p.alt) m[i] = N3PsPlace(f, p.look, p.alt);
        } else if (!p.name && p.up < 0) {
            int hits = 0;
            for (int s = 0; s < ns; ++s) {
                if (!sp[s].code) continue;
                const uint8_t *a = im.at + sp[s].lo, *e = im.at + sp[s].hi;
                while (a < e && (a = (const uint8_t*)std::memchr(a, 0x48, (size_t)(e - a))) != nullptr) { if (N3PsMatch(a, e, p.pat)) { m[i] = a; ++hits; } ++a; }
            }
            if (hits != 1) m[i] = nullptr;
        }
    }
}

enum Can : int { kCanGear = 1, kCanSkills = 2, kCanNinjutsu = 4, kCanStats = 8, kCanTalismans = 16, kCanSupplies = 32, kCanCores = 64, kCanGauge = 128, kCanPurse = 256, kCanPay = 512, kCanSpirits = 1024, kCanSpiritGauge = 2048, kCanSkillActive = 4096, kCanQuick = 8192, kCanAll = 16383 };
struct Offs {
    const uint8_t *items, *player, *data;                      // where the pointers to the player's items, the player's skills and stats, the game's tables are
    const uint8_t *make, *flag, *allowed, *add, *lookup, *wear;  // gear and items
    const uint8_t *drop, *record, *count;
    uint32_t bag, bagStep, bagN, worn, itemTable, itemKind;    // records at [items] + bag, how many at bag + bagN, the slot a record is worn in: + worn + style * 4
    const uint8_t *has, *learn, *button, *skillRow, *buttonGet, *buttonSet, *skillActiveSet, *skillActiveGet; uint32_t skillTable, rowButton, rowWeapon, rowPage;
    const uint8_t* ninSet; uint32_t ninSlot;
    const uint8_t *spiritSet, *recompute, *spiritRow; uint32_t spirit, spiritTable, spiritStyle;
    const uint8_t* reset; uint32_t level, stat, stat2, amrita, money; const uint8_t* amritaSet;
    const uint8_t *me, *gaugeAt; uint32_t status, gauge, gaugeMax, gaugeNow; int gaugeN;
    const uint8_t *amritaGaugeSet, *forceFill, *forceEntry; uint32_t amritaGauge, amritaMax, forceGauge;
    const uint8_t *plain, *magicAdd; uint32_t magic, magicStep; int magicN;
    const uint8_t *coreAt, *coreOff, *coreAllowed, *coreKey, *coreWear;
    const uint8_t *quickRow, *quickUse, *quickHas, *quickGet, *quickPut;  // the 16 quick slots of each style: an item id each, 0 = free
    N3ItOffs it;                                               // the elixir, how many he has, how many he may carry
    uint32_t lost;                                             // in his status: the health the Crucible holds back (common/player_refill_calc.h), 0 = not found
};
constexpr uint32_t kGearMax = 0x9C3;   // the last place of the bag, as the game itself asks
constexpr int kNinSlots = 6, kPages = 4, kButtonWeapons = 23, kCoreSlots = 8, kNotWorn = 0x11;

// m = the places. Returns what can be done (Can); a part whose places do not agree with each other is left out.
inline int Decode(const uint8_t* const m[kPlaceCount], const uint8_t* lo, const uint8_t* hi, Offs* o) {
    std::memset(o, 0, sizeof *o);
    int can = 0;
    auto in = [&](const uint8_t* p) { return p >= lo + 0x1000 && p < hi - 0x1000; };
    if (m[kPlMake] && m[kPlWear] && m[kPlDrop] && m[kPlDropBag] && m[kPlDropCount] && m[kPlDropWorn] && m[kPlBag]) {
        const uint8_t *a = m[kPlMake], *w = m[kPlWear], *d = m[kPlDrop];
        o->make = N3PsCall(a, 12); o->flag = N3PsCall(a, 24); o->allowed = N3PsCall(a, 33); o->items = N3PsCall(a, 44); o->add = N3PsCall(a, 70);
        o->data = N3PsCall(w, 3); o->itemTable = w[14]; o->lookup = N3PsCall(w, 16); o->itemKind = N3PsU32(w, 27); o->wear = N3PsCall(w, 59);
        o->drop = N3PsCall(d, 33); o->bag = m[kPlDropBag][9]; o->record = N3PsCall(m[kPlDropBag], 11); o->count = N3PsCall(m[kPlDropCount], 4);
        o->worn = N3PsU32(m[kPlDropWorn], 3); o->bagN = N3PsU32(m[kPlBag], 5); o->bagStep = N3PsU32(m[kPlBag], 14);
        if (N3PsCall(w, 44) == o->items && N3PsCall(d, 12) == o->items && o->data != o->items && in(o->items) && in(o->data) && in(o->make) && in(o->flag) && in(o->allowed) && in(o->add) &&
            in(o->lookup) && in(o->wear) && in(o->drop) && in(o->record) && in(o->count) && o->worn + 8 <= o->bagStep && o->bagN >= (kGearMax + 1) * o->bagStep && o->bagN < (1u << 24) &&
            o->itemKind < 0x1000 && !(o->itemTable & 7)) can |= kCanGear;
    }
    if (m[kPlSkill]) {
        const uint8_t* s = m[kPlSkill];
        o->player = N3PsCall(s, 3); o->has = N3PsCall(s, 16); o->learn = N3PsCall(s, 51); o->button = N3PsCall(s, 62);
        o->skillTable = N3PsU32(s, 97); o->skillRow = N3PsCall(s, 102);
        if (m[kPlButton] && m[kPlButtonPage] && m[kPlButtonGet] && m[kPlButtonSet]) {
            o->rowButton = m[kPlButton][3]; o->rowWeapon = N3PsU32(m[kPlButton], 13); o->rowPage = N3PsU32(m[kPlButtonPage], 2);
            o->buttonGet = N3PsCall(m[kPlButtonGet], 4); o->buttonSet = N3PsCall(m[kPlButtonSet], 14);
            if (N3PsCall(s, 69) == o->player && N3PsCall(s, 87) == N3PsCall(m[kPlWear] ? m[kPlWear] : s + 84, 3) && in(o->player) && in(o->has) && in(o->learn) && in(o->button) && in(o->skillRow) &&
                in(o->buttonGet) && in(o->buttonSet) && o->rowPage < 0x400 && o->rowWeapon < 0x400 && o->skillTable < 0x4000 && !(o->skillTable & 7)) can |= kCanSkills;
        }
    }
    if ((can & kCanSkills) && m[kPlNin] && m[kPlNinSlot]) {
        const uint8_t* s = m[kPlNinSlot]; const int w = s[1] == 0x44;  // which of the two spellings
        o->ninSet = N3PsCall(m[kPlNin], 16); o->ninSlot = N3PsU32(s, w ? 5 : 4);
        if (N3PsCall(m[kPlNin], 8) == o->player && N3PsU32(s, w ? 16 : 14) == o->ninSlot && in(o->ninSet) && o->ninSlot < 0x1000 && !(o->ninSlot & 1)) can |= kCanNinjutsu;
    }
    if ((can & kCanGear) && m[kPlReset] && m[kPlSpirit] && m[kPlSpiritSet]) {
        const uint8_t *r = m[kPlReset], *s = m[kPlSpirit], *t = m[kPlSpiritSet];
        o->reset = r; o->level = N3PsU32(r, 82); o->stat = N3PsU32(r, 104); o->stat2 = N3PsU32(r, 128);
        o->coreAt = N3PsCall(r, 181); o->coreAllowed = N3PsCall(r, 196); o->coreOff = N3PsCall(r, 217);
        o->spiritSet = N3PsCall(s, 13); o->spirit = N3PsU32(t, 6); o->recompute = N3PsCall(t, 20);
        if (N3PsU32(r, 21) == o->level && N3PsU32(r, 112) == o->stat + 16 && N3PsU32(r, 118) == o->stat + 24 && o->stat2 == o->stat + 28 && N3PsU32(r, 136) == o->stat2 + 16 && N3PsU32(r, 142) == o->stat2 + 24 &&
            N3PsCall(r, 174) == o->items && N3PsCall(r, 207) == o->items && (!o->player || N3PsCall(s, 3) == o->player) && N3PsU32(t, 15) == o->spirit && in(o->spiritSet) && in(o->recompute) && in(o->coreAt) &&
            in(o->coreAllowed) && in(o->coreOff) && o->stat < 0x1000 && !(o->stat & 3) && o->level < (1u << 16) && !(o->level & 3) && o->spirit < 0x1000 && !(o->spirit & 3) && (can & kCanSkills)) can |= kCanStats;
    }
    if (o->player && m[kPlAmrita] && m[kPlMoney]) {  // beside each other, 64 bit each
        const uint8_t* a = m[kPlAmrita];
        o->amrita = a[13]; o->money = m[kPlMoney][3];
        if (N3PsCall(a, 3) == o->player && o->money == o->amrita + 8 && !(o->amrita & 7) && o->money < 0x80) can |= kCanPurse;
        const uint8_t* p = m[kPlAmritaSet];  // how a level-up takes its price: (the player, what is left)
        if ((can & kCanPurse) && p && p[6] == o->amrita && p[23] == o->amrita && p[29] == o->amrita) { o->amritaSet = p; can |= kCanPay; }
    }
    if (m[kPlGauge]) {
        const uint8_t* g = m[kPlGauge];
        o->me = N3PsCall(g, 3); o->status = N3PsU32(g, 18); o->gauge = N3PsU32(g, 30); o->gaugeAt = N3PsCall(g, 41); o->gaugeMax = g[50]; o->gaugeNow = g[53]; o->gaugeN = g[57];
        if (in(o->me) && in(o->gaugeAt) && o->status < 0x4000 && !(o->status & 7) && o->gauge < 0x8000 && !(o->gauge & 7) && !((o->gaugeMax | o->gaugeNow) & 3) && o->gaugeMax != o->gaugeNow && o->gaugeN >= 1 &&
            o->gaugeN <= kNinSlots) can |= kCanGauge;
    }
    if ((can & kCanGear) && m[kPlMagic] && m[kPlMagicList]) {
        const uint8_t *a = m[kPlMagic], *l = m[kPlMagicList];
        o->plain = N3PsCall(a, 11); o->magicAdd = N3PsCall(a, 38); o->magic = N3PsU32(l, 3); o->magicStep = N3PsU32(l, 21); o->magicN = (int)o->magicStep - 0x20;  // the game counts them that way too: lea ebp, [step - 20h]
        if (N3PsCall(a, 29) == o->items && N3PsCall(a, 22) == o->flag && in(o->plain) && in(o->magicAdd) && o->magic < (1u << 24) && !(o->magic & 7) && o->magicStep >= 0x40 && o->magicStep <= 0x400) can |= kCanTalismans;
    }
    if ((can & kCanStats) && m[kPlCore]) {
        const uint8_t* c = m[kPlCore];
        o->coreKey = N3PsCall(c, 6); o->coreWear = N3PsCall(c, 43);
        if (N3PsCall(c, 22) == o->coreAllowed && N3PsCall(c, 33) == o->items && in(o->coreKey) && in(o->coreWear)) can |= kCanCores;
    }
    if ((can & kCanStats) && m[kPlSpiritRow]) {  // the game's own question before it puts a spirit on: is there a row of it, and for which of the two styles
        const uint8_t* a = m[kPlSpiritRow];
        o->spiritTable = N3PsU32(a, 12); o->spiritRow = N3PsCall(a, 17); o->spiritStyle = N3PsU32(a, 31);
        if (N3PsCall(a, 3) == o->data && in(o->spiritRow) && o->spiritTable < 0x4000 && !(o->spiritTable & 7) && o->spiritStyle < 0x1000) can |= kCanSpirits;
    }
    if ((can & kCanGauge) && m[kPlAmritaGauge] && m[kPlSpiritForce] && m[kPlSpiritForceEnt]) {
        const uint8_t *ag = m[kPlAmritaGauge], *sf = m[kPlSpiritForce], *se = m[kPlSpiritForceEnt];
        o->amritaMax = N3PsU32(ag, 26); o->amritaGauge = N3PsU32(ag, 33); o->amritaGaugeSet = N3PsCall(ag, 38);
        const uint32_t most = N3PsU32(sf, 28); o->forceGauge = N3PsU32(sf, 35); o->forceFill = N3PsCall(sf, 40);
        o->forceEntry = N3PsCall(se, 44);
        if (N3PsCall(ag, 3) == o->me && N3PsU32(ag, 15) == o->status && N3PsU32(ag, 45) == o->amritaGauge && o->amritaMax == o->amritaGauge + 0x18 &&
            N3PsCall(sf, 3) == o->me && N3PsU32(sf, 15) == o->status && o->forceGauge < 0x4000 && most == o->forceGauge + 0x1D4 &&
            in(o->amritaGaugeSet) && in(o->forceFill) && in(o->forceEntry)) can |= kCanSpiritGauge;
    }
    if ((can & kCanSkills) && (can & kCanGauge) && m[kPlSkillActiveSet] && m[kPlSkillActiveGet]) {
        const uint8_t *sa = m[kPlSkillActiveSet], *sg = m[kPlSkillActiveGet];
        const uint32_t sm = N3PsU32(sa, 46), sme = N3PsU32(sa, 66);
        o->skillActiveSet = sa; o->skillActiveGet = N3PsCall(sg, 18);
        if (sme == sm + 8 && N3PsCall(sa, 103) == o->me && N3PsU32(sa, 115) == o->status &&
            N3PsCall(sg, 3) == o->player && N3PsCall(sg, 29) == o->player && in(o->skillActiveSet) && in(o->skillActiveGet)) can |= kCanSkillActive;
    }
    if ((can & kCanCores) && m[kPlQuick] && m[kPlQuickPut]) {
        const uint8_t* q = m[kPlQuick]; o->quickRow = N3PsCall(q, 19); o->quickUse = N3PsCall(q, 39); o->quickHas = N3PsCall(q, 86); o->quickPut = N3PsCall(m[kPlQuickPut], 10);
        if (N3PsCall(q, 46) == o->items && in(o->quickRow) && in(o->quickUse) && in(o->quickHas) && in(o->quickPut) && o->quickHas[0x27] == 0xE8 && o->quickPut[0x13] == 0xE8 &&
            N3PsCall(o->quickPut, 0x14) == N3PsCall(q, 107) && in(o->quickGet = N3PsCall(o->quickHas, 0x28))) can |= kCanQuick;
    }
    return can;
}
// the elixir and the carry limits (common/player_items_calc.h), from Player::RecoverFullAndItem's own place. They have to be about the same items and add.
inline bool DecodeSupplies(const uint8_t* recover, const uint8_t* lo, const uint8_t* hi, Offs* o) {
    const uint8_t* m[N3RF_N] = {recover, nullptr, nullptr}; N3RfOffs r;
    if (!recover) return false;
    const int parts = N3RfDecode(m, lo, hi, &r); o->lost = parts & 1 ? (uint32_t)r.lost : 0;
    if (!(parts & 2) || !r.stock || !N3ItDecode(r.items, r.stock, lo, hi, &o->it)) return false;
    return o->it.items == o->items && o->it.add == o->add && o->it.make == o->plain && o->it.lookup == o->lookup && o->it.count1 == o->count && o->it.data == o->data;
}

// ---- a piece of gear ----
#pragma pack(push, 1)
struct GearRow {  // one row of the game's own equipment table. All zero but these: exactly this item, this level, common, no effect of its own
    uint32_t w0, level, effects, rarity; uint8_t mid[0x44];
    uint16_t item; uint8_t a, b, c, d, e, plain;  // plain 1 = no random effects
};
#pragma pack(pop)
static_assert(sizeof(GearRow) == 0x5C && offsetof(GearRow, item) == 0x54 && offsetof(GearRow, plain) == 0x5B, "the game's row");
constexpr int kLevelTop = 200;  // the game's own top for a fixed level
inline GearRow RowOf(uint16_t item, int level) {
    GearRow r; std::memset(&r, 0, sizeof r);
    r.item = item; r.level = (uint32_t)(level < 1 ? 1 : level > kLevelTop ? kLevelTop : level); r.plain = 1;
    return r;
}
struct Made { uint16_t id, id2; uint32_t w4; uint16_t level, plus; };  // the start of a record
inline bool MadeRight(const Made& m, const GearRow& r) { return m.id == r.item && m.level == r.level && m.plus == 0; }

enum GameSlot : int { kGsWeapon = 0, kGsWeapon2 = 1, kGsHead = 4, kGsAcc = 9, kGsRanged = 13 };  // 4..8 = head..feet; 9..10 = accessories; 13 = ranged
inline int GameSlotOf(int slot) { return slot >= 0 && slot < kSlots ? kGsHead + slot : -1; }
// kind of an item row: +itemKind. What the kit may make from which order
enum RowKind : int { kRowWeapon = 1, kRowRanged = 2, kRowArmour = 3, kRowUse = 4, kRowMagic = 7, kRowAmmo = 8, kRowCore = 9 };
constexpr int kMagicNinjutsu = 0x12, kMagicTalisman = 0x13;  // the byte after it

// ---- stats ----
constexpr int kStatLow = 5, kStatTop = 99, kLevelMost = 250;
inline int StatTo(int now, int op, int amount) {  // -1 = refuse. New: the whole number. Raise: so many more, up to the top
    if (now < 1 || now > 999 || amount < 1 || amount > kStatTop) return -1;
    const int to = op == kOpGive ? amount : op == kOpRaise ? now + amount : -1;
    return to < 0 ? -1 : to < kStatLow ? kStatLow : to > kStatTop ? kStatTop : to;
}
inline int LevelOf(const int s[kStats]) { int n = 1 - kStats * kStatLow; for (int i = 0; i < kStats; ++i) n += s[i]; return n < 1 ? 1 : n > kLevelMost ? kLevelMost : n; }

}  // namespace kit
}  // namespace rl
#include "rl_kit_orders_calc.h"  // Check, the ninjutsu slots, Keep
