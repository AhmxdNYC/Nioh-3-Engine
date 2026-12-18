// bossrush_list_calc.h - Boss Rush lists: boss ids, the custom list (parse / join / add / remove / move) and the presets derived from the
// catalogue rows Boss Matches loaded (never a hand-written id list). Pure, no game access: Nioh3BossRematch/tests/boss_rush_test.cpp.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "../rematch_core.h"

namespace brush {

constexpr int kMaxEntries = 32;               // custom list cap (and the run's)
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
enum Preset : int { kStory = 0, kDlc = 1, kGauntlet = 2, kCustom = 3, kPresetCount = 4 };
inline const char* PresetName(int p) {
    static const char* const n[] = {"Main story", "DLC bosses", "Gauntlet", "Custom"};
    return p >= 0 && p < kPresetCount ? n[p] : "?";
}
inline const char* PresetKey(int p) {
    static const char* const n[] = {"story", "dlc", "gauntlet", "custom"};
    return p >= 0 && p < kPresetCount ? n[p] : "story";
}
inline bool IsDlcRegion(const char* region) { return region && strstr(region, "DLC") != nullptr; }
// one named boss: no "A & B" pair and not a truncated multi-boss name ("A & B & C...")
inline bool SingleBoss(const rcore::Row& r) { return !strstr(r.name, " & ") && !strstr(r.name, "..."); }
// a preset entry: a replayable mission with a Fight now start point and no known live problem (the catalogue warning column)
inline bool PresetCandidate(const rcore::Row& r) {
    return r.route == rcore::kR && r.missionId && r.fightStart && !r.warning[0] && r.id[0];
}
inline bool ClassIs(const rcore::Row& r, const char* c) { return !strcmp(r.missionClass, c); }
// Main story: the prologue, then every base-game 'main' mission in catalogue order (tools/rematch_catalog.py sorts by its era list).
// DLC bosses: every 'main' mission of a DLC region, catalogue order.
// Gauntlet: a short run, the last single-boss 'main' fight of each base-game era (catalogue order).
inline std::vector<std::string> PresetIds(int preset, const std::vector<rcore::Row>& rows) {
    std::vector<std::string> out;
    auto push = [&](const rcore::Row& r) { if ((int)out.size() < kMaxEntries && IndexOf(out, r.id) < 0) out.push_back(r.id); };
    if (preset == kStory) {
        for (const auto& r : rows) if (PresetCandidate(r) && !IsDlcRegion(r.region) && ClassIs(r, "prologue")) push(r);
        for (const auto& r : rows) if (PresetCandidate(r) && !IsDlcRegion(r.region) && ClassIs(r, "main")) push(r);
    } else if (preset == kDlc) {
        for (const auto& r : rows) if (PresetCandidate(r) && IsDlcRegion(r.region) && ClassIs(r, "main")) push(r);
    } else if (preset == kGauntlet) {
        std::vector<std::string> regions;
        std::vector<int> last;
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            if (!PresetCandidate(r) || IsDlcRegion(r.region) || !ClassIs(r, "main") || !SingleBoss(r)) continue;
            const int k = IndexOf(regions, r.region);
            if (k < 0) { regions.push_back(r.region); last.push_back((int)i); }
            else last[(size_t)k] = (int)i;
        }
        for (int i : last) push(rows[(size_t)i]);
    }
    return out;
}

}  // namespace brush
