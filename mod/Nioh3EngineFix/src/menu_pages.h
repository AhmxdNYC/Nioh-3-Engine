// Included after menu.cpp's stable Id enum. Presentation only: existing row IDs,
// kOrder, ini keys and Remote() continue to describe exactly the same settings.
#pragma once
#include "../../menu_navigation.h"
#include "patchnotes_gen.h"

enum MenuPage { pRoot, pSettings, pDisplay, pFrameGen, pGameplay, pSafe, pExtra,
                pExperimental, pCpu, pGpu, pScheduling, pProton, pDiagnostics, pBoot, pAll,
                pConfig, pOvController, pOvFrameMeter, pOvInput, pOvFps, pCamera, pSCpu, pSGpu, pSGame, pOvHud,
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
// AI Behaviour tab (Nioh3Training [AiMaster]): its own private page, rows read and change Training live.
// 2026-12-18: moved after the camera rows. The upstream merge (#177741 kBossKiDrainRow = kFrameMeterYRow + 1) gave kAiTabRow the SAME id as
// kBossKiDrainRow and defined kMenuRowCap twice (the file did not compile); these ids are private to this page, so moving them changes nothing saved.
constexpr int pAiBehaviour = -7;  // private subpage, same reason as pSaveFiles
constexpr int kAiTabRow = kCamMarginRow + 1;
constexpr int kAiRowN = 1;        // the AI master switch (Nioh3Training [AiMaster]);
                                  // the 62 slider rows are parked in menu.cpp kAiRowsSliders (#if 0): 11 group-turn rows, 16 Reactions rows, 35 squad-rule rows
constexpr int kAiRowFirst = kAiTabRow + 1;
constexpr int kMenuRowCap = kAiRowFirst + kAiRowN;
static_assert(patchnotes::kReleaseN <= kPatchRelMax, "patch notes: more releases than menu rows (gen_patch_notes.py KEEP)");
inline int g_patchRel = 0;  // release shown on pPatchRelease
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
    "Controller overlay settings", "Frame meter settings", "Input display", "FPS", "Camera settings", "CPU", "GPU", "Game", "Game HUD"};
inline const char* PageName(int page) {
    if (page == pSaveFiles) return "Save files";
    if (page == pSaveActions) return "Selected save";
    if (page == pVrsTune) return "Variable rate shading";
    if (page == pPatchNotes) return "Patch notes";
    if (page == pAiBehaviour) return "AI Behaviour";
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
