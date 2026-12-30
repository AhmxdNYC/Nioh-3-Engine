// Included after menu.cpp's stable Id enum. Presentation only: existing row IDs,
// kOrder, ini keys and Remote() continue to describe exactly the same settings.
#pragma once
#include "../../menu_navigation.h"
#include "../../overlay/patchnotes_gen.h"
#include "../../shared/n3manifest.h"  // manifest tabs
#include "menu/page_data_calc.h"
#include "menu/page_route_calc.h"  // the pages of the mods: their slots
#include "menu/sections_calc.h"  // page sections: row id span (audit #1)

constexpr int kCfgGroupMax = pagedata::kCfgGroupMax;  // max ini section pages under pConfig (from manifest ConfigGroups=)
enum MenuPage { pRoot, pSettings, pDisplay, pFrameGen, pGameplay, pSafe, pExtra,
                pExperimental, pCpu, pGpu, pScheduling, pProton, pDiagnostics, pBoot, pAll,
                pConfig, pOvController, pRetiredFrameMeter, pOvInput, pOvFps, pRetiredCamera, pAdvanced, pRetiredGpu, pRetiredGame, pOvHud, pOvLook,
                pCfgFirst, pCount = pCfgFirst + kCfgGroupMax };
constexpr int kPageRow = kCount;
constexpr int kBackRow = kPageRow + pCount;
constexpr int kSettingRow = kBackRow + 1;
constexpr int kRetiredRows1 = kSettingRow + kPlaceN;  // + 0 .. + 1: the pages mods draw had one row id each here; they are kHostedFirst + slot now
// Ids reserved by EngineFix's old Frame Meter rows (batch B: the Frame Meter draws page.FrameMeter itself). Unused; kept so no
// later id moves: kRetiredRows1 + 2 .. + 5 (+ 4 / + 5: the old Mod menu and Close rows), kReportRow + 1 .. + 18, kUpdatePageRow + 1 .. + 2, kPatchLineFirst + kPatchLineMax + 0 .. + 2.
constexpr int kRetiredFmLast = kRetiredRows1 + 3;  // last reserved id of the first block
constexpr int kReportRow = kRetiredFmLast + 3;  // #38437: always-visible top row: state snapshot + report website
constexpr int kCamRowFirst = kReportRow + 1 + 18;  // retired (2.0.28 audit #6: CamKi draws its own Camera page); ids kept so nothing moves
constexpr int kCamRowN = 5;
constexpr int kCamRight = 0, kCamUp = 1, kCamDistance = 2, kCamLens = 3, kCamReset = 4;
constexpr int kUpdatePageRow = kCamRowFirst + kCamRowN + 2;  // + 0 .. + 1 reserved (old time of day / weather rows: the Weather mod's tab)
// Pages -2 / -3 and the 73 row ids after the update page are reserved: they were Engine Fix's Save files page (the Saves mod has its own).
constexpr int kReverseModsRow = kUpdatePageRow + 76;  // first page, after 'Update + Page'
constexpr int kRetiredRow2 = kReverseModsRow + 12;  // + 1..11 reserved (the VRS values page, no longer reachable since #79450; its page id -4 too)
constexpr int kResetPageRow = kRetiredRow2 + 1;
constexpr int kShareDataRow = kResetPageRow + 2;  // + 1 reserved (old Player log row: Player Log is a hidden always-on tool now)  // 1.8.41: first page, top: opt-in for crash upload + Report sends ([Report] ShareData)
// first page 'Patch notes' (a tab) -> one row per release -> that release's short bullets, player
// reports it answers highlighted. Data: patchnotes_gen.h (tools/gen_patch_notes.py from the GitHub release notes).
constexpr int pPatchNotes = -5;    // private subpage, keeps all existing page/row IDs stable
constexpr int pPatchRelease = -6;  // one release's lines
constexpr int kPatchNotesRow = kShareDataRow + 1;
constexpr int kPatchRelFirst = kPatchNotesRow + 1;
constexpr int kPatchRelMax = 15;
constexpr int kPatchLineFirst = kPatchRelFirst + kPatchRelMax;
constexpr int kPatchLineMax = 60;
constexpr int kLockOnCamRow = kPatchLineFirst + kPatchLineMax + 5;  // + 0 .. + 4 reserved (old frame meter rows; Boss Ki drain / Hold Ki break: Training's page)  // retired camera row ids (audit #6)
constexpr int kCamYawRow = kLockOnCamRow + 1;      // #178512 Camera settings. Degrees. 0 = today's camera.
constexpr int kCamPitchRow = kCamYawRow + 1;       // #178512 Camera settings. Degrees. 0 = today's camera.
constexpr int kLookRowFirst = kCamPitchRow + 1;  // retired (audit #7: Nioh3ColorFilters draws the [Look] rows); ids kept so nothing moves
constexpr int kLookRowN = 6;  // adds Sharpen
constexpr int kLookFilter = 0, kLookSat = 1, kLookCon = 2, kLookBri = 3, kLookWarm = 4, kLookSharp = 5;
constexpr int kCamMarginRow = kLookRowFirst + kLookRowN;  // Camera settings: CamFloorMargin, 15 = default
// 'Mods' tab (one on/off row per mod, [Mods] in Nioh3Engine.ini) and one tab per
// Mods/<Folder>/manifest.ini with rows. Append-only ids; the pages are private (negative) like Patch notes.
constexpr int kModsTabRow = kCamMarginRow + 1;
constexpr int kModsOnMax = 40;
constexpr int kModsOnFirst = kModsTabRow + 1;
constexpr int kModTabMax = 48;
constexpr int kModTabFirst = kModsOnFirst + kModsOnMax;
constexpr int kModItemFirst = kModTabFirst + kModTabMax;
constexpr int kModItemMax = 160;  // automatic tabs show up to n3ac::kMaxItems rows of another mod's file
static_assert(kModItemMax >= (int)n3m::kMaxShownRows, "manifest rows must fit");
constexpr int pModsList = -7;
constexpr int pModPage = -8;
constexpr int pMenuLayout = -9;  // Dedicated 'Mod Menu' tab: width (tabs shown), dock side, X/Y position, height, scale, icons
constexpr int pReportTab = -10;  // Dedicated 'Report' tab: Report a problem, Share data, Update + Page, Reverse Mods, Close
constexpr int pQolGeneral = -11; // QoL & Visuals -> QoL sub-tab (menu repeat, skip load tips, auto-hide overlays, particle reducer)
constexpr int pHotkeys = -12;    // Dedicated 'Hotkeys' tab: lists all active hotkeys and which mod owns each
constexpr int pRetiredOutfits = -13;  // Engine Fix's own Outfits page until 2.0.27 (now Nioh3Outfits, "page.Outfits"); the number stays reserved
constexpr int pQolParticles = -14;  // QoL & Visuals -> Particles sub-tab: Amount (XPRT), Visibility, Size in one place
constexpr int pModeHome = -18;  // a heading's front page (menu.Front; -15 .. -17 are retired pages)
constexpr int kMenuLayoutTabRow = kModItemFirst + kModItemMax;
constexpr int kMenuDockRow = kMenuLayoutTabRow + 1;
constexpr int kMenuWidthRow = kMenuDockRow + 1;
constexpr int kMenuHeightRow = kMenuWidthRow + 1;
constexpr int kMenuPosXRow = kMenuHeightRow + 1;
constexpr int kMenuPosYRow = kMenuPosXRow + 1;
constexpr int kMenuResetRow = kMenuPosYRow + 1;
constexpr int kRetiredRows3 = kMenuResetRow + 1;  // + 0 .. + 2
constexpr int kReportTabRow = kRetiredRows3 + 3;
constexpr int kQolTabRow = kReportTabRow + 1;
constexpr int kHotkeysTabRow = kQolTabRow + 1;
constexpr int kHotkeyRowFirst = kHotkeysTabRow + 1;
constexpr int kHotkeyRowMax = 96;
constexpr int kRetiredRows4 = kHotkeyRowFirst + kHotkeyRowMax;  // + 0 .. + 25
constexpr int kPtclTabRow = kRetiredRows4 + 26;  // QoL & Visuals -> Particles sub-tab
constexpr int kTabOrderRowFirst = kPtclTabRow + 1;            // Menu -> Mod Menu: one row per top tab (move / hide)
constexpr int kTabOrderRowMax = 48;                            // == kMaxPacks (static_assert in menu/actions.h)
constexpr int kTabOrderResetRow = kTabOrderRowFirst + kTabOrderRowMax;  // "Reset tab order"
constexpr int kRetiredOutfitPieceRows = 7 + 5 + 6 * 24;           // Outfits sections and pieces until 2.0.27: ids stay reserved
// Append-only ids. Behind the tab order rows: rows and pages (-15 / -16) mods draw themselves now; the ids stay reserved.
constexpr int kRetiredRows5 = kTabOrderResetRow + 1 + kRetiredOutfitPieceRows;  // + 0 .. + 129
// a manifest tab's own page from its mod's Page Provider ("page.<Mod>"): '<provider title>   A: open' after the manifest rows
constexpr int kModPageRow = kRetiredRows5 + 130;
constexpr int kRetiredRows6 = kModPageRow + 1;  // + 0 .. + 2
// Page sections (menu/sections.h, shared/abi/sections_abi.h; audit #1): rows other mods own, drawn in place on EngineFix's pages.
constexpr int kSectionRowFirst = kRetiredRows6 + 3;
constexpr int kRetiredRows7 = kSectionRowFirst + seccalc::kIdSpan;  // + 0 .. + 44
// The new menu look (menu/look/look_rows.h): the Menu page row that picks it, and the Mods page groups. Append-only ids.
constexpr int kMenuLookRow = kRetiredRows7 + 45;
constexpr int kModsGroupFirst = kMenuLookRow + 1;
constexpr int kModsGroupMax = 24;
constexpr int kRetiredRow8 = kModsGroupFirst + kModsGroupMax;
// A heading's front page (menu/mode_home.h): pick a page, and each mod's switch (its rows: kModeFirst below). Append-only ids.
constexpr int kModeHomeRow = kRetiredRow8 + 1;
constexpr int kRetiredModeIds = 1 + 2 * 6;  // the front pages were two tabs, Bosses and Training, with 6 rows and 6 switches: ids stay reserved
// Mods page: the switch for all mods of one card (n3manifest.h Card=), id = its first mod's place in the list.
constexpr int kModsCardFirst = kModeHomeRow + 1 + kRetiredModeIds;
constexpr int kRetiredRows9 = kModsCardFirst + kModsOnMax;  // + 0 .. + 1
constexpr int kResetModRow = kRetiredRows9 + 2;  // "Reset this mod" on a manifest page, "Reset all mods" on the Mod Menu page (shared/reset_svc.h)
constexpr int kResetAllRow = kResetModRow + 1;
constexpr int kModeIds = 16;  // the most pages a front page lists
constexpr int kFoldMax = 8;   // and the most parts that fold (Fold=)
constexpr int kModeFirst = kResetAllRow + 1;
constexpr int kModeSwitchFirst = kModeFirst + kModeIds;
constexpr int kModeFoldRow = kModeSwitchFirst + kModeIds;  // + part
constexpr int kHostedFirst = kModeFoldRow + kFoldMax;  // + slot: a page a mod draws (page_route_calc.h), as its manifest says (n3manifest.h Type=page)
constexpr int kOptPlaceMax = 64;                       // curated Section.Key slots on Optimize / Advanced / QoL (optimize_rows.h)
constexpr int kOptPlaceFirst = kHostedFirst + pageroute::kSlots;
constexpr int kAssetLogRow = kOptPlaceFirst + kOptPlaceMax;  // [Debug] AssetLog slot on Report tab (provided dynamically by whoever publishes Debug.AssetLog)
constexpr int kModsGroupToggleFirst = kAssetLogRow + 1;    // reserved span for Mods section toggles
constexpr int kModsAllRow = kModsGroupToggleFirst + kModsGroupMax;  // Mods page: master "All mods" switch at the top
constexpr int ResetRowOf(int id) { return id == kResetPageRow ? N3RESET_PAGE : id == kResetModRow ? N3RESET_MOD : id == kResetAllRow ? N3RESET_ALL : -1; }
constexpr int kMenuRowCap = kModsAllRow + 1;
static_assert(patchnotes::kReleaseN <= kPatchRelMax, "patch notes: more releases than menu rows (gen_patch_notes.py KEEP)");
inline int g_patchRel = 0;  // release shown on pPatchRelease
const char* ModTabTitle(int i);  // menu/modtabs.h
inline int g_modTab = 0;         // manifest tab shown on pModPage
constexpr const char* kOwnName = "Menu";  // the [Mod] Name of this tool
// The pages the menu tool draws itself, by the Key= its manifest calls them with (Type=page, menu.X): how each one is called, where it stands
// and what its help says is in that manifest, the same way as for the pages of the mods.
struct OwnPage { const char* key; int row; };
constexpr OwnPage kOwnPages[] = {
    {"menu.Mods", kModsTabRow}, {"menu.Main", kPageRow + pSettings}, {"menu.Advanced", kPageRow + pAdvanced},
    {"menu.Report", kReportTabRow}, {"menu.Notes", kPatchNotesRow}, {"menu.Hotkeys", kHotkeysTabRow}, {"menu.Layout", kMenuLayoutTabRow},
    {"menu.GameHud", kPageRow + pOvHud}, {"menu.Qol", kQolTabRow}, {"menu.Particles", kPtclTabRow}, {"menu.Controller", kPageRow + pOvController},
    {"menu.Input", kPageRow + pOvInput}, {"menu.Fps", kPageRow + pOvFps}};
const char* TabName(int id);       // menu/actions.h
const char* CfgGroupLabel(int g);  // menu/modtabs.h
static_assert(kReportRow < kMenuRowCap, "top rows must fit the menu id cap");
// the pages of the full list (Layout=1); "" = its name is in the manifest (kOwnPages)
const char* const kPageNames[] = {"Mod menu", "", "Display Overlays", "Frame Gen", "Load / Auto",
    "Performance fixes", "Extra performance (changes the look)", "Experimental settings", "CPU experiments",
    "GPU experiments", "CPU scheduling", "GPU / Proton experiments", "Diagnostics & logging", "Next launch", "Original controls (flat order)", "Configuration by ini section",
    "", "(retired)", "", "", "(retired)", "", "(retired)", "(retired)", "", "(retired)"};
inline const char* PageName(int page) {
    const int row = page == pModsList ? kModsTabRow : page == pMenuLayout ? kMenuLayoutTabRow : page == pReportTab ? kReportTabRow : page == pQolGeneral ? kQolTabRow
                  : page == pQolParticles ? kPtclTabRow : page == pHotkeys ? kHotkeysTabRow : page == pModeHome ? kModeHomeRow : page == pPatchNotes ? kPatchNotesRow : 0;
    if (row) return TabName(row);
    if (page == pModPage) return ModTabTitle(g_modTab);
    if (page == pPatchRelease) return g_patchRel >= 0 && g_patchRel < patchnotes::kReleaseN ? patchnotes::kReleases[g_patchRel].tag : TabName(kPatchNotesRow);
    for (const OwnPage& o : kOwnPages) if (o.row == kPageRow + page) return TabName(o.row);
    return page >= pCfgFirst && page < pCount ? CfgGroupLabel(page - pCfgFirst) : kPageNames[page];  // plain group names
}
inline int SettingsPage(int id) {
    if (id == kPage) return pDisplay;  // grouped mode hides it (Visible); the two-page menu does not use this
    if (id == kFgMulti || id == kVsync || id == kFpsCap || id == kFpsNow) return pFrameGen;
    if (id == kExpNote || id == kExpOff) return pSafe;  // only shown on Advanced (Layout=0)
    if (id == kVrs || id == kLighter || id == kRd || id == kSharp || (id >= kEpPre && id <= kEp11)) return pExtra;
    if (id == kXTS || id == kXWS) return pDisplay;  // #37433: timing / wake diagnostics are on-screen readouts, not a fix
    if (id == kXRTP || id == kXPCM) return pScheduling;
    if (id == kXAS || id == kXPJH || (id >= kXVSMA && id <= kXCLDR)) return pGpu;
    if (id >= kXW6 && id <= kXPCM) return pCpu;
    if (id >= kGR2a && id <= kGR1) return pProton;
    if ((id >= kVrr && id <= kLat) || id == kFrameWarp || id == kGpu) return pSafe;
    if (id >= kWorkerCap && id <= kFgWine) return pBoot;
    if (id == kFg) return pFrameGen;
    if (id == kFgState || id == kUpscaler) return pDisplay;  // #37433: status readouts, not a setting
    if (id == kAutoCont) return pGameplay;
    return pDisplay;
}
inline bool PageContains(int page, int id) {
    if (page == pAll) return true;
    if (id == kSave) return page == pBoot;  // no Save row on the first page (closing the menu auto-saves); manual Save stays under Next launch
    return SettingsPage(id) == page;
}
