// ---- items ----------------------------------------------------------------------------------------------------------
enum Id { kVrr, kHitStop, kW3, kW3Mode, kR1, kL1, kF1, kWk, kLat,
          kXW6, kXB, kXPP, kXFPC, kXAABB, kXM1, kXX1, kXE1, kXM2, kXJ1, kXS1, kXIK, kXTS, kXWS, kXED, kXGF, kXWL,  // order = menu::ExpId
          kXWG, kXTG, kXDS, kXLK, kXCP, kXSPF, kXMQ, kXPT1, kXDL, kXDQ, kXP1E7, kXMA, kXBPO, kXW1B, kXRPA, kXAS, kXPJH, kXTR,
          kXVSMA, kXLPVR, kXSKYR, kXFOGT, kXCLDR, kXRTP, kXPCM,
          kGpu, kGR2a, kGR2b, kGR1,
          kEpPre, kEp0, kEp1, kEp2, kEp3, kEp4, kEp5, kEp6, kEp7, kEp8, kEp9,  // 1.7.59 Extra performance
          kEp10, kEp11,  // #67772 XFOGS / XSSR
          kRd,  // #67225 Render distance
          kPam,  // #151195 Particle amount: hidden, an alias of the Particles (XPRT) level since 2.0.12.
          kSharp,  // #67772 FSR sharpness (XSHARP)
          kFps, kFrameTime, kSpeed, kPos, kScale, kFg, kFgState, kUpscaler, kOffX, kOffY, kPerfNote, kHint, kPage, kAutoCont,
          kWorkerCap, kP12, kFreeze, kL1Wine, kFgWine, kFwp, kFgQueue, kSave, kClose, kVrs, kFrameWarp,
          kPvis,  // ParticleVisibility (QoL & Visuals): effect colour / opacity x pct, count unchanged
          kPsize,  // ParticleSize (QoL & Visuals): GPU particle quad size x pct (shader DLL kernel twins)
          kCount };
int TopTabCount();  // menu/actions.h: all top tabs, hidden ones too (Mod Menu page rows)
#include "catalog.h"
// (2.0.28 layers audit: no Training PracticeStat rows here any more, so no practice/practice_stats.h)
#include "../menu_pages.h"
int ConfigIndex(int id) { return id >= kSettingRow ? OwnAtPlace(id - kSettingRow) : -1; }  // the menu's own setting behind a row id, -1 = none
const setting_ui::Def* ConfigDef(int id) { const int i = ConfigIndex(id); return i < 0 ? nullptr : &kConfigSettings[i]; }
#include "sections.h"  // page sections other mods own, drawn in place (audit #1)
menu_nav::Trail<> g_pages;
ULONGLONG g_rep[4] = {};  // repeats never carry into a different page
bool IsEp(int id) { return id >= kEp0 && id <= kEp11; }  // one Extra performance option each (level row)
const wchar_t* const kExpIniKey[] = {L"W6", L"B", L"PP", L"FPC", L"AABB", L"M1", L"X1", L"E1", L"M2", L"J1", L"S1", L"IK", L"TS", L"WakeStats", L"ED", L"GF", L"WL",
                                             L"WG", L"TG", L"DS", L"LK", L"CP", L"SPF", L"MQ", L"PT1", L"DL",
                                             L"DQ", L"P1E7", L"MA", L"BPO", L"W1B", L"RPA", L"AS", L"PJH", L"TR",
                                             L"VSMA", L"LPVR", L"SKYR", L"FOGT", L"CLDR", L"RTP", L"PCM"};
constexpr int kExpN = (int)(sizeof kExpIniKey / sizeof kExpIniKey[0]);
static_assert(kXPCM - kXW6 + 1 == kExpN, "one ini key each");
struct ItemDef {
    const char* plain;   // plain-language name
    const char* tech;    // technical id, drawn small and dim after the name ("" = none)
    const char* what;    // one line: what it does
    const char* effect;  // one line: picture / behaviour, when it applies, measured effect where known
};
const ItemDef kItems[] = {  // a row with only a tag: a section's (menu/sections.h kPlaces); the tag is what 'menu set <tag>' finds
    {"", "(VRR)", "", ""},
    {"", "(HitStopFix)", "", ""},
    {"", "(W3)", "", ""},
    {"", "(W3 mode)", "", ""},
    {"", "(R1)", "", ""},
    {"", "(L1)", "", ""},
    {"", "(F1)", "", ""},
    {"", "(WK)", "", ""},
    {"", "(max latency)", "", ""},
    {"", "(W6)", "", ""},
    {"", "(B)", "", ""},
    {"", "(PP)", "", ""},
    {"", "(FPC)", "", ""},
    {"", "(AABB)", "", ""},
    {"", "(M1)", "", ""},
    {"", "(X1)", "", ""},
    {"", "(E1)", "", ""},
    {"", "(M2)", "", ""},
    {"", "(J1)", "", ""},
    {"", "(S1)", "", ""},
    {"", "(IK)", "", ""},
    {"", "(TS)", "", ""},
    {"", "(WakeStats)", "", ""},
    {"", "(ED)", "", ""},
    {"", "(GF)", "", ""},
    {"", "(WL)", "", ""},
    {"", "(WG)", "", ""},
    {"", "(TG)", "", ""},
    {"", "(DS)", "", ""},
    {"", "(LK)", "", ""},
    {"", "(CP)", "", ""},
    {"", "(SPF)", "", ""},
    {"", "(MQ)", "", ""},
    {"", "(PT1)", "", ""},
    {"", "(DL)", "", ""},
    {"", "(DQ)", "", ""},
    {"", "(P1E7)", "", ""},
    {"", "(MA)", "", ""},
    {"", "(BPO)", "", ""},
    {"", "(W1B)", "", ""},
    {"", "(RPA)", "", ""},
    {"", "(AS)", "", ""},
    {"", "(PJH)", "", ""},
    {"", "(TR)", "", ""},
    {"", "(VSMA)", "", ""},
    {"", "(LPVR)", "", ""},
    {"", "(SKYR)", "", ""},
    {"", "(FOGT)", "", ""},
    {"", "(CLDR)", "", ""},
    {"", "(RTP)", "", ""},
    {"", "(PCM)", "", ""},
    {"", "(GPU)", "", ""},
    {"", "(R2a)", "", ""},
    {"", "(R2b)", "", ""},
    {"", "(R1 gpu)", "", ""},
    {"", "(XPRE)", "", ""},
    {"", "(XCLD)", "", ""},
    {"", "(XFOG)", "", ""},
    {"", "(XGI)", "", ""},
    {"", "(XSHD)", "", ""},
    {"", "(XSHF)", "", ""},
    {"", "(XLOD)", "", ""},
    {"", "(XTER)", "", ""},
    {"", "(XPRT)", "", ""},
    {"", "(XAO)", "", ""},
    // kEp9: reserved. Camera effects off is CamKi's own row on its Camera Customization page (2.0.28).
    {"(retired)", "", "", ""},
    {"", "(XFOGS)", "", ""},
    {"", "(XSSR)", "", ""},
    {"", "(RenderDistance)", "", ""},
    {"Particle amount", "(ParticleAmount)", "", ""},
    {"", "(XSHARP)", "", ""},
    {"Show FPS counter", "", "Real fps (the game's frames) and, with frame gen, the displayed fps incl. generated frames.", "Overlay only. Applies now."},
    {"Show frame time", "", "Adds the real frame time (ms) to the counter.", "Overlay only. Applies now."},
    {"Show game speed", "", "Adds the game speed: 1.00x = real time, below 1 = the game runs slow.", "Overlay only. Applies now."},
    {"Move FPS counter", "(corner)", "Which screen corner the counter sits in. Top-left starts below the game's own health bars.", "Overlay only. Applies now. Save to ini keeps it."},
    {"FPS counter text size", "", "1.0 = 8x16 px letters (x2 at 4K). Whole numbers look sharpest.", "Overlay only. Applies now."},
    {"", "(FG)", "", ""},
    {"", "", "", ""},
    {"", "", "", ""},
    {"Nudge counter right", "(offset X)", "Moves the counter away from its corner's left/right screen edge (pixels at 1080p).", "Overlay only. Applies now. A resets to 0."},
    {"Nudge counter down", "(offset Y)", "Moves the counter away from its corner's top/bottom edge (pixels at 1080p).", "Overlay only. Applies now. A resets to the corner default."},
    {"Game's own performance display", "", "Nioh 3's built-in fps overlay is compiled out of the retail game: no setting exists to toggle.", "Nothing to switch. The counter above is the mod's own."},
    {"Mod menu reminder (top-right)", "(PauseHint)", "The small 'Mod menu: F10 / Start x3 / Esc x3' note. Always, only while a game menu is open, or off. [Menu] OverlayKey (F11) flips it anytime.", "Overlay only. Applies now. Save to ini keeps it."},
    {"Optimizations page", "", "Page 1 keeps the picture the same. Page 2 can change how the game looks. Boss Matches, Training and Display Overlays are on the first screen. Left/Right or A switches.", "Menu only."},
    {"", "", "", ""},  // kAutoCont: the Skip Load Prompt mod's row and texts (menu/sections.h)
    {"", "(WorkerCap)", "", ""},
    {"", "(P12)", "", ""},
    {"Freeze game while menu is open", "(FreezeGame)", "Stops game time while a mod menu page is open, only in a living boss fight (Boss Match, Training or an open-world boss with a health bar). With no boss alive the game keeps running.", "Picture unchanged. Applies now. Needs Nioh3Training. Overlays keep drawing. Released on close, hide and unload."},
    {"", "(L1)", "", ""},
    {"", "(F1)", "", ""},
    {"", "(FWP)", "", ""},
    {"", "(FgQueue)", "", ""},
    {"Save to ini", "", "Saves mod choices to the settings files.", "Applies at the next launch."},
    {"Close menu", "", "Also: B / Esc / the menu key / the open gesture.", ""},
    {"", "(VRS)", "", ""},
    {"", "(FrameWarp)", "", ""},
    {"", "(ParticleVisibility)", "", ""},
    {"", "(ParticleSize)", "", ""},
};
static_assert(sizeof(kItems) / sizeof(kItems[0]) == kCount, "every menu id needs a kItems row, in enum order");

struct OrderEnt {
    int id;
    const char* section;  // header drawn before this item (nullptr = none)
};
const OrderEnt kOrder[] = {
    {kPage, "Menu"},
    {kFps, "Display & overlay"}, {kFrameTime, nullptr}, {kSpeed, nullptr}, {kPos, nullptr}, {kOffX, nullptr}, {kOffY, nullptr},
    {kScale, nullptr}, {kHint, nullptr}, {kPerfNote, nullptr},
    {kFgState, "Frame generation"}, {kFg, nullptr}, {kUpscaler, nullptr},
    {kAutoCont, "Gameplay"}, {kPvis, nullptr}, {kPsize, nullptr},
    {kVrs, "Extra performance (changes the look)"}, {kEpPre, nullptr}, {kEp0, nullptr}, {kEp1, nullptr}, {kEp2, nullptr}, {kEp3, nullptr},
    {kEp4, nullptr}, {kEp5, nullptr}, {kEp6, nullptr}, {kEp7, nullptr}, {kEp8, nullptr}, {kEp9, nullptr}, {kEp10, nullptr},  /* kEp9: retired XPOST, never visible */
    {kEp11, nullptr}, {kRd, nullptr}, {kPam, nullptr}, {kSharp, nullptr},
    {kVrr, "Performance fixes (safe)"}, {kHitStop, nullptr}, {kW3, nullptr}, {kW3Mode, nullptr}, {kR1, nullptr}, {kL1, nullptr}, {kF1, nullptr}, {kWk, nullptr},
    {kLat, nullptr}, {kFrameWarp, nullptr}, {kFreeze, nullptr}, {kGpu, nullptr},
    {kXW6, "Experimental (CPU, A/B live)"}, {kXGF, nullptr}, {kXIK, nullptr}, {kXED, nullptr}, {kXWL, nullptr}, {kXB, nullptr}, {kXPP, nullptr}, {kXFPC, nullptr}, {kXAABB, nullptr}, {kXM1, nullptr},
    {kXX1, nullptr}, {kXE1, nullptr}, {kXM2, nullptr}, {kXJ1, nullptr}, {kXS1, nullptr}, {kXWG, nullptr}, {kXTG, nullptr},
    {kXDS, nullptr}, {kXLK, nullptr}, {kXCP, nullptr}, {kXSPF, nullptr}, {kXMQ, nullptr}, {kXPT1, nullptr}, {kXDL, nullptr},
    {kXDQ, nullptr}, {kXP1E7, nullptr}, {kXMA, nullptr}, {kXBPO, nullptr}, {kXW1B, nullptr}, {kXRPA, nullptr}, {kXTR, nullptr},
    {kXAS, "Experimental (GPU, A/B live)"}, {kXPJH, nullptr}, {kXVSMA, nullptr}, {kXLPVR, nullptr}, {kXSKYR, nullptr},
    {kXFOGT, nullptr}, {kXCLDR, nullptr}, {kXRTP, "Experimental (CPU scheduling, A/B live)"}, {kXPCM, nullptr},
    {kGR2a, "Experimental (GPU, Proton)"}, {kGR2b, nullptr}, {kGR1, nullptr},
    {kXTS, "Diagnostics / logging"}, {kXWS, nullptr},
    {kWorkerCap, "Next launch (saved to the ini)"}, {kP12, nullptr}, {kL1Wine, nullptr}, {kFgWine, nullptr}, {kFwp, nullptr}, {kFgQueue, nullptr},
    {kSave, "Save & exit"}, {kClose, nullptr},
};
constexpr int kOrderN = (int)(sizeof(kOrder) / sizeof(kOrder[0]));
static_assert(kOrderN == (int)kCount, "every menu item must be in kOrder exactly once");
int OrderPos(int id) {
    for (int i = 0; i < kOrderN; ++i)
        if (kOrder[i].id == id) return i;
    return 0;
}

int g_sel = kPage;  // two-page menu (Layout=0) opens on the page switcher; grouped opens reset this
int g_page = 0;       // 0 = same picture, 1 = may change the look
bool g_dirty = false;

bool Visible(int id) {
    if (secs::PlaceOf(id)) return secs::AtPlace(id) != nullptr;
    switch (id) {
        case kPage: return !g_cfg.layout;  // the two-page switcher is the Layout=0 menu; grouped pages hide it
        case kPam: return false;  // merged into Particles (XPRT); the row stays for remote / ini compatibility
        case kAutoCont: return secs::MapId(kAutoCont, false) >= 0;  // the Skip Load Prompt mod's row; no mod = no row
        default: return true;
    }
}

// status rows: shown, never selected
bool ReadOnly(int id) { const N3SectionRowV3* r = secs::AtPlace(id); return r && !seccalc::Selectable(r->v2); }

// Page 2 is only the rows whose text says the picture can change. Everything else stays on page 1.
bool LookChanging(int id) {
    return id == kVrs || id == kEpPre || IsEp(id) || id == kRd || id == kPam || id == kPvis || id == kPsize || id == kSharp || id == kFg || id == kFgState || id == kUpscaler ||
           id == kXLPVR || id == kXSKYR || id == kXFOGT || id == kXCLDR || id == kGR2b || id == kGR1;
}
const char* FlatPageName() { return g_page ? "2/2 may change the look" : "1/2 same picture"; }

// #34265: these leave Settings and live on the Gameplay / Overlays page (Layout=0). Layout=1 still files them under pDisplay.
// #37433: every non-performance row leaves Settings: frame-gen and upscaler status readouts, the input-to-screen and
// worker-wake diagnostics, and the loading-screen auto-click (#37423). Settings keeps only the performance fixes and their switches.
bool OverlayRow(int id) {
    return id == kFps || id == kFrameTime || id == kSpeed || id == kPos || id == kOffX || id == kOffY || id == kScale ||
           id == kHint || id == kPerfNote || id == kAutoCont || id == kFgState || id == kUpscaler || id == kXTS || id == kXWS;
}

// 2.0.28 (layers audit): EngineFix's menu has no rows of another mod and calls no mod's exports. Boss Ki drain / Hold Ki break are
// Training's own Boss page rows (page.Training), time of day / weather the Weather mod's manifest tab. Player Log is a hidden always-on
// tool (no row, no tab; feat/tool-pages-f-helpers e2eba672b). Their old row ids stay reserved in menu_pages.h.

// #38437 / human #43461: snapshot, then open the report folder and the website.
char g_reportNote[300] = "A: save a snapshot, open its folder, and open the report website.";
void DoReport() {
    if (!reports::Ready()) {
        snprintf(g_reportNote, sizeof(g_reportNote), "%s", reports::kMissing);
        return;
    }
    char path[520] = {};
    const bool ok = reports::Snapshot(path, sizeof(path));
    const bool clip = reports::CopyUrl();
    reports::OpenUrl();
    // Wine's Explorer covers the game. Same rule as the Update row: no folder window under Wine/Proton.
    const bool wine = updatecheck::RunningUnderWine();
    if (!wine) reports::OpenFolder(ok ? path : nullptr);
    if (ok && wine)
        snprintf(g_reportNote, sizeof(g_reportNote), "Saved %s. Opened %s. Folder skipped under Wine/Proton%s", path, reports::Url(), clip ? "." : " (clipboard failed).");
    else if (ok)
        snprintf(g_reportNote, sizeof(g_reportNote), "Saved %s. Opened the folder and %s%s", path, reports::Url(), clip ? "." : " (clipboard failed).");
    else if (wine)
        snprintf(g_reportNote, sizeof(g_reportNote), "Snapshot failed (crash reports off?). Opened %s. Folder skipped under Wine/Proton.", reports::Url());
    else
        snprintf(g_reportNote, sizeof(g_reportNote), "Snapshot failed (crash reports off?). Opened the folder and %s.", reports::Url());
    MLOG("Report row: %s", g_reportNote);
}

// human #45507: 'Reverse Mods' row = 'Restore Vanilla Game.cmd' from inside the game. Renames the loader and the .asi files
// to *.mod-off (saves and ini files stay), so the NEXT start is the normal game. Windows and Wine both allow renaming a
// loaded module; this session keeps the mod until the game closes. Pressing it again while the mod is off puts it back.
#include "../../../shared/n3modlist.h"
namespace reversemods {
const wchar_t* const kLoader = L"dinput8.dll";
// What is renamed: the loader, and the old root .asi of every module of ours (without the loader no module in Mods\ or Performance\
// starts). Putting back also brings a module file back that an earlier version parked. Only .dll and .asi names can come out of this.
inline std::vector<std::wstring> Files(bool off) {
    std::vector<std::wstring> f{kLoader};
    for (const auto& m : kMods) {
        f.push_back(legacy_asi_name(m.rel));
        if (!off) f.push_back(m.rel);
    }
    return f;
}
inline bool Exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
inline std::wstring GameDir() {
    wchar_t exe[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe, n);
    const size_t slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : dir.substr(0, slash + 1);
}
// The mod counts as off when the loader is parked and not present.
inline bool IsOff(const std::wstring& dir) { return !Exists(dir + kLoader) && Exists(dir + kLoader + L".mod-off"); }
// off=true parks every present file, off=false brings every parked file back. Returns files moved, or -1 after undoing a
// partial move (a target already there, or a rename refused), so the folder is never left half on / half off.
inline int Move(const std::wstring& dir, bool off) {
    std::vector<std::wstring> done;
    for (const std::wstring& f : Files(off)) {
        const std::wstring on = dir + f, parked = on + L".mod-off";
        const std::wstring& from = off ? on : parked; const std::wstring& to = off ? parked : on;
        if (!Exists(from)) continue;
        if (Exists(to) || !MoveFileExW(from.c_str(), to.c_str(), 0)) {
            for (size_t i = done.size(); i-- > 0;) {
                const std::wstring a = dir + done[i], b = a + L".mod-off";
                MoveFileExW(off ? b.c_str() : a.c_str(), off ? a.c_str() : b.c_str(), 0);
            }
            return -1;
        }
        done.push_back(f);
    }
    return (int)done.size();
}
}  // namespace reversemods
#include "modtabs.h"  // TASK #197309: needs reversemods::GameDir
#include "hotkeys.h"  // Active Hotkeys tab across built-in and installed mods
static_assert(kModTabHostMax == kModTabMax, "menu_rematch_host.h: one provider host per manifest tab");
// "page.<Mod>" of manifest tab tab (menu_rematch_host.h hosts it as kSlots + tab), or nullptr
const char* ModTabSvcName(int tab) {
    static char names[kModTabMax][64];
    if (tab < 0 || tab >= modtabs::TabCount() || tab >= kModTabMax) return nullptr;
    if (!N3PagesSvcName(modtabs::g_tabs[tab].m.name.c_str(), names[tab], sizeof names[tab])) return nullptr;
    return names[tab];
}
// The manifest tab's own page (its mod's Page Provider), when published and the mod is on: Style Meter > Best scores, Extra
// Weapons > Weapon slots. EngineFix only draws it; the rows come from the mod's DLL.
const N3PageProvider* ModTabProvider(int tab) {
    if (tab < 0 || tab >= modtabs::TabCount() || tab >= kModTabMax) return nullptr;
    if (CoreFlag(modtabs::g_tabs[tab].m.name.c_str()) == 0) return nullptr;
    return ProviderTable(pageroute::kSlots + tab);
}
// Mod off = tab gone, pack off = tab gone. The [Mods] switch Mod Forge writes decides (Core's live flag re-reads it within 500 ms), for
// every manifest mod, ours or not. Mods without a manifest are parked as files when off, so they have no tab to begin with.
// The Mods page still lists every mod, so it can be turned back on there.
bool ModTabOn(int tab) {
    if (tab < 0 || tab >= modtabs::TabCount() || tab >= kModTabMax) return false;
    const modtabs::Tab& t = modtabs::g_tabs[tab];
    return t.autoTab || t.chartTab || t.m.name.empty() || CoreFlag(t.m.name.c_str()) != 0;  // -1 = no Core flag: as before
}
char g_reverseNote[200] = "A twice: mod OFF from the next start. Saves stay.";
uint64_t g_reverseConfirmAt = 0;
std::wstring g_reverseDir;  // tests point this at a temp folder; empty = the game folder
void DoReverseMods(uint64_t now) {
    const std::wstring dir = g_reverseDir.empty() ? reversemods::GameDir() : g_reverseDir;
    const bool off = !reversemods::IsOff(dir);
    if (!g_reverseConfirmAt || now - g_reverseConfirmAt > 5000) {
        g_reverseConfirmAt = now ? now : 1;
        snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", off ? "Press A again: mod OFF from the next start."
                                                                 : "Press A again: mod back ON from the next start.");
        return;
    }
    g_reverseConfirmAt = 0;
    const int moved = reversemods::Move(dir, off);
    if (moved < 0) snprintf(g_reverseNote, sizeof(g_reverseNote), "Rename failed, nothing changed. Use '%s' instead.", off ? "Restore Vanilla Game" : "Put the mod back");
    else if (off) snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", moved ? "Mod is OFF from the next start. A twice here: back ON."
                                                                           : "No mod files found to turn off.");
    else snprintf(g_reverseNote, sizeof(g_reverseNote), "%s", moved ? "Mod is back ON from the next start." : "No parked mod files found.");
    MLOG("Reverse Mods row: %s (%d files)", off ? "off" : "on", moved);
}

int HideHudSettingRow() {  // #44871: Display Overlays row for [Menu] HideGameHud
    for (int i = 0; i < kPlaceN; ++i) if (!strcmp(catplace::kRows[i].key, "HideGameHud")) return kSettingRow + i;
    return -1;
}
bool IsInputDisplayKey(const char* key) { return key && (strncmp(key, "InputDisplay", 12) == 0 || strcmp(key, "PadDebug") == 0); }  // #98294 pad debug lives on Input display
int PadDebugSettingRow() {
    for (int i = 0; i < kPlaceN; ++i) if (!strcmp(catplace::kRows[i].key, "PadDebug")) return kSettingRow + i;
    return -1;
}
// The place of the [Debug] AssetLog row ("Asset loading log", drawn by Diagnostics): also on the Report tab, the only place it shows in Layout 0
int AssetLogSettingRow() {
    for (int i = 0; i < kPlaceN; ++i)
        if (!strcmp(catplace::kRows[i].section, "Debug") && !strcmp(catplace::kRows[i].key, "AssetLog")) return kSettingRow + i;
    return -1;
}
bool IsControllerOnlyKey(const char* key) { return key && (strncmp(key, "ControllerDisplay", 17) == 0 || strcmp(key, "ButtonStyle") == 0); }
// #109970: the loading fixes (catalog rows, next launch) also live on Settings > CPU in layout 0, where catalog pages are not reachable
bool IsLoadFixKey(const char* key) {
    return key && (strcmp(key, "PollFix") == 0 || strcmp(key, "RC") == 0 || strcmp(key, "Inflate") == 0 || strcmp(key, "FileLinger") == 0 || strcmp(key, "LW") == 0 ||
                   strcmp(key, "MLM") == 0 || strcmp(key, "TSQ") == 0 || strcmp(key, "TSM") == 0 || strcmp(key, "UTM") == 0 ||
                   strcmp(key, "WF") == 0 || strcmp(key, "J2") == 0 || strcmp(key, "SFA") == 0 || strcmp(key, "SFB") == 0 ||
                   strcmp(key, "LRL") == 0 || strcmp(key, "OPF") == 0 || strcmp(key, "OBJN") == 0 || strcmp(key, "MeshletCap") == 0 || strcmp(key, "HybridPin") == 0);
}
bool IsGpuOptKey(const char* key) { return key && (strcmp(key, "DXB") == 0 || strcmp(key, "GpuUploadHeap") == 0); }
// #121260: the held attack fix row also lives on Settings > Game in layout 0, where the General catalog page is not reachable
bool IsGameFixKey(const char* section, const char* key) {
    if (!section || !key) return false;
    if (!strcmp(section, "Menu")) return !strcmp(key, "GameMenuRepeat") || !strcmp(key, "GameMenuRepeatSpeed");  // #137071
    return strcmp(section, "General") == 0 && (!strcmp(key, "HoldKeyGap") || !strcmp(key, "AiStepReal") || !strcmp(key, "AiApproachReal") || !strcmp(key, "AiClock120") || !strcmp(key, "FullRate120"));  // #177741 Game toggles; #196781 AiApproachReal; GH #333 AiClock120 (was only on the General catalog page, unreachable in Layout 0)
}
// Settings sub-page of a performance row (layout 0): CPU / GPU / Game / Frame Gen; -1 = not a Settings row
int SetGroup(int id) {
    if (id == kF1 || id == kFgWine || id == kFgQueue || id == kFg || id == kFgState || id == kUpscaler) return pFrameGen;  // #38461: frame-gen rows live only in Settings > Frame Gen
    if (id == kEpPre || id == kPvis || id == kPsize || id == kEp7) return -1;  // particle rows: QoL & Visuals > Particles only  // kPvis: QoL & Visuals only. #43269: preset is the first row of Optimizations, not a row inside GPU
    if (id == kRd || id == kPam || id == kSharp) return pSGpu;  // #67225 / #67772: with the other look rows, not on the camera page
    if (id == kVrr || id == kHitStop || id == kLat || id == kFrameWarp || id == kWorkerCap || id == kP12 || id == kFreeze) return pSGame;
    if (id == kEp9 || OverlayRow(id) || id == kPage || id == kSave || id == kClose || id == kL1Wine || id == kFwp) return (id == kL1Wine || id == kFwp) ? pSCpu : -1;
    const int sp = SettingsPage(id);
    if (id == kGpu || sp == pGpu || sp == pProton || sp == pExtra) return pSGpu;
    if (sp == pCpu || sp == pScheduling || sp == pSafe) return pSCpu;
    return -1;
}

// human #150388 / TASK #150390: Patch notes tab. The player's own report references (Nioh3Reports\reports.log beside the mod) are read
// when the tab opens, so a release that answers one of them says "YOUR report".
std::vector<std::string> g_patchOwn;
constexpr size_t kPatchCols = 54;  // panel is 58 columns; "> " prefix + 2 spare
void LoadPatchOwnRefs() {
    g_patchOwn = patchnotes::ParseOwnRefs(reports::SentLog());  // the Reports tool owns reports.log (#150889)
}
std::vector<patchnotes::Line> PatchLines() {
    if (g_patchRel < 0 || g_patchRel >= patchnotes::kReleaseN) return {};
    std::vector<patchnotes::Line> v = patchnotes::Lines(patchnotes::kReleases[g_patchRel], g_patchOwn, kPatchCols);
    if (v.size() > (size_t)kPatchLineMax) v.resize(kPatchLineMax);
    return v;
}
// human 2026-12-19 "the mods page is the source of the mods being on". A row writes [Mods] (the key Mod Forge writes) and tells Core, which
// flips the mod's live flag at once. Whether that is enough is the mod's own word (LiveToggle=1 in its manifest); every other mod
// starts and stops with the game (modstate_calc.h).
bool LiveModRow(int i) { return modtabs::LiveToggle(i); }
bool ModLoaded(int i) { return modtabs::FactsOf(i).loaded; }
bool LiveNotLoaded(int i) { return LiveModRow(i) && !ModLoaded(i); }  // should be here, waiting for its switch, and is not
void ModsRowToggle(int i, int dir) {
    const modtabs::Toggled t = modtabs::ToggleOn(i, dir);
    CoreModsChanged();
    modtabs::ToggleNote(i, t);
}
// Boss Rematch hosts only its own pages (Boss Matches). 2.0.28 (user): Style Meter and Extra Weapons are never hosted; each mod's
// settings are in its own manifest tab, listed exactly once whatever Training or Boss Rematch do (menu_tabbar_test).
// Page Provider slots (page_route_calc.h): tab row id <-> slot. A slot's tab shows when its owner's provider is published and the
// owner is on. One entry per mod.
int HostedSlot(int id) {
    return id == kRematchRow ? pageroute::kSlotRematch : id == kPracticeRow ? pageroute::kSlotTraining : id == kPlayerRow ? pageroute::kSlotPlayer
         : id == kSoulCoresRow ? pageroute::kSlotSoulCores : id == kBossRushRow ? pageroute::kSlotBossRush
         : id == kFrameMeterTabRow ? pageroute::kSlotFrameMeter : id == kCamKiTabRow ? pageroute::kSlotCamKi
         : id == kColorFiltersTabRow ? pageroute::kSlotColorFilters : id == kCarnageRow ? pageroute::kSlotCarnage
         : id == kOutfitsTabRow ? pageroute::kSlotOutfits : id == kOutfitBodyTabRow ? pageroute::kSlotOutfitBody
         : id == kSavesTabRow ? pageroute::kSlotSaves : -1;
}
int HostedRowOfSlot(int slot) {
    static const int kRows[pageroute::kSlots] = {kRematchRow, kPracticeRow, kPlayerRow, kSoulCoresRow, kBossRushRow, kFrameMeterTabRow, kCamKiTabRow, kColorFiltersTabRow,
                                                  kCarnageRow, kOutfitsTabRow, kOutfitBodyTabRow, kSavesTabRow};
    return slot >= 0 && slot < pageroute::kSlots ? kRows[slot] : -1;
}
bool HostedModLoaded(int id) {
    const int slot = HostedSlot(id);
    if (slot >= 0) return SlotRoute(slot) != pageroute::kNone;
    return false;
}
#include "look/look_rows.h"  // the new menu look: Mods page groups, the look row
int PageRowsBody(int* out, bool selectable) {
    int n = 0;
    // page sections (menu/sections.h): a row another mod owns now shows as that mod's row in the same spot, or not at all
    modtabs::Ensure();  // the names below: read once
    secs::Discover(modtabs::g_names);  // sections of mods this menu has no fixed place for
    secs::RefreshAll();
    auto add = [&](int id) {
        id = secs::MapId(id, selectable);
        if (id >= 0) out[n++] = id;
    };
    if (g_pages.page == pPatchNotes) {
        for (int i = 0; i < patchnotes::kReleaseN; ++i) add(kPatchRelFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pModsList) {  // Unified Mods hub: live Mod Settings sub-menus first, then the switches grouped by category
        if (look::Active()) {
            look::AddModsRows(add);
            add(kBackRow);
            return n;
        }
        for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i) if (ModTabOn(i)) add(kModTabFirst + i);
        for (int i = 0; i < (int)modtabs::g_names.size() && i < kModsOnMax; ++i) add(kModsOnFirst + i);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pModPage) {
        if (g_modTab >= 0 && g_modTab < modtabs::TabCount())
            for (int i = 0; i < (int)modtabs::g_tabs[g_modTab].m.rows.size() && i < kModItemMax; ++i) {
                if (selectable && modtabs::IsAutoHeader(g_modTab, i)) continue;
                add(kModItemFirst + i);
            }
        if (ModTabProvider(g_modTab)) add(kModPageRow);  // the mod's own page (Page Provider): Best scores, Weapon slots
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pMenuLayout) {  // Dedicated 'Mod Menu' tab: live width, dock side, X/Y position, height, scale, icons
        add(kMenuDockRow);
        add(kMenuWidthRow);
        add(kMenuHeightRow);
        add(kMenuPosXRow);
        add(kMenuPosYRow);
        add(kMenuLookRow);
        for (int i = 0; i < kPlaceN; ++i)
            if (!strcmp(catplace::kRows[i].section, "Menu") &&
                (!strcmp(catplace::kRows[i].key, "Scale") || !strcmp(catplace::kRows[i].key, "ButtonStyle")))
                add(kSettingRow + i);
        add(kHint);
        add(kFreeze);
        add(kMenuResetRow);
        {   // Top tabs: order and visibility ([Menu] TabOrder / TabHidden)
            const int tn = TopTabCount();
            for (int i = 0; i < tn && i < kTabOrderRowMax; ++i) add(kTabOrderRowFirst + i);
            add(kTabOrderResetRow);
        }
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pQolGeneral) {  // QoL & Visuals -> QoL sub-tab (mirrors Mod Forge QoL & Visuals features)
        for (int i = 0; i < kPlaceN; ++i)
            if (!strcmp(catplace::kRows[i].section, "Menu") &&
                (!strcmp(catplace::kRows[i].key, "GameMenuRepeat") || !strcmp(catplace::kRows[i].key, "GameMenuRepeatSpeed") ||
                 !strcmp(catplace::kRows[i].key, "HideOverlaysInGameMenus")))
                add(kSettingRow + i);
        if (Visible(kAutoCont)) add(kAutoCont);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pQolParticles) {  // QoL & Visuals -> Particles: every particle setting in one place
        if (Visible(kEp7)) add(kEp7);  // the level a preset chose shows here
        if (Visible(kPvis)) add(kPvis);
        if (Visible(kPsize)) add(kPsize);
        add(kBackRow);
        return n;
    }
    if (g_pages.page == pReportTab) {  // Dedicated 'Report' tab: feedback, telemetry opt-in, updates, vanilla toggle
        add(kReportRow);
        if (AssetLogSettingRow() >= 0) add(AssetLogSettingRow());  // [Debug] AssetLog next to Report: turn on, play to a slow load, Report
        add(kShareDataRow);
        add(kUpdatePageRow);
        add(kReverseModsRow);
        add(kCloseTopRow);
        return n;
    }
    if (g_pages.page == pHotkeys) {  // Dedicated 'Hotkeys' tab: active keybinds grouped by mod
        const int hc = hotkeys::Count();
        for (int i = 0; i < hc && i < kHotkeyRowMax; ++i) add(kHotkeyRowFirst + i);
        if (!hc) add(kHotkeysTabRow);  // empty-state placeholder row so selection always has a valid target
        return n;
    }
    if (g_pages.page == pPatchRelease) {
        const int lines = (int)PatchLines().size();
        for (int i = 0; i < lines; ++i) add(kPatchLineFirst + i);
        add(kBackRow);
        return n;
    }
    if (!g_cfg.layout) {
        // #38437 first screen: Boss Matches, Practice, Display Overlays, Camera settings, Settings, Close.
        const int pg = g_pages.page;
        if (pg == pSettings) {  // #43269: preset first, then the CPU / GPU / Game / Frame Gen groups
            if (Visible(kEpPre)) add(kEpPre);
            for (int p : {pSCpu, pSGpu, pSGame, pFrameGen}) add(kPageRow + p);
            add(kSave);
            add(kBackRow);
            return n;
        }
        if (pg == pSCpu || pg == pSGpu || pg == pSGame || pg == pFrameGen) {
            for (const auto& row : kOrder)
                if (SetGroup(row.id) == pg && Visible(row.id) && (!selectable || !ReadOnly(row.id))) {
                    add(row.id);
                    // #79450 no values page: the switch alone, On = All + 2x2 with characters and skinned models sharp
                }
            if (pg == pSCpu)
                for (int i = 0; i < kPlaceN; ++i)
                    if (!strcmp(catplace::kRows[i].section, "Patches") && IsLoadFixKey(catplace::kRows[i].key)) add(kSettingRow + i);
            if (pg == pSGpu)
                for (int i = 0; i < kPlaceN; ++i)
                    if (!strcmp(catplace::kRows[i].section, "Patches") && IsGpuOptKey(catplace::kRows[i].key)) add(kSettingRow + i);
            if (pg == pSGame)
                for (int i = 0; i < kPlaceN; ++i)
                    if (IsGameFixKey(catplace::kRows[i].section, catplace::kRows[i].key)) add(kSettingRow + i);
            // page sections (menu/sections.h): rows the performance DLLs own, in their fixed place; none while a DLL is off
            if (pg == pSCpu) { secs::AddRows(secs::kSlotStreaming, add, selectable); secs::AddRows(secs::kSlotDiagnostics, add, selectable); }
            if (pg == pSGpu) secs::AddRows(secs::kSlotFpsShaders, add, selectable);
            if (pg == pSGame) { secs::AddRows(secs::kSlotFramePacing, add, selectable); secs::AddRows(secs::kSlotEngineFix, add, selectable); }
            // Boss Ki drain / Hold Ki break: Training's own Boss page; Player Log: a hidden always-on tool, no row (2.0.28)
            add(kBackRow);
            return n;
        }
        if (pg == pDisplay) {
            add(kPageRow + pOvController);
            if (HostedModLoaded(kFrameMeterTabRow)) add(kFrameMeterTabRow);  // Frame Meter: Nioh3FrameMeter's own page, same place
            for (int p : {pOvInput, pOvFps}) add(kPageRow + p);
            // time of day / weather: the Weather mod's own tab (Weather & Sky), never rows here (2.0.28)
            if (HostedModLoaded(kColorFiltersTabRow)) add(kColorFiltersTabRow);  // Color Filter: Nioh3ColorFilters' own page, same place
            if (HideHudSettingRow() >= 0) add(kPageRow + pOvHud);  // one 'Game HUD >' row; the master + per-part rows live on that page
            for (int i = 0; i < kPlaceN; ++i) if (!strcmp(catplace::kRows[i].key, "HideOverlaysInGameMenus")) add(kSettingRow + i);  // human #156704
            if (Visible(kAutoCont)) add(kAutoCont);
            add(kBackRow);
            return n;
        }
        if (pg == pOvHud) {  // master 'Hide game HUD' on top, then the per-element rows (#44877, hudhide::kElems, catalog order)
            if (HideHudSettingRow() >= 0) add(HideHudSettingRow());
            for (int i = 0; i < kPlaceN; ++i)
                if (hudhide::ElemIndex(catplace::kRows[i].key) >= 0) add(kSettingRow + i);
            add(kBackRow);
            return n;
        }
        if (pg == pOvFps) {
            for (const auto& row : kOrder) {
                if (!OverlayRow(row.id) || row.id == kAutoCont || SetGroup(row.id) == pFrameGen || !Visible(row.id)) continue;
                if (selectable && ReadOnly(row.id)) continue;
                add(row.id);
            }
            add(kBackRow);
            return n;
        }
        // pRetiredFrameMeter: the Frame Meter draws its own page now (kFrameMeterTabRow, "page.FrameMeter"); no rows here
        if (pg == pOvController || pg == pOvInput) {
            for (int i = 0; i < kPlaceN; ++i)
                if (pg == pOvInput ? IsInputDisplayKey(catplace::kRows[i].key) : IsControllerOnlyKey(catplace::kRows[i].key)) add(kSettingRow + i);
            add(kBackRow);
            return n;
        }
        // pRetiredCamera: CamKi draws its own Camera Customization page now (kCamKiTabRow, "page.CamKi", audit #6); no rows here
        // Root order matches Mod Forge's categories (one mod = one tab, zero duplicates):
        // 1. Nioh 3 Engine Fix (Optimizations, Display Overlays)
        // 2. QoL & Visuals (Camera Customization, Weather & Sky, ...)
        // 3. HUD & Meters (Style Meter, DPS Meter, ...)
        // 4. Combat & Gameplay (Boss Matches, Training, Player, Soul Cores, Extra Weapons, ...)
        // 5. Installed Mods (community & custom mod tabs)
        // 6. Tools & Menu (Mods, Save files, Mod Menu, Update + Page, Patch notes, Reverse Mods, Close)
        auto addTabsInRank = [&](int rank) {
            for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
                if (modtabs::TabGroupRank(i) == rank && ModTabOn(i)) add(kModTabFirst + i);
        };
        add(kPageRow + pSettings);
        add(kPageRow + pDisplay);
        addTabsInRank(0);
        if (HostedModLoaded(kCamKiTabRow)) add(kCamKiTabRow);  // Camera Customization: CamKi's own page, same place (audit #6)
        addTabsInRank(1);
        addTabsInRank(2);
        for (int id : {kRematchRow, kPracticeRow, kPlayerRow, kSoulCoresRow, kCarnageRow, kBossRushRow})
            if (HostedModLoaded(id)) add(id);
        addTabsInRank(3);
        for (int i = 0; i < modtabs::TabCount() && i < kModTabMax; ++i)
            if (modtabs::TabGroupRank(i) >= 4 && ModTabOn(i)) add(kModTabFirst + i);
        add(kClose);
        return n;
    }
    const int page = g_pages.page;
    if (page == pRoot) {
        add(kPageRow + pSettings);  // user #13223: Settings / Boss Rematch / Practice (+ Close)
        for (int id : {kRematchRow, kPracticeRow, kPlayerRow})
            if (HostedModLoaded(id)) add(id);
    }
    else if (page == pSettings) {
        for (int p : {pDisplay, pFrameGen, pGameplay, pSafe, pExtra, pExperimental, pDiagnostics, pBoot, pAll, pConfig}) {
            bool visible = p == pExperimental || p == pAll || p == pConfig;
            for (const auto& row : kOrder) visible |= PageContains(p, row.id) && Visible(row.id);
            if (visible) add(kPageRow + p);
        }
    } else if (page == pExperimental) {
        for (int p : {pCpu, pGpu, pScheduling, pProton}) {
            bool visible = false;
            for (const auto& row : kOrder) visible |= PageContains(p, row.id) && Visible(row.id);
            if (visible) add(kPageRow + p);
        }
    }
    if (page == pConfig) {
        for (int group = 0; group < catplace::kGroupN; ++group) add(kPageRow + pCfgFirst + group);
    } else if (page >= pCfgFirst && page < pCount) {
        for (int i = 0; i < kPlaceN; ++i)
            if (catplace::kRows[i].group == page - pCfgFirst) add(kSettingRow + i);
        add(kSave);
    }
    for (const auto& row : kOrder)
        if (PageContains(page, row.id) && Visible(row.id) && (!selectable || !ReadOnly(row.id))) {
            add(row.id);
            // #79450 the shading values page is no longer listed; its code stays for ini-tuned dev runs
        }
    if (page == pDisplay && HostedModLoaded(kColorFiltersTabRow)) add(kColorFiltersTabRow);  // audit #7: Nioh3ColorFilters' own page
    // All settings deliberately has exactly the original traversal order, so
    // keyed test sequences can enter it without acquiring an extra Back row.
    if (page != pRoot && page != pAll) add(kBackRow);
    return n;
}

// #38077/#38437: every page starts with 'Mod menu' (top-level page), 'Close' (close the menu) and 'Report', then its own rows.
bool ResettableRow(int id);
void ResetCurrentPage();
int PageRows(int* out, bool selectable) {
    int top = 0;
    if (g_cfg.layout || g_pages.page == pRoot) {
        out[0] = kModMenuRow;
        out[1] = kCloseTopRow;
        out[2] = kReportRow;  // #38437
        top = 3;
        if (g_pages.page == pRoot) out[top++] = kShareDataRow;
    }
    int n = top + PageRowsBody(out + top, selectable);
    // On flat top-level tabs (!g_cfg.layout, depth <= 1), drop the redundant trailing Back row (B/Esc closes directly; LB/RB switches tabs).
    if (!g_cfg.layout && g_pages.page != pRoot && g_pages.depth <= 1 && n > top && out[n - 1] == kBackRow) --n;
    bool reset = false, ownReset = false;
    for (int i = top; i < n; ++i) {
        reset |= ResettableRow(out[i]);
        ownReset |= out[i] == kMenuResetRow;
    }
    if (g_pages.page != pRoot && g_pages.page != pReportTab && reset && !ownReset) {
        const bool back = n > top && (out[n - 1] == kBackRow || out[n - 1] == kClose);
        if (back) out[n] = out[n - 1];
        out[back ? n - 1 : n] = kResetPageRow; ++n;
    }
    if (g_pages.page == pRoot) {  // Tools & Menu group at the end of the LB/RB tab strip
        out[n] = out[n-1]; out[n-1] = kModsTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kMenuLayoutTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kReportTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kHotkeysTabRow; ++n;
        out[n] = out[n-1]; out[n-1] = kPatchNotesRow; ++n;
    }
    return n;
}
int FirstOwnRow(const int* rows, int n) {  // never lands on 'Share data' on legacy root
    if (n > 3 && rows[0] == kModMenuRow) {
        const int i = rows[3] == kShareDataRow ? 4 : 3;
        return n > i ? rows[i] : rows[0];
    }
    return n > 0 ? rows[0] : kBackRow;
}
int TopLevelSel() { return kPageRow + pSettings; }

void EnterPage(int page) {
    if (!g_pages.Enter(page, g_sel)) return;
    inputlog::NoteMenu("page", PageName(page), "", "", "");
    int rows[kMenuRowCap];
    const int n = PageRows(rows, true);
    g_sel = page == pAll ? kClose : FirstOwnRow(rows, n);
    for (auto& repeat : g_rep) repeat = 0;
}

bool Available(int id) {
    if (secs::PlaceOf(id)) { const N3SectionRowV3* r = secs::AtPlace(id); return r && !(r->v2.flags & N3SEC_ROW_DIM); }
    switch (id) {
        case kAutoCont: return false;  // only a place: the Skip Load Prompt mod's row stands there (menu/sections.h)
        case kEp9: return false;
        default: return true;
    }
}

constexpr uint32_t cWhite = 0xFFDEE9EF, cGray = 0xFF98A3AA, cDim = 0xFF7A848A, cGreen = 0xFFB0D98A, cYellow = 0xFF67B5E5,
                   cOrange = 0xFF9491F2, cCyan = 0xFFB8C4CE, cGold = 0xFF53A5D4;

const char* NaText(int id) {
    if (secs::PlaceOf(id)) { const N3SectionRowV3* r = secs::AtPlace(id); return !r ? "not loaded" : r->v2.what[0] ? r->v2.what : r->v2.value; }  // unusable: its help says why
    if (id == kEp9) return "extra-performance hook was not found - see the log";
    if (!g_host.knownBuild) return "not found on this game version - see the log";
    return "hook was not found - see the log";
}

void Value(int id, char* buf, size_t n, uint32_t& color) {
    buf[0] = 0;
    color = cWhite;
    const N3SectionRow* r = secs::RowOf(id);
    if (const N3SectionRowV3* at = secs::AtPlace(id)) r = &at->v2;
    if (r) {  // a page section's row: the owner's text (menu/sections.h)
        snprintf(buf, n, "%s", r->value);
        color = r->value_color ? 0xFF000000u | r->value_color : cGray;  // COLORREF + alpha
        return;
    }
    if (!Available(id)) {
        snprintf(buf, n, "%s", NaText(id));
        color = cDim;
        return;
    }
    osd::OverlaySettings& o = osd::Overlay();
    auto onoff = [&](bool v) {
        snprintf(buf, n, "%s", v ? "ON" : "OFF");
        color = v ? cGreen : cGray;
    };
    switch (id) {
        case kFps: onoff(o.fpsCounter != 0); break;
        case kHint:
            snprintf(buf, n, "%s", g_cfg.pauseHint == 2 ? "Always" : g_cfg.pauseHint ? "In game menus" : "OFF");
            color = g_cfg.pauseHint ? cGreen : cGray;
            break;
        case kPage:
            snprintf(buf, n, "%s", FlatPageName());
            color = g_page ? cYellow : cGreen;
            break;
        case kFrameTime: onoff(o.frameTime != 0); break;
        case kSpeed: onoff(o.speed != 0); break;
        case kPos: snprintf(buf, n, "%s", osd::PositionName(o.pos)); break;
        case kScale: snprintf(buf, n, "%.1f", o.scale); break;
        case kOffX: snprintf(buf, n, "%d px", osd::OffsetX()); break;
        case kOffY: snprintf(buf, n, "%d px%s", osd::OffsetY(), o.offUser ? "" : " (default)"); break;
        case kPerfNote: snprintf(buf, n, "not in this game build"); color = cDim; break;
        case kFreeze: onoff(g_cfg.freezeGame != 0); break;
        default: break;
    }
}
