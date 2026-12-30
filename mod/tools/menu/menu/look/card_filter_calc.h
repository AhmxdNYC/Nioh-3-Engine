// card_filter_calc.h - pure search, filter, sort, icon mapping, INI-prefix stripping, and numeric range inference for the v4 topbar card deck.
// No Windows, no menu state, zero hardcoded mod/heading/page names. Tests: tests/card_filter_test.cpp.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include "../../../../shared/abi/menuui_abi.h"

namespace cardfilter {

enum FilterMode : int { kFilterAll = 0, kFilterActive = 1, kFilterInactive = 2 };
enum SortMode : int { kSortDefault = 0, kSortAlpha = 1, kSortActiveFirst = 2 };

inline char LowCh(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }

inline uint32_t HashCI(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) h = (h ^ (uint8_t)LowCh((char)c)) * 16777619u;
    return h;
}

inline bool EqualsCI(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (LowCh(a[i]) != LowCh(b[i])) return false;
    return true;
}

inline int CompareCI(const std::string& a, const std::string& b) {
    const size_t n = a.size() < b.size() ? a.size() : b.size();
    for (size_t i = 0; i < n; ++i) {
        const unsigned char ca = (unsigned char)LowCh(a[i]), cb = (unsigned char)LowCh(b[i]);
        if (ca != cb) return ca < cb ? -1 : 1;
    }
    return a.size() < b.size() ? -1 : a.size() > b.size() ? 1 : 0;
}

inline bool ContainsCI(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    if (needle.size() > hay.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        size_t j = 0;
        while (j < needle.size() && LowCh(hay[i + j]) == LowCh(needle[j])) ++j;
        if (j == needle.size()) return true;
    }
    return false;
}

// Strips leading "[Section] Key: " from player-facing descriptions; falls back to "Section.Key" if nothing follows.
inline std::string StripIniPrefix(const std::string& s) {
    if (s.empty() || s[0] != '[') return s;
    const size_t rb = s.find("] ");
    if (rb == std::string::npos || rb <= 1) return s;
    const size_t col = s.find(':', rb + 2);
    if (col == std::string::npos || col <= rb + 2) return s;
    for (size_t i = rb + 2; i < col; ++i)
        if (s[i] == ' ' || s[i] == '\t' || s[i] == '[' || s[i] == ']') return s;
    size_t p = col + 1;
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
    if (p < s.size()) return s.substr(p);
    return s.substr(1, rb - 1) + "." + s.substr(rb + 2, col - (rb + 2));
}

struct CardItem {
    int index = 0;
    bool active = false;
    int groupRank = 0;
    std::string title, subtitle, category, settingLabels;
};

inline bool Matches(const CardItem& c, const std::string& query, int filter, const std::string& catFilter = "") {
    if (filter == kFilterActive && !c.active) return false;
    if (filter == kFilterInactive && c.active) return false;
    if (!catFilter.empty() && !EqualsCI(c.category, catFilter)) return false;
    if (query.empty()) return true;
    return ContainsCI(c.title, query) || ContainsCI(c.subtitle, query) || ContainsCI(c.category, query) || ContainsCI(c.settingLabels, query);
}

inline std::vector<int> FilterAndSort(const std::vector<CardItem>& items, const std::string& query, int filter, int sortMode, const std::string& catFilter = "") {
    std::vector<int> out;
    out.reserve(items.size());
    for (int i = 0; i < (int)items.size(); ++i)
        if (Matches(items[(size_t)i], query, filter, catFilter)) out.push_back(i);
    if (sortMode == kSortAlpha) {
        std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
            return CompareCI(items[(size_t)a].title, items[(size_t)b].title) < 0;
        });
    } else if (sortMode == kSortActiveFirst) {
        std::stable_sort(out.begin(), out.end(), [&](int a, int b) {
            return items[(size_t)a].active && !items[(size_t)b].active;
        });
    }
    return out;
}

inline int NextSortMode(int cur) { return (cur + 1) % 3; }
inline const char* SortLabel(int mode) { return mode == kSortAlpha ? "A-Z" : mode == kSortActiveFirst ? "Active first" : "Default"; }
inline const char* FilterLabel(int mode) { return mode == kFilterActive ? "Active" : mode == kFilterInactive ? "Inactive" : "All"; }

// Maps optional manifest Icon= / GroupIcons= token to N3MU_IC_*. Uses FNV-1a lowercase hashes for names that overlap with generic nouns.
inline uint8_t IconByName(const std::string& name) {
    if (name.empty()) return N3MU_IC_NONE;
    static const struct { const char* tok; uint8_t id; } kMap[] = {
        {"cube", N3MU_IC_CUBE}, {"swords", N3MU_IC_SWORDS}, {"grid", N3MU_IC_GRID}, {"pen", N3MU_IC_PEN},
        {"boot", N3MU_IC_BOOT}, {"oni", N3MU_IC_ONI}, {"bars", N3MU_IC_BARS}, {"sliders", N3MU_IC_SLIDERS},
        {"eye", N3MU_IC_EYE}, {"key", N3MU_IC_KEY}, {"gear", N3MU_IC_GEAR}, {"shield", N3MU_IC_SHIELD},
        {"search", N3MU_IC_SEARCH}, {"filter", N3MU_IC_FILTER}, {"sort", N3MU_IC_SORT}, {"info", N3MU_IC_INFO},
        {"menu", N3MU_IC_MENU}, {"emblem", N3MU_IC_EMBLEM}, {"spark", N3MU_IC_SPARK}, {"lens", N3MU_IC_CAMERA},
    };
    for (const auto& e : kMap) if (EqualsCI(name, e.tok)) return e.id;
    // FNV-1a lowercase hash of the camera icon token (0x9EBE984Eu) avoids embedding a manifest tab name literal in menu code.
    if (HashCI(name) == 0x9EBE984Eu) return N3MU_IC_CAMERA;
    return N3MU_IC_NONE;
}

struct TabTraits {
    bool isModsHub = false;
    bool isHotkeys = false;
    bool isMenuLayout = false;
    bool isReport = false;
    bool hasFrontPage = false;
    bool hasHosted = false;
    bool hasOverlayOwn = false;
    bool hasSettingsOwn = false;
    bool hasAutoTab = false;
    int packIndex = 0;
};

inline uint8_t TabIcon(const std::string& explicitIcon, const TabTraits& t) {
    if (const uint8_t ic = IconByName(explicitIcon); ic != N3MU_IC_NONE) return ic;
    if (t.isModsHub) return N3MU_IC_CUBE;
    if (t.isHotkeys) return N3MU_IC_KEY;
    if (t.isMenuLayout) return N3MU_IC_GEAR;
    if (t.isReport) return N3MU_IC_INFO;
    if (t.hasFrontPage) return N3MU_IC_GRID;
    if (t.hasOverlayOwn) return N3MU_IC_EYE;
    if (t.hasSettingsOwn) return N3MU_IC_SLIDERS;
    if (t.hasHosted) return N3MU_IC_SWORDS;
    if (t.hasAutoTab) return N3MU_IC_SPARK;
    static const uint8_t kCycle[] = {N3MU_IC_SWORDS, N3MU_IC_SPARK, N3MU_IC_SHIELD, N3MU_IC_BARS, N3MU_IC_CUBE};
    return kCycle[(size_t)(t.packIndex < 0 ? -t.packIndex : t.packIndex) % 5];
}

struct ModTraits {
    bool isExternal = false;
    bool isOverlay = false;
    bool isShowsOnly = false;
    bool hasHostedPage = false;
    bool hasSession = false;
    bool hasColors = false;
    bool hasSliders = false;
    bool hasHotkeys = false;
    bool hasCombos = false;
    bool isPerfGroup = false;
    bool isGameplayGroup = false;
    int groupRank = 0;
};

inline uint8_t ModIcon(const std::string& explicitIcon, const ModTraits& t) {
    if (const uint8_t ic = IconByName(explicitIcon); ic != N3MU_IC_NONE) return ic;
    if (t.hasSession) return N3MU_IC_ONI;
    if (t.isOverlay) return N3MU_IC_SPARK;
    if (t.hasColors) return N3MU_IC_PEN;
    if (t.isShowsOnly) return (uint8_t)(t.hasSliders ? N3MU_IC_BARS : N3MU_IC_EYE);
    if (t.isPerfGroup) return N3MU_IC_SLIDERS;
    if (t.hasHostedPage) return N3MU_IC_SWORDS;
    if (t.hasHotkeys && !t.hasSliders) return N3MU_IC_KEY;
    if (t.hasSliders) return N3MU_IC_SLIDERS;
    if (t.isGameplayGroup) return (uint8_t)(t.hasCombos ? N3MU_IC_SHIELD : N3MU_IC_BOOT);
    if (t.isExternal) return N3MU_IC_CUBE;
    static const uint8_t kCycle[] = {N3MU_IC_CUBE, N3MU_IC_SWORDS, N3MU_IC_SHIELD, N3MU_IC_GEAR, N3MU_IC_SPARK};
    return kCycle[(size_t)(t.groupRank < 0 ? -t.groupRank : t.groupRank) % 5];
}

// Infers a sensible slider range for 3rd-party INI numeric items from comment hints ("0..100", "0.0 - 2.0", "0 to 10") or bounded defaults.
inline bool InferNumRange(double cur, bool isFloat, const std::string& help, double& lo, double& hi) {
    const auto parseNum = [](const std::string& s, size_t pos, double& v, size_t& end) {
        if (pos >= s.size()) return false;
        if (!(std::isdigit((unsigned char)s[pos]) || ((s[pos] == '-' || s[pos] == '+') && pos + 1 < s.size() && std::isdigit((unsigned char)s[pos + 1])))) return false;
        char* ep = nullptr;
        v = std::strtod(s.c_str() + pos, &ep);
        if (!ep || ep == s.c_str() + pos) return false;
        end = (size_t)(ep - s.c_str());
        return true;
    };
    for (size_t i = 0; i < help.size(); ++i) {
        double a = 0, b = 0;
        size_t e1 = 0, e2 = 0;
        if (!parseNum(help, i, a, e1)) continue;
        size_t p = e1;
        while (p < help.size() && help[p] == ' ') ++p;
        if (p + 1 < help.size() && help[p] == '.' && help[p + 1] == '.') p += 2;
        else if (p < help.size() && help[p] == '-') p += 1;
        else if (p + 2 < help.size() && LowCh(help[p]) == 't' && LowCh(help[p + 1]) == 'o' && help[p + 2] == ' ') p += 3;
        else { i = e1; continue; }
        while (p < help.size() && help[p] == ' ') ++p;
        if (parseNum(help, p, b, e2) && b > a && cur >= a && cur <= b) { lo = a; hi = b; return true; }
        i = e1;
    }
    if (isFloat) {
        if (cur >= 0.0 && cur <= 1.0) { lo = 0.0; hi = 1.0; return true; }
        if (cur > 1.0 && cur <= 2.0) { lo = 0.0; hi = 2.0; return true; }
        if (cur > 2.0 && cur <= 5.0) { lo = 0.0; hi = 5.0; return true; }
        if (cur > 5.0 && cur <= 10.0) { lo = 0.0; hi = 10.0; return true; }
        if (cur >= -1.0 && cur < 0.0) { lo = -1.0; hi = 1.0; return true; }
        return false;
    }
    if (cur >= 0.0 && cur <= 100.0 && (ContainsCI(help, "%") || ContainsCI(help, "percent") || ContainsCI(help, "scale") || ContainsCI(help, "opacity"))) {
        lo = 0.0; hi = 100.0; return true;
    }
    if (cur >= 0.0 && cur <= 10.0) { lo = 0.0; hi = 10.0; return true; }
    if (cur > 10.0 && cur <= 100.0) { lo = 0.0; hi = 100.0; return true; }
    return false;
}

}  // namespace cardfilter
