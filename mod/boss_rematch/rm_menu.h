// rm_menu.h - the menu's model: pages, what A / B / Left / Right do, the settings store.
// Owns: the open page, the selection, the message, the settings values. UI worker only.
#pragma once
#include "rm_base.h"
#include "rm_level.h"

namespace addon {
namespace rematch {
enum UiPage { uRoot, uBosses, uActions, uSettings, uPractice, uSettingFirst };
#include "menu/settings_catalog.h"
constexpr int kItOpen = -1, kItAbort = -2, kItScroll = -3;
constexpr int kItBrowse = -4, kItBack = -5, kItClose = -6;
constexpr int kItPageDefaults = -69;  // menu/page_defaults_menu.h
constexpr int kItListFilter = -68;  // human #73240: All / Multi / era / Scrolls. Not a catalogue index, not a Fight now id.
constexpr int kItStagedStart = -58;  // #88778: Full climb / Final wave. Session only. Not a catalogue index.
constexpr int kItSettings = -7, kItSave = -8, kItGroupBase = -100, kItSettingBase = -1000;
constexpr int kItPractice = -10, kItPracticeStart = -11, kItPracticeReturn = -12;
// G-br: ids -20..-22 / -25..-28 / -50 (Training's death, loot, finisher rows and the 'Death and loot' page 908) are retired: those are
// Training's [Summon] settings and live on Training's own tab (rules 2 / 4). Never reuse those ids.
// user #6779: 'Return to where I was' = the Trips tool's return_home (was Nioh3Training_ReturnHome) (ends the arena session, back to the spot / world before Fight now; also mid-swap)
constexpr int kItReturnHome = -23;
// user #6789: the physical Return gate in the arena opens page uGate: Return to where I was / Fight again (Training's gate_fight_again = queued round reset)
constexpr int kItFightAgain = -24;
constexpr int kItFightAgainNow = -36;  // native gate only: same fight again without the trip to the shrine
// GH #130: Level Sync Off / On. Written before the mission load, not during a fight that is already loaded.
constexpr int kItLevelSync = -35;
constexpr int kItJourney = -37;  // Boss Match difficulty (journey_calc.h)
constexpr int uGate = 900;
// F-tr: the Training / Player page ids (901, 903-907, 909, 915) and their rows moved with those pages to Training's own tabs (training/menu/). Only the Return gate's two jump rows stay here.
// B8 (audit M17 / M23 / M31): the Arts Proficiency Info, DPS meter and DPS timer rows (never listed since TASK #197465) and the
// Controller features row (EngineFix's [General] ControllerFeatures, written to a stray file in layout 2) are gone. Those settings
// live only in their own mod's tab: Arts Proficiency / DPS Meter, and the mod menu's Settings page.
constexpr int uRematch = 902;
constexpr int kItRootRematch = -40;
constexpr int kItRootTools = -45, kItBossSumm = -48;  // the Return gate's 'Active bosses' / 'Summon a boss here' rows: jumps to Training's tab
// user 20261018: a save made inside a Fight-now arena loads IN the arena with no mission and a native BossBattleMode with no boss (no exit, no travel).
// 'Leave arena' = the Trips tool's leave_arena (was Nioh3Training_LeaveArena; ends the session + native boss mode, returns to the stored spot if any) + our fight flag cleared.
constexpr int kItLeaveArena = -49;
constexpr int kItFight = 0x10000;  // kItFight + row = "Fight now (in the arena)" under that boss row
// One sentence for the list footer, the Fight now footer, and the post-cover toast. The catalogue lesson column
// is the script scan (IsDeathGroupEnemy reached, BossBattleMode never called). The list draws before that script runs.
static const char kLessonLine[] = "Lesson: defeat the waves, then follow the white dot and hold RB";
constexpr int kItShrine = 0x20000;  // kItShrine + row = "Shrine before the boss" (the start point alone)
constexpr int kItTeleport = 0x40000;
constexpr int kItArenaTrain = 0x48000;  // human #107514: kItArenaTrain + row = "Train in this arena" (no waves, no boss) on the Boss Match row page  // kItTeleport + row = "Teleport to arena (fast load)": native mission load + arena warp, no live swap
// Free gap above Training's old move-row range [kItMoveBase, kItMoveBase + 0x8000) and below Teleport (rule 12: Boss Rematch no
// longer compiles Training's move catalogue; its rows are Training's tab). 0x30000 == kItMoveBase, so this row was move 0.
constexpr int kItBossTrainHere = 0x38000;

// what other files may read
int MenuSel();
const setting_ui::Store<kConfigN>& ConfigValues();
const menu_nav::Trail<>& Pages();
int UiBoss();
const rcore::ListCycle& ListCycleNow();
const char* MenuMsg();
int ConfigSaveState();
const std::string* ConfigBoot();

// what other files may call
bool RowStaged(int row, uint16_t* n, uint16_t* thou, uint32_t* place);
bool LeaveArenaOffered();
int LeaveArena(const char* src);
int GateMode();
void WarnFooter(char* footer, size_t nf, int row);
const char* DlcLockForItem(int item);
bool IsTrainListPage();
int& ListStopRef();
char ListFavKind();
void EnsureListCycle();
const char* ListFilterLabel();
bool RowInCurrentList(const Row& r);
bool TrainHereOk(int row);
const char* CanMatchArena(int row);
int ArenaTrainRoute(int row);
const char* ArenaTrainWhy(int row);
bool OwnedRow(int i);  // menu/owned_rows.h
bool OwnedListed(int i);
bool PageHasDefaults(int page);  // menu/page_defaults_menu.h

// G-br: Boss Matches' own fight rule (Level Sync). Training's death / loot / finisher rows and the Dark Realm rows are Training's
// settings and live on Training's tab (rules 2 / 4; with Training on they apply to Boss Matches as before, no row needed here).
template <class Add> void AddBossFightItems(Add&& add) {  // shared by Boss Rematch and the Rematch Return gate
    if (LvSyncSupported()) add(kItLevelSync);
}
}  // namespace rematch
}  // namespace addon
