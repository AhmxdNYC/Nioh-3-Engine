// rl_bosses_calc.h - Roguelike: every boss a full run can have, how strong, which of them come together, and which one waits where. Pure, no game access.
// From the boss catalogue Boss Rush uses: the bosses of a mission it can place in an arena, and the members of its rosters. The same rows with their sources, and every
// boss that is left out and why: rl_enemies.tsv; tests/rl_content_test.cpp compares the two with each other and with the arena table. rl_rooms_calc.h makes the rooms.
#pragma once
#include "rl_ambush_calc.h"

namespace rl {
enum BossRoll : int { kRollBoss = 80, kRollMid = 83, kRollMidDoor = 86, kRollMidReward = 87, kRollMate = 88 };  // Dice streams 80 .. 89 are the bosses'
enum Strength : int { kSmall = 0, kEasy, kMiddle, kHardest };  // small: behind one door inside an act; the others: at the end of an act
// hp: the game's table before the level scales it (Shimabara's are not known, a guess). big: only where there is room (kFitWide). dlc: 1 = Keian, 2 = Shimabara
struct BossRow { uint32_t chr; const char* name; int hp, proof, strength, big, dlc; };
constexpr int kBosses = 81;
inline const BossRow& BossAt(int i) {
    static const BossRow k[kBosses] = {
        {307259, "Yamagata Masakage", 15000, kSeenLive, 1, 0, 0}, {889237, "Okita Soji", 12000, kFromTable, 1, 0, 0}, {656503, "Kusanagi", 14000, kFromTable, 1, 1, 0},
        {778951, "Takasugi Shinsaku", 14000, kFromTable, 1, 0, 0}, {983905, "Honda Tadakatsu", 13000, kFromTable, 1, 0, 0}, {816820, "Kamaitachi", 10800, kFromTable, 1, 1, 0},
        {210803, "Giant Toad", 13000, kFromTable, 1, 1, 1}, {412493, "Yagyu Jubei", 12000, kFromTable, 1, 0, 1}, {803396, "Tokugawa Kunimatsu", 14000, kFromTable, 1, 0, 0},
        {745563, "Hiruko (Human)", 11000, kFromTable, 1, 0, 0}, {466641, "Takeda Shingen (Human)", 13000, kFromTable, 1, 0, 0}, {264763, "Onryoki", 13000, kFromTable, 1, 1, 0},
        {14625, "Bloodedge Demon", 11000, kFromTable, 1, 1, 0}, {947280, "Jakotsu-baba", 16000, kFromTable, 2, 0, 0}, {83953, "Hino-enma", 14000, kFromTable, 2, 0, 0},
        {724394, "Kajiwara Kagetoki", 15000, kFromTable, 2, 0, 0}, {829576, "Kasha", 16000, kFromTable, 2, 1, 0}, {799359, "Onmoraki", 16000, kFromTable, 2, 1, 0},
        {392871, "Nuribotoke", 16600, kFromTable, 2, 1, 0}, {598115, "Yamagata Masakage (Yokai)", 16000, kFromTable, 2, 0, 0}, {269750, "Great Tengu", 16000, kFromTable, 2, 1, 0},
        {665148, "Gozuki", 14000, kFromTable, 2, 1, 0}, {492278, "Mezuki", 14000, kFromTable, 2, 1, 0}, {96976, "Joro-gumo", 13000, kFromTable, 2, 1, 0},
        {96759, "Kanai Hanbei (Yokai)", 16000, kFromTable, 2, 0, 1}, {482895, "Baba Nobuharu", 18000, kFromTable, 2, 0, 0},
        {311748, "Tachibana Muneshige", 14000, kFromTable, 2, 0, 2}, {481955, "Joseph", 14000, kFromTable, 2, 0, 2}, {219384, "Yamahime", 15000, kFromTable, 2, 1, 2},
        {42450, "Takeda Shingen", 17000, kSeenLive, 3, 0, 0}, {451004, "Ryomen Sukuna", 18000, kFromTable, 3, 1, 0}, {371449, "Otoroshi", 18000, kFromTable, 3, 1, 0},
        {894462, "Ibaraki Doji", 17000, kFromTable, 3, 1, 0}, {16102, "Minamoto no Yoritomo", 17500, kSeenLive, 3, 0, 0},
        {478320, "Minamoto no Yoshitsune", 17000, kFromTable, 3, 0, 0}, {488671, "Enenra", 20000, kFromTable, 3, 1, 0}, {306399, "Hiruko (Yokai)", 17000, kFromTable, 3, 1, 0},
        {268880, "Tokugawa Yoshinobu", 18000, kFromTable, 3, 0, 0}, {428785, "Yui Shosetsu", 17500, kFromTable, 3, 0, 1}, {810814, "Demon of Pride", 20000, kFromTable, 3, 1, 0},
        {765992, "Demon of Envy", 20000, kFromTable, 3, 1, 0}, {510357, "Demon of Obsession", 20000, kFromTable, 3, 1, 0}, {545691, "Amakusa Shiro", 17500, kFromTable, 3, 0, 2},
        {642653, "Miyamoto Musashi", 17000, kFromTable, 3, 0, 2}, {131751, "Hattori Hanzo", 10000, kFromTable, 0, 0, 0}, {132808, "Otazu no Kata", 9000, kFromTable, 0, 0, 0},
        {847229, "Cavern Ascetic", 9000, kFromTable, 0, 0, 0}, {485999, "Kumagai Naoyoshi", 9000, kFromTable, 0, 0, 1}, {63946, "Kanai Hanbei", 9000, kFromTable, 0, 0, 1},
        {502003, "Naito Masatoyo", 9000, kFromTable, 0, 0, 0}, {274906, "Kosaka Masanobu", 9000, kFromTable, 0, 0, 0}, {982853, "Anayama Nobutada", 9000, kFromTable, 0, 0, 0},
        {586715, "Tomoe Gozen", 9000, kFromTable, 0, 0, 0}, {236383, "Nasu no Yoichi", 9000, kFromTable, 0, 0, 0}, {614441, "Nagakura Shinpachi", 9000, kFromTable, 0, 0, 0},
        {745986, "Saito Hajime", 9000, kFromTable, 0, 0, 0}, {223221, "Hijikata Toshizo", 9000, kFromTable, 0, 0, 0}, {128741, "Kondo Isami", 9000, kFromTable, 0, 0, 0},
        {381593, "Marubashi Chuya", 9000, kFromTable, 0, 0, 1}, {602366, "Kawara Jurobei", 9000, kFromTable, 0, 0, 1}, {826751, "Fuma Kotaro", 9000, kFromTable, 0, 0, 0},
        {512653, "Ito Ittosai", 9000, kFromTable, 0, 0, 0}, {321472, "Sugitani Zenjubo", 9000, kFromTable, 0, 0, 0}, {950461, "Takahashi Deishu", 9000, kFromTable, 0, 0, 0},
        {686458, "Sawamura Yasusuke", 9000, kFromTable, 0, 0, 0}, {800450, "Shinran", 9000, kFromTable, 0, 0, 0}, {64826, "Maeda Mitsutaka", 9000, kFromTable, 0, 0, 1},
        {766640, "Nakane Masamori", 9000, kFromTable, 0, 0, 1}, {776661, "Yagyu Munenori", 3500, kFromTable, 0, 0, 0}, {671570, "Saito Fuku", 4000, kFromTable, 0, 0, 0},
        {352684, "Ippon-Datara", 3200, kFromTable, 0, 0, 0}, {405836, "Red Kappa", 2100, kFromTable, 0, 0, 0}, {200413, "Fabricated Warrior", 9000, kFromTable, 0, 0, 2},
        {632120, "Yoshioka Seijuro", 9000, kFromTable, 0, 0, 2}, {73909, "Takada Matabei", 9000, kFromTable, 0, 0, 2}, {966721, "Shishido Kagetoshi", 9000, kFromTable, 0, 0, 2},
        {55790, "Sasaki Kojiro", 9000, kFromTable, 0, 0, 2}, {830269, "Sagebari Kinsaku", 9000, kFromTable, 0, 0, 2}, {248941, "Arie Kenmotsu", 9000, kFromTable, 0, 0, 2},
        {627214, "Beatrice the Prudent", 9000, kFromTable, 0, 0, 2}, {708128, "Mochizuki Yoemon", 9000, kFromTable, 0, 0, 2}
    };
    return k[i >= 0 && i < kBosses ? i : 0];
}
// ---- two at once: only bosses that stand in one roster of the game (common/boss_rosters.h), never two big ones ----
constexpr int kBossPairs = 67;
struct BossPair { int a, b; };
inline const BossPair& BossPairAt(int i) {
    static const BossPair k[kBossPairs] = {
        {1, 11}, {1, 37}, {1, 54}, {1, 55}, {1, 56}, {1, 57}, {2, 3}, {2, 4}, {2, 34}, {2, 68}, {2, 69}, {3, 4}, {3, 34}, {3, 68}, {3, 69}, {4, 34}, {4, 68}, {4, 69}, {10, 19},
        {10, 49}, {10, 50}, {11, 37}, {13, 14}, {13, 16}, {13, 20}, {13, 32}, {13, 35}, {13, 40}, {14, 16}, {14, 23}, {14, 32}, {14, 40}, {15, 30}, {15, 34}, {15, 52}, {15, 53},
        {19, 25}, {19, 29}, {19, 49}, {19, 50}, {21, 24}, {21, 58}, {24, 47}, {24, 58}, {24, 59}, {25, 29}, {25, 49}, {25, 50}, {25, 51}, {29, 49}, {29, 50}, {34, 52}, {34, 53},
        {34, 68}, {34, 69}, {47, 58}, {47, 59}, {49, 50}, {52, 53}, {54, 55}, {54, 56}, {54, 57}, {55, 56}, {55, 57}, {56, 57}, {58, 59}, {68, 69}
    };
    return k[i >= 0 && i < kBossPairs ? i : 0];
}

struct BossBag { int n = 0, at[kBosses] = {}; };
inline bool BossOwned(int boss, uint32_t own) { const int d = BossAt(boss).dlc; return !d || (own >> (d - 1) & 1); }
inline void BossAdd(BossBag& b, int code, int round, int stream, int from, int to, uint32_t own, int most) {  // those of a strength, shuffled
    int v[kBosses], n = 0;
    for (int i = 0; i < kBosses; ++i) if (BossAt(i).strength >= from && BossAt(i).strength <= to && BossOwned(i, own)) { bool have = false; for (int k = 0; k < b.n; ++k) have = have || b.at[k] == i; if (!have) v[n++] = i; }
    Dice d(code, round, stream);
    for (int i = n - 1; i > 0; --i) { const int j = d.Roll(i + 1), t = v[i]; v[i] = v[j]; v[j] = t; }
    for (int i = 0; i < n && i < most; ++i) b.at[b.n++] = v[i];
}
inline int BossFrom(BossBag (*make)(int, int, uint32_t), int code, int k, uint32_t own) {  // the k-th of a run: nobody comes again before all have been there, never the same twice in a row
    int round = 0, last = -1; BossBag b = make(code, 0, own);
    while (k >= b.n) { k -= b.n; last = b.at[b.n - 1]; b = make(code, ++round, own); if (b.at[0] == last) { b.at[0] = b.at[1]; b.at[1] = last; } }
    return b.at[k];
}
// The first two acts end with an easy one, the next two with a middle one, then three of the hardest; after that whoever is left of those two, mixed
inline BossBag ActBosses(int code, int round, uint32_t own) {
    BossBag b;
    if (!round) { BossAdd(b, code, 0, kRollBoss, kEasy, kEasy, own, 2); BossAdd(b, code, 1000, kRollBoss, kMiddle, kMiddle, own, 2); BossAdd(b, code, 2000, kRollBoss, kHardest, kHardest, own, 3); }
    BossAdd(b, code, round, kRollBoss + 1, kMiddle, kHardest, own, kBosses);
    return b;
}
inline BossBag MidBosses(int code, int round, uint32_t own) { BossBag b; BossAdd(b, code, round, kRollMid, kSmall, kSmall, own, kBosses); return b; }
inline int ActBoss(int code, int act, uint32_t own) { return BossFrom(ActBosses, code, act < 0 ? 0 : act % 3000, own); }
inline int MidBoss(int code, int act, uint32_t own) { return BossFrom(MidBosses, code, act < 0 ? 0 : act % 3000, own); }
constexpr int kTwoFrom = 2, kTwoPct = 40;  // from the third act on, of the bosses who have somebody to come with
inline int MateOf(int code, int act, int boss, uint32_t own) {  // who comes with him, -1 = he is alone
    int v[kBossPairs], n = 0;
    for (int i = 0; i < kBossPairs; ++i) { const BossPair& p = BossPairAt(i); const int o = p.a == boss ? p.b : p.b == boss ? p.a : -1; if (o >= 0 && BossOwned(o, own)) v[n++] = o; }
    Dice d(code, act, kRollMate);
    return act >= kTwoFrom && n && d.Pct(kTwoPct) ? v[d.Roll(n)] : -1;
}
inline int SpareOf(int boss, int k, uint32_t own) {  // who comes when he cannot be made: the next ones of his strength
    for (int i = 1; i < kBosses; ++i) { const int o = (boss + i) % kBosses; if (BossAt(o).strength == BossAt(boss).strength && BossOwned(o, own) && !k--) return o; }
    return boss;
}

// ---- how long he lasts. In the table's own numbers (the level comes on top): about 140 s for the first one with a build of his act, a bit more with every act. The game's
// own go from 2100 to 20000, so what the player does to him is scaled instead. A boss of several phases has one health for all of them: they take no longer ----
constexpr int kBossTakeMin = 25, kBossTakeMax = 170;
inline int BossGoal(int act, bool mid, bool two) { const int a = act < 6 ? act : 6, h = mid ? 6000 + 600 * a : 12000 + 1300 * a; return two ? h * 6 / 10 : h; }  // two: of each
inline int BossTake(int boss, int act, bool mid, bool two) { const int t = (int)(100ll * BossAt(boss).hp / BossGoal(act, mid, two)); return t < kBossTakeMin ? kBossTakeMin : t > kBossTakeMax ? kBossTakeMax : t; }
}  // namespace rl
