// rl_classes_calc.h - Roguelike: the classes, their weapon picks, the first kit, and the tables of weapons, armour and Martial Arts a run draws from.
// Pure, no game access. Tests: tests/rl_content_test.cpp. What is offered later: rl_rewards_calc.h; rooms: rl_rooms_calc.h.
//
// Item ids are +0x152 of the game's item table, skill ids +0x00 of its skill table (common/move_names/an_names_gen.h). They stand in the game's data
// (kFromTable); that the kit can give them is game test T7. Which of our lists a name belongs to was read from the item's category, never guessed.
#pragma once
#include "rl_item.h"
#include "rl_arts_calc.h"

namespace rl {

// ---- chance from the run code: every roll names what it is for, so nothing a player does shifts the rolls of something else ----
inline uint32_t Mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h ? h : 1;
}
struct Dice {
    uint32_t s;
    Dice(int code, int room, int what) : s(Mix(Mix((uint32_t)code, (uint32_t)room + 1u), (uint32_t)what + 100u)) {}
    int Roll(int n) { s = Mix(s, 5); return n > 0 ? (int)(s % (uint32_t)n) : 0; }  // 0 .. n-1
    bool Pct(int p) { return Roll(100) < p; }
};
enum What : int { kRollLoop = 0, kRollRoom = 10 /* + door */, kRollOffer = 20, kRollShuffle = 30, kRollDrop = 40, kRollReforge = 50, kRollArena = 60, kRollFight = 90 /* .. 104 */, kRollRedo = 1000 /* x how often */ };
constexpr int kCodeMax = 99999;  // shown as five digits, 00001 .. 99999, as in Boss Rush
// How a run code is shown. A run with the player's own character says so: the same digits are another run there.
inline const char* CodeText(int cls, int code, char out[8]);
inline int CodeFrom(uint32_t noise) { return 1 + (int)(Mix(noise, 77) % (uint32_t)kCodeMax); }

// ---- ways to play. A thing GIVES some and LIKES some; it is a partner of what the player has when one likes what the other gives ----
enum Way : int {
    kWayArts = 1, kWayTools = 2, kWayTalismans = 4,
    kWaySwap = 8,    // change weapon, style, move
    kWayStay = 16,   // one weapon, one style, one move
    kWayPulse = 32,  // Ki Pulses
    kWayRisk = 64,   // health is spent or low
    kWayHeal = 128,  // health comes back by fighting
    kWayClean = 256, // do not get hit
    kWayCore = 512,  // soul cores
    kWaySpirit = 1024,  // Guardian Spirit and Spirit/Amrita gauge
    kWayAll = 2047
};

// ---- weapons: three ordinary ones each, by price in the game's own table. [0] is what a run starts with ----
struct WeaponRow { uint16_t id; const char* name; };
constexpr int kLooks = 3;
inline const WeaponRow& WeaponAt(int weapon, int look) {
    static const WeaponRow k[kWeapons][kLooks] = {
        {{0xFB93, "Spear"}, {0x3907, "Cross Spear"}, {0x7695, "Captain's Spear"}},
        {{0x4BF7, "Bizen Tachi"}, {0x93A0, "Bizen Osafune"}, {0xE7AB, "Osafune Kanemitsu"}},
        {{0x8A92, "Iron Switchglaive"}, {0x40E7, "Vermillion Switchglaive"}, {0x00AB, "Seven Scalp Switchglaive"}},
        {{0x4167, "Mino Dual Tachi"}, {0xB446, "Soshu Dual Tachi"}, {0x6C22, "Seki Kanenori Dual Uchigatana"}},
        {{0x1C06, "Palisade Breaker"}, {0x8E8A, "Bandit Axe"}, {0xBBA1, "Heavyweight Axe"}},
        {{0xCCBB, "Yamato Odachi"}, {0x83AA, "Bizen Odachi"}, {0xEF67, "Kobizen Odachi"}},
        {{0xCEBB, "Leather Cestuses"}, {0xA696, "Captain's Cestuses"}, {0xDF3F, "Shugendo Hermit Cestuses"}},
        {{0x1D33, "Footsoldier's Hoko & Shield"}, {0x85A0, "Munechika Hoko & Shield"}, {0xCE8A, "Frontline Hoko & Shield"}},
        {{0xD2C4, "Mino Uchigatana"}, {0x3450, "Yamato Uchigatana"}, {0x74F9, "Bizen Ichimonji"}},
        {{0xE31B, "Mino Dual Uchigatana"}, {0x44BC, "Soshu Dual Uchigatana"}, {0x2C8F, "Seki Kaneyoshi Dual Tachi"}},
        {{0xE75F, "Spy's Kusarigama"}, {0x97C8, "Genin's Kusarigama"}, {0xE109, "Chunin's Kusarigama"}},
        {{0x275D, "Rosewood Tonfa"}, {0xE657, "Ebony Tonfa"}, {0xAC2D, "Ninja's Tonfa"}},
        {{0x4355, "Brigand's Hatchets"}, {0x7027, "Togakushi Ninja Hatchets"}, {0xE932, "Ninja's Hatchets"}},
        {{0xD2FD, "Genin's Splitstaff"}, {0x7D76, "Hunter's Splitstaff"}, {0xF95A, "Chunin's Splitstaff"}},
        {{0x8C65, "Simple Talons"}, {0x435C, "Togakushi Talons"}, {0xF46F, "Chunin's Talons"}},
        {{0x3D07, "Ryukyu Hoko & Shield"}, {0x956C, "Ancient Soldier's Hoko & Shield"}, {0x688F, "Apprentice's Hoko & Shield"}},
    };
    return k[weapon >= 0 && weapon < kWeapons ? weapon : 0][look >= 0 && look < kLooks ? look : 0];
}
// ---- armour: whole sets by piece. heavy = the game's Samurai side of the table ----
enum ArmourSet : int { kFootsoldier = 0, kShinobiSet, kOnmyoHunting, kRonin, kExorcist, kArmourSets };
struct ArmourRow { const char* set; bool heavy; uint16_t id[kSlots]; const char* piece[kSlots]; };
inline const ArmourRow& ArmourAt(int set) {
    static const ArmourRow k[kArmourSets] = {
        {"Footsoldier's", true, {0xBFD7, 0x35BC, 0xCF1C, 0xC1FA, 0x9BB6}, {"Hat", "Cuirass", "Gauntlets", "Waistguard", "Greaves"}},
        {"Shinobi", false, {0x6251, 0x729C, 0x6BE2, 0xEA60, 0x3C18}, {"Hood", "Robes", "Bracers", "Hakama", "Gaiters"}},
        {"Onmyo Hunting", false, {0x1F43, 0x7037, 0x2620, 0x79E3, 0xCE26}, {"Hat", "Garb", "Bracers", "Hakama", "Shoes"}},
        {"Ronin's", true, {0xFA7A, 0xA317, 0x5044, 0x32CE, 0x7D6E}, {"Faceplate", "Cuirass", "Gauntlets", "Waistguard", "Greaves"}},
        {"Exorcist's", true, {0x179F, 0x8038, 0x5AD1, 0xBD65, 0x2E80}, {"Hat", "Cuirass", "Gauntlets", "Waistguard", "Greaves"}},
    };
    return k[set >= 0 && set < kArmourSets ? set : 0];
}
// ---- the three Martial Arts a weapon starts with. They are also the ones a run can make stronger; the others are learned one by one (rl_learn_calc.h).
// Each has a button of its own in the game's skill table (+0x2C, stances +0xBA), so all three are on at once. A Samurai weapon has one for each stance, and all
// of them have a command that is easy to press on the ground (tests/rl_content_test.cpp). The weapon of each is the one in its row of that table (+0xAC) ----
struct ArtRow { uint16_t skill; const char* name; };
constexpr int kArtsEach = 3;
inline const ArtRow& ArtAt(int weapon, int i) {
    static const ArtRow k[kWeapons][kArtsEach] = {
        {{0x5766, "Twisting Spear"}, {0xF395, "Water Wheel"}, {0xA6E1, "Flying Monkey"}},
        {{0x60C7, "Sword Ki"}, {0xEE16, "Swallow's Wing"}, {0xAC88, "Heaven Flash"}},
        {{0xE125, "Skyward Blade"}, {0x042B, "Infinite Retribution"}, {0x3C27, "Blinding Edge"}},
        {{0x1AB3, "Twin Dragons"}, {0x4226, "God of Wind"}, {0x81D3, "Cherry Blossom"}},
        {{0xECB8, "Rampage"}, {0x6087, "Southpaw"}, {0x6605, "Spirit Storm"}},
        {{0xDBA7, "Swirling Snow"}, {0xB3AB, "Crashing Waves"}, {0xD792, "Twin Moons"}},
        {{0xF54D, "Battering Ram"}, {0x653C, "Wolf Claw"}, {0xADAA, "Ocean Zephyr"}},
        {{0x3111, "Bamboo Split"}, {0xFE76, "Guard Punch"}, {0x1CD1, "Havoc Strike"}},
        {{0x4010, "Kickslash"}, {0xF465, "Wagon Kick"}, {0x9F92, "Haze"}},
        {{0x417E, "Cloudsplitter"}, {0x4F21, "Wave Slash"}, {0xB319, "Abscission"}},
        {{0xEF0B, "Reedcutter"}, {0x1229, "Whirlwind"}, {0x2078, "Serpent Strike"}},
        {{0x86B3, "Demon Dance"}, {0x902D, "Storm of Strikes"}, {0xA60C, "Mountain Breaker"}},
        {{0x203C, "Dual Hawks"}, {0xE10B, "Mountain Hawk"}, {0x4016, "Heaven's Clash"}},
        {{0xA164, "Orion's Belt"}, {0xD6F9, "Heron Kick"}, {0x2E00, "Fill the Void"}},
        {{0x1A98, "Mist Slash"}, {0x6A48, "Flying Buck"}, {0x8CFB, "Dragonfly Reversal"}},
        {{0x60A3, "Bedrock Breaker"}, {0x35B7, "Flying Roundhouse"}, {0xE11D, "Slashing Butterfly"}},
    };
    return k[weapon >= 0 && weapon < kWeapons ? weapon : 0][i >= 0 && i < kArtsEach ? i : 0];
}

// ---- the classes ----
enum Class : int { kWarrior = 0, kShinobi, kMage, kClasses, kMine = kClasses, kWho };  // kMine: no class, the player's own character ("My build")
constexpr int kStatMain = 24, kStatOther = 7, kStartAhead = 5, kStartElixirs = 5;  // the start: stats, how many levels the gear is above the first room, elixirs
constexpr int kStatMax = 99, kPicks = 3, kStartTools = 3;
struct ClassRow {
    const char* name; const char* what;     // what it is, one line. What it starts with is read from its start kit (rl_start_calc.h)
    int armour;                             // ArmourSet
    int stat[2];                            // the two that start at kStatMain, the others at kStatOther
    int pick[2][kPicks];                    // Weapon, by style
    const char* tools[kStartTools];         // names out of rl_rewards_calc.h's table, "" = none
    const char *ranged, *accessory;         // the same
    int fx, fxValue;                        // the passive
    const char* passive; const char* text;
    int gives, likes;                       // Way: what the passive goes with
    int ways;                               // what this class sees a little more often
};
inline const ClassRow& ClassAt(int c) {
    static const ClassRow k[kWho] = {
        {"Samurai", "Heavy armour, most health and strength.", kFootsoldier, {kConstitution, kStrength}, {{kAxe, kOdachi, kHoko}, {kNinjaHoko, kTonfa, kHatchets}}, {"", "", ""}, "Ryomen Sukuna's Bow", "Medicine Case",
         kFxStrongHeals, 50, "Blood for Blood", "A strong attack that hits heals half of the last hit you took.", kWayHeal, kWayRisk, kWayRisk | kWayArts | kWayStay | kWaySpirit},
        {"Ninja", "Light armour, three ninjutsu.", kShinobiSet, {kSkill, kStamina}, {{kFists, kDualSwords, kSword}, {kKusarigama, kTalons, kNinjaDuals}}, {"Shuriken", "Storm Kunai", "Groundfire"}, "Seer's Bow", "Yata Mirror",
         kFxDodgeGivesUse, 1, "Empty Sleeve", "Ninja style: an Evade right before a hit gives back one ninjutsu use.", kWayClean, kWayTools, kWayTools | kWaySwap | kWayClean | kWayCore},
        {"Onmyo Mage", "Light armour, three talismans.", kOnmyoHunting, {kMagic, kIntellect}, {{kSwitchglaive, kSpear, kFists}, {kSplitstaff, kHatchets, kNinjaSword}},
         {"Fire Talisman", "Sloth Talisman", "Barrier Talisman"}, "Seer's Bow", "Prayer Beads",
         kFxHitsGiveUse, 12, "Ink and Steel", "Every twelfth weapon hit gives back one talisman use.", kWayTalismans, kWayTalismans, kWayTalismans | kWaySwap | kWayCore | kWaySpirit | kWayHeal},
        {"My build", "Your own character as it is.", 0, {-1, -1}, {{0, 0, 0}, {8, 8, 8}}, {"", "", ""}, "", "", kFxNone, 0, "", "", 0, 0, 0},  // the page and the records name it; nothing of it is handed out
    };
    return k[c >= 0 && c < kWho ? c : 0];
}
// What a run may start with: all eight of a style. The class's own three stand first, they only suit it best; the others follow in their usual order.
constexpr int kStartPicks = 8;
inline int StartWeapon(int cls, int style, int i) {
    const int* const own = ClassAt(cls).pick[style];
    if (i >= 0 && i < kPicks) return own[i];
    int n = kPicks;
    for (int w = style * 8; w < style * 8 + 8; ++w) {
        if (w == own[0] || w == own[1] || w == own[2]) continue;
        if (n++ == i) return w;
    }
    return own[0];
}
inline const char* CodeText(int cls, int code, char out[8]) {
    int n = code < 0 ? 0 : code > kCodeMax ? kCodeMax : code; char* p = out;
    if (cls == kMine) *p++ = 'M';
    for (int i = 4; i >= 0; --i, n /= 10) p[i] = (char)('0' + n % 10);
    p[5] = 0;
    return out;
}
inline int StartStat(int cls, int stat) { const ClassRow& c = ClassAt(cls); return c.stat[0] == stat || c.stat[1] == stat ? kStatMain : kStatOther; }

// ---- skills of the game every new character has from the first room on: the three stances, Ki Pulse and Mist. Flux and Evade stand in rl_rewards_calc.h ----
struct BaseSkill { uint16_t id; const char* name; };
constexpr int kBaseSkills = 5;
inline const BaseSkill& BaseSkillAt(int i) {
    static const BaseSkill k[kBaseSkills] = {{0x0864, "High Stance"}, {0x6121, "Mid Stance"}, {0xE644, "Low Stance"}, {0x4CA5, "Ki Pulse"}, {0xFF57, "Mist"}};
    return k[i >= 0 && i < kBaseSkills ? i : 0];
}
// ---- the items these tables make ----
inline Item MakeWeapon(int weapon, int look, int level) {
    Item it; const WeaponRow& w = WeaponAt(weapon, look);
    it.kind = kItWeapon; it.weapon = (int16_t)weapon; it.gameId = w.id; it.proof = kFromTable; it.level = level;
    SetText(it.name, sizeof it.name, w.name); SetText(it.text, sizeof it.text, WeaponName(weapon));
    return it;
}
inline Item MakeArmour(int set, int slot, int level) {
    Item it; const ArmourRow& a = ArmourAt(set);
    it.kind = kItArmour; it.slot = (int16_t)slot; it.gameId = a.id[slot]; it.proof = kFromTable; it.level = level;
    SetText(it.name, sizeof it.name, a.set); const int n = (int)std::strlen(it.name);
    SetText(it.name + n, (int)sizeof it.name - n, " "); SetText(it.name + n + 1, (int)sizeof it.name - n - 1, a.piece[slot]);
    SetText(it.text, sizeof it.text, a.heavy ? "Heavy: less damage taken, slower Ki." : "Light: more damage taken, faster Ki.");
    return it;
}
// ---- the two Guardian Spirits of a class run: one for the Samurai style, one for the Ninja style. The kit asks the game's own row whether it fits there ----
struct SpiritRow { const char* name; uint16_t samId, ninId; const char* text; };
constexpr int kSpirits = 6;
inline const SpiritRow& SpiritAt(int i) {
    static const SpiritRow k[kSpirits] = {
        {"Kusanagi", 219, 391, "Kusanagi for both styles."},
        {"Guhin & Nekomata", 15, 197, "Guhin for the Samurai style, Nekomata for the Ninja style."},
        {"Shin-Roku & Enko", 292, 359, "Shin-Roku for the Samurai style, Enko for the Ninja style."},
        {"Kongojishi", 3, 240, "Kongojishi for both styles."},
        {"Oh & Ho", 37, 137, "Oh for the Samurai style, Ho for the Ninja style."},
        {"Ho-oh", 349, 380, "Ho-oh for both styles."},
    };
    return k[i >= 0 && i < kSpirits ? i : 0];
}
inline Item MakeSpirit(int spirit, int style) {
    Item it; const SpiritRow& s = SpiritAt(spirit);
    it.kind = kItSpirit; it.slot = (int16_t)(style ? 1 : 0); it.gameId = style ? s.ninId : s.samId; it.proof = kFromTable;
    SetText(it.name, sizeof it.name, s.name); SetText(it.text, sizeof it.text, s.text);
    return it;
}

inline Item MakeStat(int stat, int points) {
    Item it; it.kind = kItStat; it.stat = (int16_t)stat; it.amount = points;
    SetText(it.name, sizeof it.name, StatName(stat));
    return it;
}

}  // namespace rl
