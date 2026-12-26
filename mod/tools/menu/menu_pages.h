// Included after menu.cpp's stable Id enum. Presentation only: existing row IDs,
// kOrder, ini keys and Remote() continue to describe exactly the same settings.
#pragma once
#include "../../menu_navigation.h"
#include "../../overlay/patchnotes_gen.h"
#include "../../shared/n3manifest.h"  // manifest tabs
#include "menu/sections_calc.h"  // page sections: row id span (audit #1)

enum MenuPage { pRoot, pSettings, pDisplay, pFrameGen, pGameplay, pSafe, pExtra,
                pExperimental, pCpu, pGpu, pScheduling, pProton, pDiagnostics, pBoot, pAll,
                pConfig, pOvController, pRetiredFrameMeter, pOvInput, pOvFps, pRetiredCamera, pAdvanced, pRetiredGpu, pRetiredGame, pOvHud, pOvLook,
                pCfgFirst, pCount = pCfgFirst + catplace::kGroupN };
constexpr int kPageRow = kCount;
constexpr int kBackRow = kPageRow + pCount;
constexpr int kSettingRow = kBackRow + 1;
constexpr int kRematchRow = kSettingRow + kPlaceN;
constexpr int kPracticeRow = kRematchRow + 1;  // first page = Settings / Boss Matches (#13293 rename) / Practice
// Ids reserved by EngineFix's old Frame Meter rows (batch B: the Frame Meter draws page.FrameMeter itself). Unused; kept so no
// later id moves: kPracticeRow + 1 .. + 4 (+ 3 / + 4: the old Mod menu and Close rows), kReportRow + 1 .. + 18, kUpdatePageRow + 1 .. + 2, kPatchLineFirst + kPatchLineMax + 0 .. + 2.
constexpr int kRetiredFmLast = kPracticeRow + 2;  // last reserved id of the first block
constexpr int kReportRow = kRetiredFmLast + 3;  // #38437: always-visible top row: state snapshot + report website
constexpr int kCamRowFirst = kReportRow + 1 + 18;  // retired (2.0.28 audit #6: CamKi draws its own Camera page); ids kept so nothing moves
constexpr int kCamRowN = 5;
constexpr int kCamRight = 0, kCamUp = 1, kCamDistance = 2, kCamLens = 3, kCamReset = 4;
constexpr int kUpdatePageRow = kCamRowFirst + kCamRowN + 2;  // + 0 .. + 1 reserved (old time of day / weather rows: the Weather mod's tab)
// Pages -2 / -3 and the 73 row ids after the update page are reserved: they were Engine Fix's Save files page (the Saves mod has its own).
constexpr int kReverseModsRow = kUpdatePageRow + 76;  // first page, after 'Update + Page'
constexpr int kPlayerRow = kReverseModsRow + 12;  // + 1..11 reserved (the VRS values page, no longer reachable since #79450; its page id -4 too)  // #83530 append-only hosted Player tab
constexpr int kResetPageRow = kPlayerRow + 1;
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
constexpr int pModeHome = -18;  // the front page of a tab that holds several modes, e.g. Bosses (-15 .. -17 are retired pages)
constexpr int kMenuLayoutTabRow = kModItemFirst + kModItemMax;
constexpr int kMenuDockRow = kMenuLayoutTabRow + 1;
constexpr int kMenuWidthRow = kMenuDockRow + 1;
constexpr int kMenuHeightRow = kMenuWidthRow + 1;
constexpr int kMenuPosXRow = kMenuHeightRow + 1;
constexpr int kMenuPosYRow = kMenuPosXRow + 1;
constexpr int kMenuResetRow = kMenuPosYRow + 1;
// Dedicated hosted top-level tabs for standalone mods previously nested inside Player settings (one mod = one tab).
// 2.0.28: kStyleRow / kWeaponsRow are reserved ids only (Style Meter and Extra Weapons are never hosted: their own manifest tabs).
constexpr int kStyleRow = kMenuResetRow + 1;
constexpr int kSoulCoresRow = kStyleRow + 1;
constexpr int kWeaponsRow = kSoulCoresRow + 1;
constexpr int kReportTabRow = kWeaponsRow + 1;
constexpr int kQolTabRow = kReportTabRow + 1;
constexpr int kHotkeysTabRow = kQolTabRow + 1;
constexpr int kHotkeyRowFirst = kHotkeysTabRow + 1;
constexpr int kHotkeyRowMax = 96;
constexpr int kOutfitsTabRow = kHotkeyRowFirst + kHotkeyRowMax;  // Outfits top tab, drawn by Nioh3Outfits ("page.Outfits")
constexpr int kRetiredOutfitRows = 25;                            // the page's own rows until 2.0.27: ids stay reserved
constexpr int kPtclTabRow = kOutfitsTabRow + 1 + kRetiredOutfitRows;  // QoL & Visuals -> Particles sub-tab
constexpr int kTabOrderRowFirst = kPtclTabRow + 1;            // Menu -> Mod Menu: one row per top tab (move / hide)
constexpr int kTabOrderRowMax = 48;                            // == kMaxPacks (static_assert in menu/actions.h)
constexpr int kTabOrderResetRow = kTabOrderRowFirst + kTabOrderRowMax;  // "Reset tab order"
constexpr int kRetiredOutfitPieceRows = 7 + 5 + 6 * 24;           // Outfits sections and pieces until 2.0.27: ids stay reserved
constexpr int kBossRushRow = kTabOrderResetRow + 1 + kRetiredOutfitPieceRows;  // Boss Rush top tab (drawn by Nioh3BossRush: "page.BossRush.Home")
// Append-only ids. kSmScoresRow .. kEwPosFirst + kEwPosMax and pages -15 / -16 were EngineFix's own Style Meter Best scores /
// Extra Weapons slot rows (fix/228-small); those pages are now drawn by the mods themselves (Page Provider "page.StyleMeter" /
// "page.ExtraWeapons", shared/abi/pages_abi.h). The ids stay reserved and unused so no saved selection or test maps onto them.
constexpr int kSmScoresRow = kBossRushRow + 1;
constexpr int kSmScoreBossFirst = kSmScoresRow + 1;
constexpr int kSmScoreBossMax = 120;
constexpr int kSmScoreRowFirst = kSmScoreBossFirst + kSmScoreBossMax;  // + 0..2: the boss's 3 best
constexpr int kSmScoreDelAll = kSmScoreRowFirst + 3;
constexpr int kEwStyleRow = kSmScoreDelAll + 1;  // Extra Weapons tab: Samurai / Ninja list
constexpr int kEwPosMax = 3;
constexpr int kEwPosFirst = kEwStyleRow + 1;
// a manifest tab's own page from its mod's Page Provider ("page.<Mod>"): '<provider title>   A: open' after the manifest rows
constexpr int kModPageRow = kEwPosFirst + kEwPosMax;
// HUD & Meters > Frame Meter sub-tab, drawn by Nioh3FrameMeter ("page.FrameMeter"). Page pRetiredFrameMeter (EngineFix's own Frame
// Meter page until batch B) keeps its number so no later page / row id moves; nothing opens it.
constexpr int kFrameMeterTabRow = kModPageRow + 1;
// QoL & Visuals > Color Filter sub-tab (Display Overlays > Color Filter in the old layout), drawn by Nioh3ColorFilters
// ("page.ColorFilters", audit #7). The retired kLookRow* ids and page pOvLook keep their numbers; nothing shows or opens them.
constexpr int kColorFiltersTabRow = kFrameMeterTabRow + 1;
// QoL & Visuals > Camera sub-tab (root: after the rank-0 mod tabs), drawn by CamKi ("page.CamKi"; 2.0.28 audit #6). Page
// pRetiredCamera (EngineFix's own Camera page until 2.0.27) and the kCamRowFirst .. kCamMarginRow ids stay reserved; nothing opens them.
constexpr int kCamKiTabRow = kColorFiltersTabRow + 1;
// Page sections (menu/sections.h, shared/abi/sections_abi.h; audit #1): rows other mods own, drawn in place on EngineFix's pages.
constexpr int kSectionRowFirst = kCamKiTabRow + 1;
// Combat & Gameplay > Carnage Select sub-tab, drawn by Nioh3Carnage ("page.Carnage"). After the section id span: no older id moves.
constexpr int kCarnageRow = kSectionRowFirst + seccalc::kIdSpan;
// Outfits > Body sub-tab, drawn by Nioh3Outfits ("page.Outfits.Body"). Append-only ids; page -17 was Engine Fix's own page.
constexpr int kOutfitBodyTabRow = kCarnageRow + 1;
constexpr int kRetiredOutfitBodyRows = 43;                        // its rows until 2.0.27: ids stay reserved
// The new menu look (menu/look/look_rows.h): the Menu page row that picks it, and the Mods page groups. Append-only ids.
constexpr int kMenuLookRow = kOutfitBodyTabRow + kRetiredOutfitBodyRows + 1;
constexpr int kModsGroupFirst = kMenuLookRow + 1;
constexpr int kModsGroupMax = 24;
constexpr int kSavesTabRow = kModsGroupFirst + kModsGroupMax;  // Saves tab, drawn by the Saves mod ("page.Saves")
// The front pages of Bosses and Training (menu/mode_home.h): pick a mode, and each mode's switch. Append-only ids.
constexpr int kModeGroupN = 2;
constexpr int kModeHomeFirst = kSavesTabRow + 1;  // + group
constexpr int kModeN = 5;
constexpr int kModeIds = 6;  // ids kept for them (Boss Match was one until 2.0.28)
constexpr int kModeFirst = kModeHomeFirst + kModeGroupN;
constexpr int kModeSwitchFirst = kModeFirst + kModeIds;
// Mods page: the switch for all mods of one card (n3manifest.h Card=), id = its first mod's place in the list.
constexpr int kModsCardFirst = kModeSwitchFirst + kModeIds;
constexpr int kBossRunRow = kModsCardFirst + kModsOnMax;  // Boss Rush > A run ("page.BossRush"); One boss is kRematchRow. Both belong to the tab kBossRushRow
constexpr int kHudLayoutTabRow = kBossRunRow + 1;  // HUD & Meters > HUD layout ("page.HudLayout", hud_layout.h)
constexpr int kResetModRow = kHudLayoutTabRow + 1;  // "Reset this mod" on a manifest page, "Reset all mods" on the Mod Menu page (shared/reset_svc.h)
constexpr int kResetAllRow = kResetModRow + 1;
constexpr int ResetRowOf(int id) { return id == kResetPageRow ? N3RESET_PAGE : id == kResetModRow ? N3RESET_MOD : id == kResetAllRow ? N3RESET_ALL : -1; }
constexpr int kMenuRowCap = kResetAllRow + 1;
static_assert(patchnotes::kReleaseN <= kPatchRelMax, "patch notes: more releases than menu rows (gen_patch_notes.py KEEP)");
inline int g_patchRel = 0;  // release shown on pPatchRelease
const char* ModTabTitle(int i);  // menu/modtabs.h
inline int g_modTab = 0;         // manifest tab shown on pModPage
const char* ModeGroupLabel(int g);  // menu/mode_home.h
inline int g_modeGroup = 0;      // group shown on pModeHome
static_assert(kReportRow < kMenuRowCap, "top rows must fit the menu id cap");
const char* const kPageNames[] = {"Mod menu", "Optimize", "Display Overlays", "Frame Gen", "Load / Auto",
    "Performance fixes", "Extra performance (changes the look)", "Experimental settings", "CPU experiments",
    "GPU experiments", "CPU scheduling", "GPU / Proton experiments", "Diagnostics & logging", "Next launch", "Original controls (flat order)", "Configuration by ini section",
    "Controller overlay settings", "Frame meter settings", "Input display", "FPS", "Camera Customization", "Advanced", "(retired)", "(retired)", "Game HUD", "Color filter"};
inline const char* PageName(int page) {
    if (page == pPatchNotes) return "Patch notes";
    if (page == pModsList) return "Mods";
    if (page == pModPage) return ModTabTitle(g_modTab);
    if (page == pMenuLayout) return "Mod Menu";
    if (page == pReportTab) return "Report & Support";
    if (page == pQolGeneral) return "QoL Settings";
    if (page == pQolParticles) return "Particles";
    if (page == pHotkeys) return "Active Hotkeys";
    if (page == pModeHome) return ModeGroupLabel(g_modeGroup);
    if (page == pPatchRelease) return g_patchRel >= 0 && g_patchRel < patchnotes::kReleaseN ? patchnotes::kReleases[g_patchRel].tag : "Patch notes";
    return page >= pCfgFirst && page < pCount ? catplace::kGroupLabels[page - pCfgFirst] : kPageNames[page];  // plain group names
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
