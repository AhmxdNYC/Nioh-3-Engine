// rl_acts_calc.h - Roguelike: where the rooms of the full run are. One loop of rooms is one act, one act is one map, and every room of it is in another arena on
// that map; after the act's boss comes another map. Everything follows from the run code (and from which maps the player owns), so the same code is the same way.
// Only arenas that fit: groups and elites where many have room (the game's own Picture Scroll arenas, the places of big or several bosses), a boss in a boss's
// arena. The places themselves (x, y, z) are not here: the boss catalogue has them (rl_ports_game.h); a row that is missing there is simply skipped by the run.
// Pure, no game access. Tests: tests/rl_acts_test.cpp, against the shipped catalogue.
#pragma once
#include "rl_rooms_calc.h"

namespace rl {
// kFitWide: enemies may start farther than 4 m away (the wave fights: up to 9 m). Basis: the box the game itself draws around the boss fight there is at least 34 m on
// its short side. No such box known, or a smaller one: not wide. It only moves the starts, never what is in a room or which arena comes
// kFitNone: known, but no run goes there: its buildings did not appear in the real game, only the bare rough ground (12-25; Hirakawa Gate also has an edge to fall off)
enum Fit : int { kFitNone = 0, kFitGroup = 1, kFitBoss = 2, kFitWide = 4 };
enum ActMap : int { kMapSengoku = 0, kMapHeian, kMapBakumatsu, kMapEdo, kMaps };
struct MapRow { int world; const char* name; };  // world: the catalogue's region_byte. The other maps are too small for an act
inline const MapRow& MapAt(int m) { static const MapRow k[kMaps] = {{0x96, "Sengoku"}, {0xB1, "Heian"}, {0xE0, "Bakumatsu"}, {0x35, "Edo"}}; return k[m >= 0 && m < kMaps ? m : 0]; }
constexpr uint32_t kMapsAll = (1u << kMaps) - 1, kMapsBase = kMapsAll & ~(1u << kMapEdo);  // Edo came with the first DLC
struct ArenaRow { const char* id; int map; int fit; const char* name; };  // id: the catalogue's. E..: a Picture Scroll's arena; only there a run can begin
constexpr int kArenas = 42;
inline const ArenaRow& ArenaAt(int i) {
    static const ArenaRow k[kArenas] = {
        {"E00", kMapSengoku, kFitGroup | kFitBoss | kFitWide, "Hamamatsu Castle"}, {"E01", kMapSengoku, kFitGroup | kFitBoss | kFitWide, "Saigagake"}, {"E02", kMapSengoku, kFitGroup | kFitBoss | kFitWide, "Haunting Caves"},
        {"E03", kMapSengoku, kFitGroup, "Baikamo"}, {"E05", kMapSengoku, kFitGroup | kFitBoss | kFitWide, "Mikatagahara"}, {"E06", kMapSengoku, kFitGroup, "Futamata"},
        {"R25E4", kMapSengoku, kFitGroup | kFitBoss | kFitWide, "Vengeful Blade"}, {"R1352", kMapSengoku, kFitGroup | kFitBoss | kFitWide, "Ryotan Temple"},
        {"R1C7C", kMapSengoku, kFitBoss, "Mirage Fortress"}, {"R2068", kMapSengoku, kFitBoss, "Princess Tsubaki"},
        {"R04DF", kMapSengoku, kFitBoss, "Horie's Fleeting Petals"}, {"R8FF1", kMapSengoku, kFitBoss, "Origin of the Haunting Caves"}, {"RC362", kMapSengoku, kFitBoss, "The Demon's Regimen"},
        {"DB90D", kMapSengoku, kFitBoss, "Fuma's Ground"}, {"D084F", kMapSengoku, kFitBoss, "Ittosai's Ground"}, {"DCE5A", kMapSengoku, kFitBoss, "Zenjubo's Ground"},
        {"E07", kMapHeian, kFitGroup | kFitBoss, "Daidairi"}, {"E08", kMapHeian, kFitGroup | kFitBoss | kFitWide, "Matsuo"}, {"E09", kMapHeian, kFitGroup | kFitBoss | kFitWide, "Yasaka"}, {"E10", kMapHeian, kFitGroup, "Hachijo"},
        {"REA75", kMapHeian, kFitGroup | kFitBoss, "Rajomon"}, {"RCB9B", kMapHeian, kFitGroup | kFitBoss | kFitWide, "The Mystery of Rajomon"},
        {"D6B58", kMapHeian, kFitBoss, "Tomoe's Ground"}, {"D63A9", kMapHeian, kFitBoss, "Shinran's Ground"},
        {"E11", kMapBakumatsu, kFitGroup | kFitBoss | kFitWide, "Gosho"}, {"E12", kMapBakumatsu, kFitGroup | kFitBoss | kFitWide, "Kiyomizu"}, {"E13", kMapBakumatsu, kFitGroup, "Nishi Honganji"},
        {"E14", kMapBakumatsu, kFitGroup, "Mibu"}, {"E15", kMapBakumatsu, kFitGroup, "Shirakawa"}, {"RCC53", kMapBakumatsu, kFitGroup | kFitBoss | kFitWide, "Beast of the Underworld"},
        {"R4D8E", kMapBakumatsu, kFitGroup | kFitBoss, "The Sweet Sound of Strings"}, {"R401E", kMapBakumatsu, kFitBoss, "Accursed Temple"}, {"R5CC4", kMapBakumatsu, kFitBoss, "Solitary Blade"},
        {"R3B19", kMapBakumatsu, kFitBoss, "Nobunaga's Blade"},
        {"E17", kMapEdo, kFitGroup | kFitBoss | kFitWide, "Dokanyama"}, {"E18", kMapEdo, kFitGroup | kFitBoss | kFitWide, "Edo Castle"}, {"RDC12", kMapEdo, kFitNone, "Guardian of Technique"},
        {"RB3FE", kMapEdo, kFitGroup | kFitBoss, "Mountain Keep"}, {"RD617", kMapEdo, kFitNone, "Hirakawa Gate"}, {"R3B58", kMapEdo, kFitGroup | kFitBoss, "Disaster Unfolds"},
        {"DA709", kMapEdo, kFitBoss, "Mitsutaka's Ground"}, {"D7BA1", kMapEdo, kFitBoss, "Masamori's Ground"},
    };
    return k[i >= 0 && i < kArenas ? i : 0];
}
inline int ScrollOf(int arena) { const char* id = ArenaAt(arena).id; return id[0] == 'E' ? (id[1] - '0') * 10 + id[2] - '0' : -1; }  // the Picture Scroll's number, -1 = none

template <int N> struct Bag { int n = 0, at[N] = {}; void Add(int v) { if (n < N) at[n++] = v; } void Mix(Dice& d) { for (int i = n - 1; i > 0; --i) { const int j = d.Roll(i + 1), t = at[i]; at[i] = at[j]; at[j] = t; } } };
inline Bag<kMaps> MapBag(int code, int round, uint32_t maps) { Bag<kMaps> b; for (int m = 0; m < kMaps; ++m) if (maps >> m & 1) b.Add(m); Dice d(code, round, kRollArena); b.Mix(d); return b; }
// The map of an act: all of the player's before one returns, never the same twice in a row
inline int MapOf(int code, int act, uint32_t maps) {
    if (!(maps & kMapsAll)) maps = kMapsBase;
    int last = -1, n = 0; for (int m = 0; m < kMaps; ++m) n += (int)(maps >> m & 1);
    const int round = act / n;
    if (round > 0) { Bag<kMaps> b = MapBag(code, round - 1, maps); last = b.at[n - 1]; }  // the swap below never touches the last place
    Bag<kMaps> b = MapBag(code, round, maps);
    if (n > 1 && b.at[0] == last) { const int t = b.at[0]; b.at[0] = b.at[1]; b.at[1] = t; }
    return b.at[act % n];
}
// The arenas of an act, one for each of its rooms, none twice. The run's first one is a Picture Scroll's; the room with the smaller boss behind a door is in a boss's
// arena, and a big boss at the end has a wide one (not in the later, longer acts in Edo: too few arenas there)
struct ActArenas { int at[kLong] = {}; };
inline ActArenas ArenasOf(int code, int loop, uint32_t maps, const Can& can = {}, int only = -1) {  // only: on this map, whatever the act's is
    const int map = only >= 0 ? only : MapOf(code, loop, maps), rooms = PlaceOf(LoopStart(loop)).steps - 1, mid = MidStep(code, loop);
    const BossPlan plan = BossOf(code, loop, can); const bool big = BossAt(plan.boss).big || (plan.mate >= 0);
    Dice d(code, loop, kRollArena + 1);
    Bag<kArenas> group, boss; ActArenas a;
    const auto swap = [&](int i, int k) { const int t = group.at[i]; group.at[i] = group.at[k]; group.at[k] = t; };
    for (int i = 0; i < kArenas; ++i) if (ArenaAt(i).map == map && ArenaAt(i).fit & kFitGroup) group.Add(i);
    group.Mix(d);
    if (!loop) for (int i = 0; i < group.n; ++i) if (ScrollOf(group.at[i]) >= 0) { swap(0, i); break; }
    if (group.n <= rooms) {  // too few for the rooms and a wide one at the end: the smaller boss goes to one of the places only bosses fit in
        Bag<kArenas> duel; for (int i = 0; i < kArenas; ++i) if (ArenaAt(i).map == map && ArenaAt(i).fit == kFitBoss) duel.Add(i);
        if (duel.n) { group.Add(duel.at[d.Roll(duel.n)]); swap(mid, group.n - 1); }
    }
    for (int want : {kFitBoss | kFitWide, (int)kFitBoss}) {
        if (ArenaAt(group.at[mid]).fit & kFitBoss) break;
        for (int i = group.n - 1; i > 0; --i) if ((ArenaAt(group.at[i]).fit & want) == want) { swap(mid, i); break; }
    }
    if (big) {  // one wide arena is kept for the end
        bool left = false; for (int i = rooms; i < group.n; ++i) left = left || (ArenaAt(group.at[i]).fit & kFitWide);
        for (int i = rooms - 1; i > 0 && !left && rooms < group.n; --i) if (i != mid && ArenaAt(group.at[i]).fit & kFitWide) { swap(i, rooms); left = true; }
    }
    for (int i = 0; i < rooms; ++i) a.at[i] = group.at[i % group.n];
    for (int need : {big ? kFitBoss | kFitWide : (int)kFitBoss, (int)kFitBoss}) {
        for (int i = 0; i < kArenas && (need != kFitBoss || !boss.n || !big); ++i) {
            bool used = false; for (int s = 0; s < rooms; ++s) used = used || a.at[s] == i;
            if (!used && ArenaAt(i).map == map && (ArenaAt(i).fit & need) == need) boss.Add(i);
        }
        if (boss.n) break;
    }
    a.at[rooms] = boss.at[d.Roll(boss.n)];
    return a;
}
inline int ArenaOf(int code, int room, uint32_t maps, const Can& can = {}, int only = -1) { const Place p = PlaceOf(room); return ArenasOf(code, p.loop, maps, can, only).at[p.step]; }  // an index for ArenaAt
}  // namespace rl
