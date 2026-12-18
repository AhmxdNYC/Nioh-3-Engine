// Included after menu.cpp's stable Id enum. Presentation only: existing row IDs,
// kOrder, ini keys and Remote() continue to describe exactly the same settings.
#pragma once
#include "../../menu_navigation.h"
#include "../../overlay/patchnotes_gen.h"
#include "../../shared/n3manifest.h"  // TASK #197309 manifest tabs

enum MenuPage { pRoot, pSettings, pDisplay, pFrameGen, pGameplay, pSafe, pExtra,
                pExperimental, pCpu, pGpu, pScheduling, pProton, pDiagnostics, pBoot, pAll,
                pConfig, pOvController, pOvFrameMeter, pOvInput, pOvFps, pCamera, pSCpu, pSGpu, pSGame, pOvHud, pOvLook,
                pCfgFirst, pCount = pCfgFirst + kConfigGroupN };
constexpr int kPageRow = kCount;
constexpr int kBackRow = kPageRow + pCount;
constexpr int kSettingRow = kBackRow + 1;
constexpr int kRematchRow = kSettingRow + kConfigN;
constexpr int kPracticeRow = kRematchRow + 1;  // user #13223: first page = Settings / Boss Matches (#13293 rename) / Practice
constexpr int kFrameMeterRow = kPracticeRow + 1;  // #34265: Display Overlays > Frame meter settings (the only frame meter toggle)
constexpr int kKiWindowRow = kFrameMeterRow + 1;  // #34558: dark-blue Ki window on the player frame meter
constexpr int kModMenuRow = kKiWindowRow + 1;  // #38077: first row of every page: jump to the menu's top-level page
constexpr int kCloseTopRow = kKiWindowRow + 2;  // #38077: second row of every page: close the menu
constexpr int kReportRow = kKiWindowRow + 3;  // #38437: third always-visible top row: state snapshot + report website
constexpr int kPsToggleN = 16;                // #38437: Training frame-meter toggles (menu.cpp kPsToggles) as rows of the Frame meter page
constexpr int kPsRowFirst = kReportRow + 1;
constexpr int kPsAllRowsRow = kPsRowFirst + kPsToggleN;  // 'All frame rows' master (moved here from Practice, human #38180 rows)
constexpr int kPsAllKeysRow = kPsAllRowsRow + 1;         // 'All key indicators' master
constexpr int kCamRowFirst = kPsAllKeysRow + 1;  // Camera settings page: left / right / forward / back / return to default
constexpr int kCamRowN = 5;
constexpr int kCamRight = 0, kCamUp = 1, kCamDistance = 2, kCamLens = 3, kCamReset = 4;
constexpr int kTimeOfDayRow = kCamRowFirst + kCamRowN;
constexpr int kWeatherRow = kTimeOfDayRow + 1;
constexpr int kUpdatePageRow = kWeatherRow + 1;
constexpr int kFrameMeterStyleRow = kUpdatePageRow + 1;
constexpr int kFrameMeterSizeRow = kFrameMeterStyleRow + 1;
constexpr int pSaveFiles = -2; // private subpage, keeps all existing page/row IDs stable
constexpr int kSaveFilesRow = kFrameMeterSizeRow + 1;
constexpr int kSaveSlotRow = kSaveFilesRow + 1;
constexpr int kSaveBackupRow = kSaveSlotRow + 1;
constexpr int kSaveSwitchRow = kSaveBackupRow + 1;
constexpr int kSaveCancelRow = kSaveSwitchRow + 1;
constexpr int pSaveActions = -3;
// Keep the removed relaunch row ID reserved so later row IDs stay stable.
constexpr int kSaveRefreshRow = kSaveCancelRow + 2;
constexpr int kSaveLiveRow = kSaveRefreshRow + 1;
constexpr int kSaveOpenRow = kSaveLiveRow + 1;
constexpr int kSaveNamedFirst = kSaveOpenRow + 1;
constexpr int kReverseModsRow = kSaveNamedFirst + savefiles::kMaxSlots;  // human #45507: first page, after 'Update + Page'
constexpr int pVrsTune = -4;  // #79098 private subpage, same reason as pSaveFiles
constexpr int kVrsPageRow = kReverseModsRow + 1;
constexpr int kVrsRowFirst = kVrsPageRow + 1;  // vrsmenu::Row order
constexpr int kPlayerRow = kVrsRowFirst + vrsmenu::kRowN; // #83530 append-only hosted Player tab
constexpr int kResetPageRow = kPlayerRow + 1;
constexpr int kPlayerLogRow = kResetPageRow + 1;  // human #128100: Settings > Game 'Player log' (Training [Record] PlayerLog + PlayerClock)
constexpr int kShareDataRow = kPlayerLogRow + 1;  // 1.8.41: first page, top: opt-in for crash upload + Report sends ([Report] ShareData)
// human #150388 / TASK #150390: first page 'Patch notes' (a tab) -> one row per release -> that release's short bullets, player
// reports it answers highlighted. Data: patchnotes_gen.h (tools/gen_patch_notes.py from the GitHub release notes).
constexpr int pPatchNotes = -5;    // private subpage, same reason as pSaveFiles
constexpr int pPatchRelease = -6;  // one release's lines
constexpr int kPatchNotesRow = kShareDataRow + 1;
constexpr int kPatchRelFirst = kPatchNotesRow + 1;
constexpr int kPatchRelMax = 15;
constexpr int kPatchLineFirst = kPatchRelFirst + kPatchRelMax;
constexpr int kPatchLineMax = 60;
// human #156704: Frame meter settings 'Meter size' / 'Position X' / 'Position Y' (Training [Practice] FrameMeterScale / X / Y), append-only ids
constexpr int kFrameMeterScaleRow = kPatchLineFirst + kPatchLineMax;
constexpr int kFrameMeterXRow = kFrameMeterScaleRow + 1;
constexpr int kFrameMeterYRow = kFrameMeterXRow + 1;
constexpr int kBossKiDrainRow = kFrameMeterYRow + 1;  // #177741 Settings > Game, Training PS_BOSS_KI_DRAIN
constexpr int kHoldKiBreakRow = kBossKiDrainRow + 1;  // #177741 Settings > Game, Training PS_HOLD_KI_BREAK
constexpr int kLockOnCamRow = kHoldKiBreakRow + 1;  // #178504 Camera settings. Not a Training switch. 0..100, 100 = the game.
constexpr int kCamYawRow = kLockOnCamRow + 1;      // #178512 Camera settings. Degrees. 0 = today's camera.
constexpr int kCamPitchRow = kCamYawRow + 1;       // #178512 Camera settings. Degrees. 0 = today's camera.
constexpr int kLookRowFirst = kCamPitchRow + 1;  // #194017 Display Overlays: color filter + 4 sliders ([Look])
constexpr int kLookRowN = 6;  // TASK #194554 adds Sharpen
constexpr int kLookFilter = 0, kLookSat = 1, kLookCon = 2, kLookBri = 3, kLookWarm = 4, kLookSharp = 5;
constexpr int kCamMarginRow = kLookRowFirst + kLookRowN;  // TASK #194554 Camera settings: CamFloorMargin, 15 = default
// TASK #197309 (human #197307): 'Mods' tab (one on/off row per mod, [Mods] in Nioh3Engine.ini) and one tab per
// Mods/<Folder>/manifest.ini with rows. Append-only ids; the pages are private (negative) like Patch notes.
constexpr int kModsTabRow = kCamMarginRow + 1;
constexpr int kModsOnMax = 40;
constexpr int kModsOnFirst = kModsTabRow + 1;
constexpr int kModTabMax = 48;
constexpr int kModTabFirst = kModsOnFirst + kModsOnMax;
constexpr int kModItemFirst = kModTabFirst + kModTabMax;
constexpr int kModItemMax = 160;  // TASK #197722: automatic tabs show up to n3ac::kMaxItems rows of another mod's file
static_assert(kModItemMax >= (int)n3m::kMaxRows, "manifest rows must fit");
constexpr int pModsList = -7;
constexpr int pModPage = -8;
constexpr int pMenuLayout = -9;  // Dedicated 'Mod Menu' tab: width (tabs shown), dock side, X/Y position, height, scale, icons
constexpr int pReportTab = -10;  // Dedicated 'Report' tab: Report a problem, Share data, Update + Page, Reverse Mods, Close
constexpr int pQolGeneral = -11; // QoL & Visuals -> QoL sub-tab (menu repeat, skip load tips, auto-hide overlays, particle reducer)
constexpr int pHotkeys = -12;    // Dedicated 'Hotkeys' tab: lists all active hotkeys and which mod owns each
constexpr int pOutfits = -13;    // Dedicated 'Outfits' tab: wear an outfit mod Mod Forge turned on (menu/outfits.h)
constexpr int pQolParticles = -14;  // QoL & Visuals -> Particles sub-tab: Amount (XPRT), Visibility, Size in one place
constexpr int kMenuLayoutTabRow = kModItemFirst + kModItemMax;
constexpr int kMenuDockRow = kMenuLayoutTabRow + 1;
constexpr int kMenuWidthRow = kMenuDockRow + 1;
constexpr int kMenuHeightRow = kMenuWidthRow + 1;
constexpr int kMenuPosXRow = kMenuHeightRow + 1;
constexpr int kMenuPosYRow = kMenuPosXRow + 1;
constexpr int kMenuResetRow = kMenuPosYRow + 1;
// Dedicated hosted top-level tabs for standalone mods previously nested inside Player settings (one mod = one tab).
constexpr int kStyleRow = kMenuResetRow + 1;
constexpr int kSoulCoresRow = kStyleRow + 1;
constexpr int kWeaponsRow = kSoulCoresRow + 1;
constexpr int kReportTabRow = kWeaponsRow + 1;
constexpr int kQolTabRow = kReportTabRow + 1;
constexpr int kHotkeysTabRow = kQolTabRow + 1;
constexpr int kHotkeyRowFirst = kHotkeysTabRow + 1;
constexpr int kHotkeyRowMax = 96;
constexpr int kOutfitsTabRow = kHotkeyRowFirst + kHotkeyRowMax;  // tab entry; on pOutfits the empty-state row
constexpr int kOutfitOrigRow = kOutfitsTabRow + 1;               // "Original look"
constexpr int kOutfitRowFirst = kOutfitOrigRow + 1;
constexpr int kOutfitRowMax = 24;                                 // == outfits::kMaxOutfits (static_assert in menu.cpp)
constexpr int kPtclTabRow = kOutfitRowFirst + kOutfitRowMax;     // QoL & Visuals -> Particles sub-tab
constexpr int kTabOrderRowFirst = kPtclTabRow + 1;            // Menu -> Mod Menu: one row per top tab (move / hide)
constexpr int kTabOrderRowMax = 48;                            // == kMaxPacks (static_assert in menu/actions.h)
constexpr int kTabOrderResetRow = kTabOrderRowFirst + kTabOrderRowMax;  // "Reset tab order"
// Outfits tab grouped by piece: section headers (A folds), per-slot "Original", one row per (slot, outfit). Append-only ids.
constexpr int kOutfitSecFirst = kTabOrderResetRow + 1;            // == outfits::kSections header rows (Full sets .. Other)
constexpr int kOutfitSecMax = 7;
constexpr int kOutfitSlotOrigFirst = kOutfitSecFirst + kOutfitSecMax;  // "Original" per slot (head .. legs)
constexpr int kOutfitPieceFirst = kOutfitSlotOrigFirst + 5;       // + group * kOutfitRowMax + outfit; group 5 = Other
constexpr int kOutfitPieceMax = 6 * kOutfitRowMax;
constexpr int kBossRushRow = kOutfitPieceFirst + kOutfitPieceMax;  // Boss Rush top tab (hosted by Nioh3BossRematch: OpenBossRush / ResumeBossRush)
constexpr int kMenuRowCap = kBossRushRow + 1;
static_assert(patchnotes::kReleaseN <= kPatchRelMax, "patch notes: more releases than menu rows (gen_patch_notes.py KEEP)");
inline int g_patchRel = 0;  // release shown on pPatchRelease
const char* ModTabTitle(int i);  // menu/modtabs.h (TASK #197309)
inline int g_modTab = 0;         // manifest tab shown on pModPage
static_assert(kFrameMeterStyleRow < kMenuRowCap, "frame meter style must fit the menu id cap");
static_assert(kWeatherRow < kMenuRowCap, "Display sky rows must fit the menu id cap");
static_assert(kPsAllKeysRow < kMenuRowCap, "frame meter master rows must fit the menu id cap");
static_assert(kFrameMeterRow < kMenuRowCap, "frame meter row must fit the menu id cap");
static_assert(kPsRowFirst + kPsToggleN <= kMenuRowCap, "top and frame meter rows must fit the menu id cap");
static_assert(kCloseTopRow < kMenuRowCap, "top rows must fit the menu id cap");
static_assert(kKiWindowRow < kMenuRowCap, "ki window row must fit the menu id cap");
const char* const kPageNames[] = {"Mod menu", "Optimizations", "Display Overlays", "Frame Gen", "Load / Auto",
    "Performance fixes", "Extra performance (changes the look)", "Experimental settings", "CPU experiments",
    "GPU experiments", "CPU scheduling", "GPU / Proton experiments", "Diagnostics & logging", "Next launch", "Original controls (flat order)", "Configuration by ini section",
    "Controller overlay settings", "Frame meter settings", "Input display", "FPS", "Camera Customization", "CPU", "GPU", "Game", "Game HUD", "Color filter"};
inline const char* PageName(int page) {
    if (page == pSaveFiles) return "Save files";
    if (page == pSaveActions) return "Selected save";
    if (page == pVrsTune) return "Variable rate shading";
    if (page == pPatchNotes) return "Patch notes";
    if (page == pModsList) return "Mods";
    if (page == pModPage) return ModTabTitle(g_modTab);
    if (page == pMenuLayout) return "Mod Menu";
    if (page == pReportTab) return "Report & Support";
    if (page == pQolGeneral) return "QoL Settings";
    if (page == pQolParticles) return "Particles";
    if (page == pHotkeys) return "Active Hotkeys";
    if (page == pOutfits) return "Outfits";
    if (page == pPatchRelease) return g_patchRel >= 0 && g_patchRel < patchnotes::kReleaseN ? patchnotes::kReleases[g_patchRel].tag : "Patch notes";
    return page >= pCfgFirst && page < pCount ? kConfigGroupLabels[page - pCfgFirst] : kPageNames[page];  // user #13296: plain group names
}
inline int SettingsPage(int id) {
    if (id == kPage) return pDisplay;  // grouped mode hides it (Visible); the two-page menu does not use this
    if (id == kVrs || id == kRd || id == kSharp || (id >= kEpPre && id <= kEp11)) return pExtra;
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
    if (id == kClose) return page == pRoot;
    if (id == kSave) return page == pBoot;  // user #13223: no Save row on the first page (closing the menu auto-saves); manual Save stays under Next launch
    return SettingsPage(id) == page;
}
