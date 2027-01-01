// optimize_rows.h - what stands on the Optimize page, on its Advanced page and on QoL Settings, in which order and under which heading.
// Included by items.h. Places only: a row whose owner is off or not there is left out (menu/sections.h MapId).
//
// Optimize: the few choices most players need. Advanced: everything else, proven settings first. Whatever has no measured gain, changes
// how the game plays or was never tried enough stands under kExperimental, is off by default, and one row switches all of it off
// (Frame Warp is the one exception: it stands on top, marked Beta). A setting stands on one page only (tests/menu_harness.cpp).
#pragma once

namespace optpage {
struct Place {
    const char* group;  // heading above it, nullptr = that of the place before
    int id;             // a row id, -1 = the setting below
    const char* section;
    const char* key;
    const char* off = "0";  // under kExperimental: the value that means off (also what the mod ships)
};
inline constexpr const char* kExperimental = "Experimental: Frame Rate & Timing";
inline bool IsExperimental(const char* g) { return g && !strncmp(g, "Experimental", 12); }

inline const Place kTop[] = {
    {"", kFg}, {nullptr, kFgMulti}, {nullptr, kFrameWarp}, {nullptr, kVrs}, {nullptr, kUpscaler}, {nullptr, kVsync}, {nullptr, kFpsCap},
    {nullptr, kFpsNow}, {nullptr, kLighter}, {nullptr, kVrr},
};
inline const Place kAdvanced[] = {
    {"Visuals & Effects (Changes Look)", kEpPre}, {nullptr, kEp2}, {nullptr, kEp1}, {nullptr, kEp8}, {nullptr, kEp0}, {nullptr, kSharp},
    {"Frame Generation", kFgState}, {nullptr, kF1}, {nullptr, kFgWine}, {nullptr, kFgQueue},
    {"Frame Rate, Timing & Input", kHitStop}, {nullptr, kLat}, {nullptr, kXIK}, {nullptr, -1, "General", "HoldKeyGap"}, {nullptr, -1, "General", "AiApproachReal"},
    {"CPU: Idle & Wait Efficiency", kXW6}, {nullptr, kXGF}, {nullptr, kR1}, {nullptr, kL1}, {nullptr, kL1Wine}, {nullptr, kW3}, {nullptr, kW3Mode},
    {nullptr, kXDS}, {nullptr, kXDQ}, {nullptr, kXS1}, {nullptr, kWk}, {nullptr, kXWG}, {nullptr, kXED}, {nullptr, kXX1},
    {"CPU: Faster Frame Processing", kXB}, {nullptr, kXPP}, {nullptr, kXFPC}, {nullptr, kXPCM}, {nullptr, kXAABB}, {nullptr, kXBPO}, {nullptr, kXMQ},
    {nullptr, kXDL}, {nullptr, kXCP}, {nullptr, kXSPF}, {nullptr, kXP1E7}, {nullptr, kXPT1}, {nullptr, kXW1B}, {nullptr, kXRPA}, {nullptr, kXM2},
    {nullptr, kXJ1}, {nullptr, kXLK}, {nullptr, kXMA}, {nullptr, -1, "Patches", "WF"}, {nullptr, -1, "Patches", "J2"}, {nullptr, -1, "Patches", "LRL"},
    {nullptr, -1, "Patches", "SFA"}, {nullptr, -1, "Patches", "SFB"}, {nullptr, -1, "Patches", "OPF"}, {nullptr, -1, "Patches", "VST"},
    {nullptr, -1, "Patches", "MPT"}, {nullptr, -1, "Patches", "PGR"}, {nullptr, -1, "Patches", "CLS"}, {nullptr, -1, "Patches", "UQ"},
    {nullptr, -1, "Patches", "HybridPin"},
    {"GPU: Performance (Same Visuals)", kXAS}, {nullptr, kXPJH}, {nullptr, -1, "Patches", "GCV"}, {nullptr, -1, "Patches", "DXB"},
    {nullptr, -1, "Patches", "GpuUploadHeap"},
    {"File & Asset Loading", -1, "Patches", "PollFix"}, {nullptr, -1, "Patches", "RC"}, {nullptr, -1, "Patches", "Inflate"}, {nullptr, -1, "Patches", "LW"},
    {nullptr, -1, "Patches", "MLM"}, {nullptr, -1, "Patches", "TSQ"}, {nullptr, -1, "Patches", "TSM"}, {nullptr, -1, "Patches", "UTM"},
    {"Stability & Crash Fixes", kXWL}, {nullptr, -1, "Patches", "OBJN"},
    {kExperimental, kExpNote}, {nullptr, kExpOff},
    {nullptr, -1, "VRR", "MaxFps", "120"}, {nullptr, -1, "General", "AiStepReal"}, {nullptr, -1, "General", "AiClock120"},
    {nullptr, -1, "General", "FullRate120"}, {nullptr, kXTG},
    {"Experimental: CPU & Loading", kWorkerCap}, {nullptr, kP12}, {nullptr, -1, "Patches", "MeshletCap"}, {nullptr, kXM1}, {nullptr, kXE1}, {nullptr, kXRTP}, {nullptr, kXTR},
    {nullptr, -1, "Patches", "OpenFileLimit"}, {nullptr, -1, "Patches", "FileLinger"},
    {"Experimental: Houses & Props Appear Late", -1, "Patches", "PropPlaces"}, {nullptr, -1, "Patches", "TileGroup"}, {nullptr, -1, "Patches", "NearFirst"},
    {"Experimental: Visuals & Lighting", kRd, nullptr, nullptr, "100"}, {nullptr, kEp5}, {nullptr, kEp6}, {nullptr, kEp3}, {nullptr, kEp4}, {nullptr, kEp10}, {nullptr, kEp11},
    {nullptr, -1, "Patches", "ESM1"}, {nullptr, kXLPVR}, {nullptr, kXSKYR}, {nullptr, kXFOGT}, {nullptr, kXCLDR}, {nullptr, kXVSMA},
    {"Experimental: GPU & Drivers", -1, "Patches", "CBS"}, {nullptr, kGpu}, {nullptr, kGR2a}, {nullptr, kGR2b}, {nullptr, kGR1},
    {nullptr, -1, "Patches", "GIMerge"}, {nullptr, -1, "GpuOpt", "CbvMirror"},
};
inline const Place kQol[] = {
    {"Game menus", -1, "Menu", "GameMenuRepeat"}, {nullptr, -1, "Menu", "GameMenuRepeatSpeed"},
    {"Faster loading", kAutoCont}, {nullptr, -1, "General", "SkipStartLogos"}, {nullptr, -1, "Patches", "ShortLoadEnd"}, {nullptr, -1, "General", "ShortDeath"},
};

// Dynamic Section.Key place ids (kOptPlaceFirst + idx): menu's own settings map directly to kSettingRow + ownIdx;
// any other Section.Key gets a stable synthetic host id so secs::MapId / secs::HostId / GroupOf work without menu_places_gen.h.
inline int PlaceSlot(const char* section, const char* key) {
    if (!section || !key) return -1;
    int idx = 0;
    auto scan = [&](const Place* arr, int n) -> int {
        for (int i = 0; i < n; ++i) {
            if (arr[i].id >= 0 || !arr[i].section || !arr[i].key) continue;
            if (OwnConfigIndex(arr[i].section, arr[i].key) >= 0) continue;
            if (!strcmp(arr[i].section, section) && !strcmp(arr[i].key, key)) return idx;
            ++idx;
        }
        return -1;
    };
    if (int r = scan(kTop, (int)(sizeof kTop / sizeof kTop[0])); r >= 0) return r;
    if (int r = scan(kAdvanced, (int)(sizeof kAdvanced / sizeof kAdvanced[0])); r >= 0) return r;
    return scan(kQol, (int)(sizeof kQol / sizeof kQol[0]));
}
// The row id of a place (before MapId), -1 = the menu has no such setting.
inline int IdOf(const Place& p) {
    if (p.id >= 0) return p.id;
    if (const int own = OwnConfigIndex(p.section, p.key); own >= 0) return kSettingRow + own;
    const int slot = PlaceSlot(p.section, p.key);
    return slot >= 0 && slot < kOptPlaceMax ? kOptPlaceFirst + slot : -1;
}
inline bool AnchorOfId(int id, const char*& section, const char*& key) {
    const int want = id - kOptPlaceFirst;
    if (want < 0 || want >= kOptPlaceMax) return false;
    int idx = 0;
    auto scan = [&](const Place* arr, int n) -> bool {
        for (int i = 0; i < n; ++i) {
            if (arr[i].id >= 0 || !arr[i].section || !arr[i].key) continue;
            if (OwnConfigIndex(arr[i].section, arr[i].key) >= 0) continue;
            if (idx++ == want) { section = arr[i].section; key = arr[i].key; return true; }
        }
        return false;
    };
    return scan(kTop, (int)(sizeof kTop / sizeof kTop[0]))
        || scan(kAdvanced, (int)(sizeof kAdvanced / sizeof kAdvanced[0]))
        || scan(kQol, (int)(sizeof kQol / sizeof kQol[0]));
}
inline bool HasAnchor(const char* anchor) {
    const char* dot = anchor ? strchr(anchor, '.') : nullptr;
    if (!dot || dot == anchor || !dot[1]) return false;
    const std::string sec(anchor, (size_t)(dot - anchor));
    return PlaceSlot(sec.c_str(), dot + 1) >= 0;
}
struct List { const Place* p = nullptr; int n = 0; };
inline List Of(int page) {
    if (g_cfg.layout) return {};
    if (page == pSettings) return {kTop, (int)(sizeof kTop / sizeof kTop[0])};
    if (page == pAdvanced) return {kAdvanced, (int)(sizeof kAdvanced / sizeof kAdvanced[0])};
    if (page == pQolGeneral) return {kQol, (int)(sizeof kQol / sizeof kQol[0])};
    return {};
}
template <class Add>
inline void AddRows(int page, Add&& add) {
    const List l = Of(page);
    for (int i = 0; i < l.n; ++i) add(IdOf(l.p[i]));
}
// The heading over a row of that page (its id before MapId), "" = none, nullptr = the row is not in the page's list.
inline const char* GroupOf(int page, int id) {
    const List l = Of(page);
    const char* g = "";
    for (int i = 0; i < l.n; ++i) {
        if (l.p[i].group) g = l.p[i].group;
        if (IdOf(l.p[i]) == id) return g;
    }
    return nullptr;
}
// The experimental rows that are on now: out(row id as shown).
template <class Out>
inline void ExperimentsOn(Out&& out) {
    const char* g = "";
    for (const Place& p : kAdvanced) {
        if (p.group) g = p.group;
        if (!IsExperimental(g) || p.id == kExpNote || p.id == kExpOff) continue;
        const int id = secs::MapId(IdOf(p), false);
        const N3SectionRowV3* r = secs::DataOf(id);
        if (r && !(r->v2.flags & N3SEC_ROW_DISABLED) && r->raw[0] && strcmp(r->raw, p.off)) out(id);
    }
}
inline int ExperimentN() {
    int n = 0;
    ExperimentsOn([&](int) { ++n; });
    return n;
}
inline void ExperimentsOff() {
    std::vector<int> on;
    ExperimentsOn([&](int id) { on.push_back(id); });
    int done = 0;
    for (int id : on) done += secs::Reset(id);
    if (!on.empty()) MLOG("Experimental settings: %d of %d switched off", done, (int)on.size());
}
}  // namespace optpage
namespace secs {
inline bool OptPlaceAnchor(int id, const char*& sec, const char*& key) { return optpage::AnchorOfId(id, sec, key); }
inline bool HasOptAnchor(const char* anchor) { return optpage::HasAnchor(anchor); }
}  // namespace secs
