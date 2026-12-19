// bossrush_list_calc.h - Boss Rush lists: boss ids, the custom list (parse / join / add / remove / move) and the presets derived from the
// catalogue rows Boss Matches loaded (never a hand-written id list). Pure, no game access: Nioh3BossRematch/tests/boss_rush_test.cpp.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "../rematch_core.h"

namespace brush {

constexpr int kMaxEntries = 96;               // custom list cap (and the run's; Everything fits)
constexpr size_t kIdMax = 23;                 // rcore::Row::id is char[24]

// ---- ids and the custom list ----
inline bool ValidId(const std::string& id) {
    if (id.empty() || id.size() > kIdMax) return false;
    for (char c : id)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}
// '|' ',' ';' or white space separate ids. Invalid tokens and repeats are dropped; at most kMaxEntries are kept.
inline std::vector<std::string> ParseList(const std::string& text) {
    std::vector<std::string> out;
    std::string tok;
    auto flush = [&]() {
        if (!tok.empty() && ValidId(tok) && (int)out.size() < kMaxEntries) {
            bool dup = false;
            for (const auto& s : out) dup |= s == tok;
            if (!dup) out.push_back(tok);
        }
        tok.clear();
    };
    for (char c : text) {
        if (c == '|' || c == ',' || c == ';' || c == ' ' || c == '\t' || c == '\r' || c == '\n') flush();
        else tok += c;
    }
    flush();
    return out;
}
inline std::string JoinList(const std::vector<std::string>& ids) {
    std::string s;
    for (const auto& id : ids) {
        if (!ValidId(id)) continue;
        if (!s.empty()) s += '|';
        s += id;
    }
    return s;
}
inline int IndexOf(const std::vector<std::string>& ids, const std::string& id) {
    for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == id) return (int)i;
    return -1;
}
enum AddResult : int { kAdded = 0, kAddFull = 1, kAddDup = 2, kAddBad = 3 };
inline int AddEntry(std::vector<std::string>& ids, const std::string& id) {
    if (!ValidId(id)) return kAddBad;
    if (IndexOf(ids, id) >= 0) return kAddDup;
    if ((int)ids.size() >= kMaxEntries) return kAddFull;
    ids.push_back(id);
    return kAdded;
}
inline bool RemoveAt(std::vector<std::string>& ids, int i) {
    if (i < 0 || i >= (int)ids.size()) return false;
    ids.erase(ids.begin() + i);
    return true;
}
// moves entry i one place (dir < 0 earlier, > 0 later); returns its new index (unchanged at an end, -1 for a bad index)
inline int MoveAt(std::vector<std::string>& ids, int i, int dir) {
    if (i < 0 || i >= (int)ids.size()) return -1;
    const int j = dir < 0 ? i - 1 : dir > 0 ? i + 1 : i;
    if (j < 0 || j >= (int)ids.size() || j == i) return i;
    std::swap(ids[(size_t)i], ids[(size_t)j]);
    return j;
}

// ---- presets: derived from the catalogue rows Boss Matches loaded, never a hand-written id list ----
// Every preset entry is a Fight now boss (route R with a start point) with no catalogue warning. Custom stays last (the copy row skips it).
enum Preset : int {
    kStory = 0, kGauntlet, kFinales, kHardest5,          // story picks
    kOpeners, kSengokuStory, kHeianStory, kEdoStory, kBakumatsuStory,   // short runs (3 - 5 bosses, kShortMax): by chapter
    kKeianSolos, kShimabaraSolos, kCrucibleYokai, kWarlords, kDuellists, kTagTeams, kDojoVeteran,  // short runs: by DLC / kind
    kQuick3, kRandom5, kRandom10,                        // random (a new draw after every start)
    kEverything, kBase, kDlc, kKeian, kShimabara,        // by game part
    kSengoku, kHeian, kYamataiEdo, kBakumatsu,           // by era
    kYokai, kHumans, kDuos, kDojo,                       // by kind
    kCustom, kPresetCount
};
inline const char* PresetName(int p) {
    static const char* const n[kPresetCount] = {"Main story", "Gauntlet", "Era finales", "Hardest 5",
        "Era openers", "Sengoku story", "Heian story", "Yamatai & Edo story", "Bakumatsu story", "Keian solos", "Shimabara solos",
        "Crucible yokai", "Story warlords", "Side duellists", "Tag teams", "Veteran Dojo", "Quick 3 (random)", "Random 5", "Random 10",
        "Everything", "Base game", "DLC bosses (story)", "DLC 1: Keian", "DLC 2: Shimabara", "Era: Sengoku", "Era: Heian", "Era: Yamatai & Edo",
        "Era: Bakumatsu", "Yokai only", "Humans only", "Duos & groups", "Dojo masters", "Custom"};
    return p >= 0 && p < kPresetCount ? n[p] : "?";
}
inline const char* PresetKey(int p) {
    static const char* const n[kPresetCount] = {"story", "gauntlet", "finales", "hardest5", "openers", "sengoku_story", "heian_story",
        "edo_story", "bakumatsu_story", "keian_solos", "shimabara_solos", "crucible_yokai", "warlords", "duellists", "tag_teams", "dojo_veteran", "quick3", "random5", "random10", "everything", "base", "dlc",
        "keian", "shimabara", "sengoku", "heian", "yamatai_edo", "bakumatsu", "yokai", "humans", "duos", "dojo", "custom"};
    return p >= 0 && p < kPresetCount ? n[p] : "story";
}
// the picker page's groups (in this order)
inline const char* PresetGroup(int p) {
    return p <= kHardest5 ? "Story" : p <= kDojoVeteran ? "Short runs (3 - 5 bosses)" : p <= kRandom10 ? "Random (a new draw after every start)" : p <= kShimabara ? "By game part"
         : p <= kBakumatsu ? "By era" : p <= kDojo ? "By kind" : "Your own list";
}
inline bool PresetRandom(int p) { return p == kQuick3 || p == kRandom5 || p == kRandom10; }
inline const char* PresetHelp(int p) {
    switch (p) {
    case kStory: return "The prologue, then every base-game story boss in story order.";
    case kGauntlet: return "A short run: the last single-boss story fight of each base-game era.";
    case kFinales: return "The last story fight of every era, DLC included, in order.";
    case kHardest5: return "The last five era finales (the late game and both DLC).";
    case kOpeners: return "The first lone boss of every base-game era: four gatekeepers, back to back.";
    case kSengokuStory: return "Takeda's war in five fights, from Hitokoto Slope to the Tiger of Kai himself.";
    case kHeianStory: return "Tengu, oni and the Minamoto: the five story fights of the Heian era.";
    case kEdoStory: return "Kusanagi, Hiruko, then Gozuki and Kunimatsu: the road back to Edo.";
    case kBakumatsuStory: return "Takasugi's strings, the Accursed Temple and the Scion of the Gods.";
    case kKeianSolos: return "DLC 1's one-on-one fights: no partners, no excuses.";
    case kShimabaraSolos: return "DLC 2's one-on-one fights, from Amakusa Shiro to the Fabricated Warrior.";
    case kCrucibleYokai: return "Lone yokai from the Crucible side stories, with nowhere to hide.";
    case kWarlords: return "The main story's lone human generals: one blade each, no yokai tricks.";
    case kDuellists: return "Hanzo, Okita and the DLC rivals: side-story duels that punish every opening.";
    case kTagTeams: return "Two bosses at once, five times over: watch both or eat both.";
    case kDojoVeteran: return "Warrior, Ninja and Onmyo at Veteran: steel, shadow and spells.";
    case kQuick3: return "Three random single bosses (no Dojo). A new draw after every start.";
    case kRandom5: return "Five random bosses (no Dojo). A new draw after every start.";
    case kRandom10: return "Ten random bosses (no Dojo). A new draw after every start.";
    case kEverything: return "Every Fight now boss of the catalogue, in catalogue order.";
    case kBase: return "Every base-game boss (story, side and crucible fights, no Dojo), in order.";
    case kDlc: return "The story bosses of both DLC.";
    case kKeian: return "Every boss of DLC 1 (Keian).";
    case kShimabara: return "Every boss of DLC 2 (Shimabara).";
    case kSengoku: case kHeian: case kYamataiEdo: case kBakumatsu: return "Every boss of this era, in order.";
    case kYokai: return "Only yokai bosses (fights with a human in them are left out).";
    case kHumans: return "Only human bosses (no Dojo; fights with a yokai in them are left out).";
    case kDuos: return "Only fights with two or more bosses at once.";
    case kDojo: return "The Dojo masters: Way of the Warrior, Ninja and Onmyo, Novice to Veteran.";
    default: return "Your own list: Edit custom run.";
    }
}
inline bool IsDlcRegion(const char* region) { return region && strstr(region, "DLC") != nullptr; }
// one named boss: no "A & B" pair and not a truncated multi-boss name ("A & B & C...")
inline bool SingleBoss(const rcore::Row& r) { return !strstr(r.name, " & ") && !strstr(r.name, "..."); }
// a preset entry: a replayable mission with a Fight now start point and no known live problem (the catalogue warning column)
inline bool PresetCandidate(const rcore::Row& r) {
    return r.route == rcore::kR && r.missionId && r.fightStart && !r.warning[0] && r.id[0];
}
inline bool ClassIs(const rcore::Row& r, const char* c) { return !strcmp(r.missionClass, c); }
inline bool RegionIs(const rcore::Row& r, const char* a, const char* b = nullptr, const char* c = nullptr) {
    return !strcmp(r.region, a) || (b && !strcmp(r.region, b)) || (c && !strcmp(r.region, c));
}
// ---- yokai / human: by the boss names of the row (the catalogue has no such column). A name that is in neither list (or a truncated
// multi-boss name) is unknown: the row is in neither preset. ----
enum Kind : int { kKindUnknown = 0, kKindYokai = 1, kKindHuman = 2, kKindMixed = 3 };
inline bool NameIn(const std::string& n, const char* const* list) { for (; *list; ++list) if (n == *list) return true; return false; }
inline int BossKind(const std::string& name) {  // one boss name, any " (mission)" suffix removed
    static const char* const yokai[] = {"Enenra", "Jakotsu-baba", "Ryomen Sukuna", "Hino-enma", "Ippon-Datara", "Kamaitachi", "Great Tengu", "Otoroshi",
        "Ibaraki Doji", "Kusanagi", "Hiruko", "Onryoki", "Gozuki", "Mezuki", "Death Veil", "Demon of Envy", "Demon of Obsession", "Demon of Pride",
        "Bloodedge Demon", "Joro-gumo", "Kasha", "Onmoraki", "Nuribotoke", "Red Kappa", "Giant Toad", "Yamahime", "Tsuchigumo", "Nue", nullptr};
    static const char* const human[] = {"Yamagata Masakage", "Anayama Nobutada", "Baba Nobuharu", "Kosaka Masanobu", "Naito Masatoyo", "Takeda Shingen",
        "Hattori Hanzo", "Kajiwara Kagetoki", "Minamoto no Yoritomo", "Minamoto no Yoshitsune", "Nasu no Yoichi", "Tokugawa Kunimatsu", "Honda Tadakatsu",
        "Takasugi Shinsaku", "Hijikata Toshizo", "Kondo Isami", "Okita Soji", "Tokugawa Yoshinobu", "Nagakura Shinpachi", "Yagyu Jubei", "Kanai Hanbei",
        "Marubashi Chuya", "Kumagai Naoyoshi", "Saito Fuku", "Yagyu Munenori", "Kawara Jurobei", "Amakusa Shiro", "Joseph", "Arie Kenmotsu",
        "Sagebari Kinsaku", "Beatrice the Prudent", "Rodrigo", nullptr};
    return NameIn(name, yokai) ? kKindYokai : NameIn(name, human) ? kKindHuman : kKindUnknown;
}
inline int RowKind(const rcore::Row& r) {
    if (strstr(r.name, "...")) return kKindUnknown;  // truncated: the rest of the bosses is not known
    int k = 0;
    std::string s = r.name;
    for (size_t at = 0; at <= s.size();) {
        size_t e = s.find(" & ", at);
        std::string part = s.substr(at, e == std::string::npos ? std::string::npos : e - at);
        const size_t paren = part.find(" (");
        if (paren != std::string::npos) part.erase(paren);
        const int b = BossKind(part);
        if (!b) return kKindUnknown;
        k |= b;
        if (e == std::string::npos) break;
        at = e + 3;
    }
    return k;
}
// the number of bosses of a fight row (" & " joins them); 0 = a truncated name ("A & B & C...": more than shown)
inline int BossCount(const rcore::Row& r) {
    if (strstr(r.name, "...")) return 0;
    int n = 1;
    for (const char* p = r.name; (p = strstr(p, " & ")) != nullptr; p += 3) ++n;
    return n;
}
// the short runs (kOpeners..kDojoVeteran): at most this many bosses, the first ones in catalogue order
constexpr int kShortMax = 5;
inline bool PresetShort(int p) { return p >= kOpeners && p <= kDojoVeteran; }
// the random presets' draw (xorshift32; the same seed = the same draw)
inline uint32_t PresetRand(uint32_t& x) { if (!x) x = 0x9E3779B9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
// The ids of a preset (Custom: empty; the caller has the custom list). seed: the random presets' draw.
// Main story: the prologue, then every base-game 'main' mission in catalogue order (tools/rematch_catalog.py sorts by its era list).
// Gauntlet: the last single-boss 'main' fight of each base-game era. Era finales: the last 'main' fight of every region (DLC too).
// test11 (user 2:17 "boss rush should not depend on ur save file to pick bosses just like how boss match training work"; 2:18 "if u don't
// got dlc u cant use those bosses"): the presets come from the full catalogue, never from save progress. locked (optional, by row index):
// the rows of a DLC the player does not own (Boss Matches' DlcLockForRow, rematch.cpp:1188); they are left out of every preset and draw.
inline std::vector<std::string> PresetIds(int preset, const std::vector<rcore::Row>& rows, uint32_t seed = 0, const std::vector<char>* locked = nullptr) {
    std::vector<std::string> out;
    auto open = [&](size_t i) { return !locked || i >= locked->size() || !(*locked)[i]; };
    const int cap = PresetShort(preset) ? kShortMax : kMaxEntries;
    auto push = [&](const rcore::Row& r) { if ((int)out.size() < cap && IndexOf(out, r.id) < 0) out.push_back(r.id); };
    auto all = [&](auto pred) { for (size_t i = 0; i < rows.size(); ++i) if (open(i) && PresetCandidate(rows[i]) && pred(rows[i])) push(rows[i]); };
    auto lastPerRegion = [&](auto pred) {
        std::vector<std::string> regions;
        std::vector<int> last;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            if (!open(i) || !PresetCandidate(r) || !pred(r)) continue;
            const int k = IndexOf(regions, r.region);
            if (k < 0) { regions.push_back(r.region); last.push_back((int)i); }
            else last[(size_t)k] = (int)i;
        }
        return last;
    };
    auto firstPerRegion = [&](auto pred) {
        std::vector<std::string> regions;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            if (!open(i) || !PresetCandidate(r) || !pred(r) || IndexOf(regions, r.region) >= 0) continue;
            regions.push_back(r.region);
            push(r);
        }
    };
    switch (preset) {
    case kStory:
        all([](const rcore::Row& r) { return !IsDlcRegion(r.region) && ClassIs(r, "prologue"); });
        all([](const rcore::Row& r) { return !IsDlcRegion(r.region) && ClassIs(r, "main"); });
        break;
    case kGauntlet:
        for (int i : lastPerRegion([](const rcore::Row& r) { return !IsDlcRegion(r.region) && ClassIs(r, "main") && SingleBoss(r); })) push(rows[(size_t)i]);
        break;
    case kFinales:
    case kHardest5: {
        const std::vector<int> f = lastPerRegion([](const rcore::Row& r) { return ClassIs(r, "main"); });
        const size_t from = preset == kHardest5 && f.size() > 5 ? f.size() - 5 : 0;
        for (size_t i = from; i < f.size(); ++i) push(rows[(size_t)f[i]]);
        break;
    }
    // ---- short runs (3 - 5 bosses): each a rule over the catalogue columns (region, mission_class, mission name, boss names) ----
    case kOpeners:  // the first single-boss story fight of each base-game era
        firstPerRegion([](const rcore::Row& r) { return !IsDlcRegion(r.region) && ClassIs(r, "main") && SingleBoss(r); });
        break;
    case kSengokuStory: all([](const rcore::Row& r) { return RegionIs(r, "Sengoku") && ClassIs(r, "main"); }); break;
    case kHeianStory: all([](const rcore::Row& r) { return RegionIs(r, "Heian") && ClassIs(r, "main"); }); break;
    case kEdoStory: all([](const rcore::Row& r) { return RegionIs(r, "Yamatai", "Edo finale", "Edo post") && ClassIs(r, "main"); }); break;
    case kBakumatsuStory: all([](const rcore::Row& r) { return RegionIs(r, "Bakumatsu") && ClassIs(r, "main"); }); break;
    case kKeianSolos: all([](const rcore::Row& r) { return IsDlcRegion(r.region) && strstr(r.region, "Keian") && SingleBoss(r); }); break;
    case kShimabaraSolos: all([](const rcore::Row& r) { return IsDlcRegion(r.region) && strstr(r.region, "Shimabara") && SingleBoss(r); }); break;
    case kCrucibleYokai: all([](const rcore::Row& r) { return ClassIs(r, "optional-crucible-story") && SingleBoss(r) && RowKind(r) == kKindYokai; }); break;
    case kWarlords: all([](const rcore::Row& r) { return !IsDlcRegion(r.region) && ClassIs(r, "main") && SingleBoss(r) && RowKind(r) == kKindHuman; }); break;
    case kDuellists:  // lone humans outside the story, the prologue and the Dojo (side stories, crucible duels, linked battles)
        all([](const rcore::Row& r) { return SingleBoss(r) && RowKind(r) == kKindHuman && !ClassIs(r, "main") && !ClassIs(r, "prologue") && !ClassIs(r, "dojo-way"); });
        break;
    case kTagTeams: all([](const rcore::Row& r) { return BossCount(r) == 2; }); break;
    case kDojoVeteran: all([](const rcore::Row& r) { return ClassIs(r, "dojo-way") && strstr(r.mission, "Veteran") != nullptr; }); break;
    case kQuick3:
    case kRandom5:
    case kRandom10: {
        std::vector<int> pool;
        for (size_t i = 0; i < rows.size(); ++i)
            if (open(i) && PresetCandidate(rows[i]) && !ClassIs(rows[i], "dojo-way") && (preset != kQuick3 || SingleBoss(rows[i]))) pool.push_back((int)i);
        uint32_t x = seed ? seed : 1u;
        for (size_t i = pool.size(); i > 1; --i) std::swap(pool[i - 1], pool[PresetRand(x) % i]);
        const size_t n = preset == kQuick3 ? 3 : preset == kRandom5 ? 5 : 10;
        for (size_t i = 0; i < pool.size() && i < n; ++i) push(rows[(size_t)pool[i]]);
        break;
    }
    case kEverything: all([](const rcore::Row&) { return true; }); break;
    case kBase: all([](const rcore::Row& r) { return !IsDlcRegion(r.region) && !ClassIs(r, "dojo-way"); }); break;
    case kDlc: all([](const rcore::Row& r) { return IsDlcRegion(r.region) && ClassIs(r, "main"); }); break;
    case kKeian: all([](const rcore::Row& r) { return IsDlcRegion(r.region) && strstr(r.region, "Keian") != nullptr; }); break;
    case kShimabara: all([](const rcore::Row& r) { return IsDlcRegion(r.region) && strstr(r.region, "Shimabara") != nullptr; }); break;
    case kSengoku: all([](const rcore::Row& r) { return RegionIs(r, "Sengoku"); }); break;
    case kHeian: all([](const rcore::Row& r) { return RegionIs(r, "Heian"); }); break;
    case kYamataiEdo: all([](const rcore::Row& r) { return RegionIs(r, "Yamatai", "Edo finale", "Edo post"); }); break;
    case kBakumatsu: all([](const rcore::Row& r) { return RegionIs(r, "Bakumatsu"); }); break;
    case kYokai: all([](const rcore::Row& r) { return RowKind(r) == kKindYokai; }); break;
    case kHumans: all([](const rcore::Row& r) { return RowKind(r) == kKindHuman && !ClassIs(r, "dojo-way"); }); break;
    case kDuos: all([](const rcore::Row& r) { return !SingleBoss(r); }); break;
    case kDojo: all([](const rcore::Row& r) { return ClassIs(r, "dojo-way"); }); break;
    default: break;
    }
    return out;
}
// test11 (user 2:17 / 2:18): can this catalogue row be in a run? Technical facts only, the same any save: in the catalogue, a boss route
// with a mission id (not a Picture Scroll), the DLC check Boss Matches / Training use (dlc: DlcLockForRow's message, nullptr = owned or
// base game), and a way to put it in the run's arena: Training's summon (summon: RushHereWhy, Nioh3Training_CanSummon, the same summon as
// Training's "Summon a boss here") or else its own arena's Fight now (ownArena: CanArena). There is deliberately no save-progress input
// (test10 and earlier skipped every boss "not beaten yet on this save"). nullptr = it can.
struct RowCan {
    bool inCatalogue = false;
    bool pictureScroll = false;
    bool bossRoute = false;        // route R / H / D with a mission id
    const char* dlc = nullptr;
    const char* summon = nullptr;
    const char* ownArena = nullptr;
};
inline const char* RowWhy(const RowCan& c) {
    if (!c.inCatalogue) return "not in the boss catalogue";
    if (c.pictureScroll) return "a Picture Scroll has no boss arena";
    if (!c.bossRoute) return "no Fight now route";
    if (c.dlc) return c.dlc;
    if (!c.summon || !c.ownArena) return nullptr;
    return c.summon;
}

}  // namespace brush
