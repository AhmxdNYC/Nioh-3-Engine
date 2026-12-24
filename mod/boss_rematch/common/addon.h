// addon.h - Nioh3BossRematch: shared declarations (see notes\boss-rematch-addon.md).
// A separate ASI so a game patch that breaks one feature (or the perf ASI) breaks nothing else: every site is resolved by a
// wildcard byte pattern or a script-native name (src/sites_gen.h, tools/derive_sites.py), each feature group self-disables on its
// own, and the add-on never refuses to load because one group failed. Works with or without Nioh3EngineFix.asi.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

#define ADDON_VERSION "1.5.6"
// Soul-core form code is compiled only with /DBR_SOULCORE=1. build.bat passes it (1.8.0 and later ship the forms); without it the code compiles out.
#ifndef BR_SOULCORE
#define BR_SOULCORE 0
#endif

namespace addon {

// ---- log (Nioh3BossRematch.log next to the ASI) ----
void Log(const char* fmt, ...);
const wchar_t* IniPath();
const wchar_t* ModDir();  // with trailing backslash
// Data file `name`: beside this module when it is there, else in the game root (layout 1 / not yet moved by the installer), else beside this module. TASK #197037
std::wstring DataPath(const wchar_t* name);
// Sibling module file (e.g. Nioh3Training, Nioh3Training.ini): its folder, else the game root. TASK #197037
std::wstring SiblingPath(const wchar_t* base, const wchar_t* name);
int IniInt(const wchar_t* sec, const wchar_t* key, int def);

// ---- SEH-guarded memory access (POD only) ----
template <class T>
inline bool Rd(uint64_t a, T& v) {
    if (a < 0x10000) return false;
    __try {
        v = *(const volatile T*)a;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Copy(void* dst, uint64_t src, size_t n);
bool WrU32(uint64_t a, uint32_t v);
bool WrBytes(uint64_t a, const void* src, size_t n);  // VirtualProtect if needed, restores the protection
void Hex(char* out, size_t cap, uint64_t addr, size_t len);
// script-native args: value + type tag per arg (1 int, 2 float, 3 bool, 4 object); returns nargs, -1 = unreadable (main.cpp)
int VmArgs(uint64_t ctx, uint32_t* val, uint16_t* ty, int maxn);

// ---- sites (sites.cpp) ----
struct Image {
    uintptr_t base = 0, end = 0;
    uint32_t timestamp = 0, sizeOfImage = 0;
    bool knownBuild = false;
    bool dlc2 = false;
};
extern Image g_img;
// #anybuild: the game address of rva = Grva(v2.02 rva) (rvas.json pattern on every build but v2.02), 0 when the pattern did not
// resolve on this build (never g_img.base + 0 = the PE header). Rd / Copy reject 0, so a read through it fails cleanly; a call
// or a write must check it for 0 first and skip its feature with a log line.
inline uint64_t GameAt(uint32_t rva) { return rva ? g_img.base + rva : 0; }
// Build-aware struct layout helpers (v2.02 vs DLC2 0x6B1FC343; verified via disassembly of both dumps):
//   GameMain stop flags:     +0x588 (v2.02) -> +0x590 (DLC2, +0x8)
//   MissionQueue slot size:  0x58 (v2.02)   -> 0x68 (DLC2, +0x10)
//   CharMgr pre-emaki block: +0x2679/+0x2AA8/+0x2BA4 (v2.02) -> +0x18 (DLC2: +0x2691/+0x2AC0/+0x2BBC)
//   CharMgr emaki block:     +0x2BD0..+0x2C18 (v2.02) -> +0x20 (DLC2: +0x2BF0..+0x2C38; isEmaki = +0x2C38)
//   NetMgr host byte:        +0x2C8 (v2.02) -> +0x2D0 (DLC2, +0x8)
//   MenuMgr replay slot:     +0x4E0 (v2.02) -> +0x500 (DLC2, +0x20)
//   Actor upper offsets:     +0x9F0/+0xA95C/+0x91C/+0xA10/+0x886/+0xA02/+0xA03/+0xAB84/+0xB313/+0xB440 -> +0x10 (DLC2)
//                            +0x8E4 -> +0x8F8 (+0x14), +0x9D4 -> +0x9E5 (+0x11)
//   Orb effect param:        +0x644 (v2.02) -> +0x654 (DLC2, +0x10)
//   ActionCtrl i-frame:      +0xEA0 (v2.02) -> +0xEA4 (DLC2, +0x4)
//   EmakiTable:              DataDb+0xA88 stride 0x34 (v2.02) -> DataDb+0xAD8 stride 0x2C (DLC2, fields -4)
//   CharMgr+0x48 EnemyEntry: +0xDA..0xF8 (v2.02) -> +0x112..0x130 (DLC2, +0x38)
//   MissionQueue slot fields: onlineMode +0x38 -> +0x44, params +0x40 (24B) -> +0x4C (28B)
inline bool IsDlc2() { return g_img.dlc2; }
inline uint32_t GameStateOff() { return g_img.dlc2 ? 0x590u : 0x588u; }
constexpr size_t kMaxQueueSlotSize = 0x68;
inline size_t QueueSlotSize() { return g_img.dlc2 ? 0x68u : 0x58u; }
inline uint32_t QueueOnlineModeOff() { return g_img.dlc2 ? 0x44u : 0x38u; }
inline uint32_t QueueParamsOff() { return g_img.dlc2 ? 0x4Cu : 0x40u; }
inline size_t QueueParamsSize() { return g_img.dlc2 ? 0x1Cu : 0x18u; }
inline uint32_t ChPreEmakiOff(uint32_t v202Off) { return v202Off + (g_img.dlc2 ? 0x18u : 0u); }
inline uint32_t ChEmakiOff(uint32_t v202Off) { return v202Off + (g_img.dlc2 ? 0x20u : 0u); }
inline uint32_t NetHostOff() { return g_img.dlc2 ? 0x2D0u : 0x2C8u; }
inline uint32_t ReplayMenuSlotOff() { return g_img.dlc2 ? 0x500u : 0x4E0u; }
inline uint32_t ActorHiOff(uint32_t v202Off) { return v202Off + (g_img.dlc2 ? 0x10u : 0u); }
inline uint32_t Actor8E4Off() { return g_img.dlc2 ? 0x8F8u : 0x8E4u; }
inline uint32_t Actor9D4Off() { return g_img.dlc2 ? 0x9E5u : 0x9D4u; }
inline uint32_t OrbFxOff() { return g_img.dlc2 ? 0x654u : 0x644u; }
inline uint32_t ActCtrlIframeOff() { return g_img.dlc2 ? 0xEA4u : 0xEA0u; }
inline uint32_t EmakiTableOff() { return g_img.dlc2 ? 0xAD8u : 0xA88u; }
inline size_t EmakiRecStride() { return g_img.dlc2 ? 0x2Cu : 0x34u; }
inline uint32_t EmakiRecFieldOff(uint32_t v202Off) { return v202Off - (g_img.dlc2 ? 4u : 0u); }
inline uint32_t EnemyEntryHiOff(uint32_t v202Off) { return v202Off + (g_img.dlc2 ? 0x38u : 0u); }
// resolved address of a site by name (0 = not resolved); globals return the variable's address
uintptr_t Site(const char* name);
// a feature group resolved completely? why = the first failure ("pattern not found: X", "2 matches: X", "head differs: X")
bool GroupOk(const char* group, const char** why = nullptr);
void ResolveAll();  // fills the table; logs one line per group
bool CodeReady();  // the code is decrypted (sentinel patterns match)
int SiteIndex(const char* name);  // table index of a site by name, -1 = unknown

// ---- hooks (hooks.cpp) ----
using Handler = void (*)(uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9, const uint64_t* sp);
// register a handler on a hook / native site (several handlers per site are fine: one thunk calls them in order)
void OnEntry(const char* site, Handler h);
// script-native veto (site report #7): v(siteIndex) true = skip that native's body (its own arg reader + result writer still run).
// Installs the site's hook now (independent of its group). false + *why when the site or the binding layout is not recognised.
using Veto = bool (*)(int site);
bool InstallVeto(const char* site, Veto v, const char** why);
// add one entry handler to a site and install its hook now (independent of its group); false + *why on failure
bool InstallEntry(const char* site, Handler h, const char** why);
// install every registered entry hook of `group` (all or nothing per group: a failure leaves the group's installed hooks as
// pass-through and returns false with *why set)
bool InstallGroup(const char* group, const char** why);
// retarget the per-frame call site (PUMP) to call `tick` first, then whatever it called before (chains onto another module)
bool InstallPump(void (*tick)(), const char** why);
// retarget an E8 call site (kind "call") to fn (same signature); *orig = the callee it had
bool InstallCallRetarget(const char* site, void* fn, void** orig, const char** why);
bool InstallCallRetargetAt(uint8_t* p, const char* site, void* fn, void** orig, const char** why);
// GH #203: the character component's timed-lerp list can hold a non-node. Skip that call and empty the list.
bool InstallLerpNodeGuard(const char** why);
#if BR_SOULCORE
// E8 call site: while *cell != 0 the call returns *cell (one shot: cell cleared, ++*hits) instead of calling the callee
bool InstallCallKeyOverride(uint8_t* p, const char* site, volatile uint64_t* cell, volatile LONG* hits, const char** why);
#endif  // BR_SOULCORE

// ---- features ----
namespace keepgear {
void Install();  // veto the inventory-strip script natives during a mod arena trip ([Rematch] KeepGearInArenas, default 1)
void Tick();     // per frame: trip bookkeeping + reserve safety net
}  // namespace keepgear
namespace bosslog {
void Register(bool boss, bool rm, bool inv);  // handlers; installed by main
#if BR_SOULCORE
void TenshinReq();                             // game-thread request id 0x4E via fc1a20 (ally #47009)
void TenshinMove(uint32_t v);                  // game 0x66C4A8(state, id, 0, 0.0f) once on the next input state
void TenshinSetForm(uint32_t v);               // game SetForm 74C2FC+74C128 with this id before the go bit (0 = off)
void TenshinLoad(uint32_t form, char* out, size_t n);  // ally #47612: 3F9C10 pack load per form (0 = all), reports [entry+2C8]
void TenshinPreload(uint32_t id, bool request, char* out, size_t n);  // ally #47587: request the body pack load (1A8B990) and report [entry+2C8]; id 0 = all 17 forms
void TenshinSlots(uint64_t ext, char* out, size_t n);  // dump the 0x11 equipped-gear slot words (ext+0x590 via F65D8) + form[+58] via the itemdef lookup F4DBC
void TenshinBody(int m);                       // 0 off, 1 log body slot state, 2 +zero B440, 3 +set slot A0=1
void TenshinForm(uint32_t v);                  // [state+0xA68] value written before the go bit (0 = none)
void TenshinGo();                              // next 0x2E6C34 call gets input bit 0xE (NIOH_TENSHIN)
bool FormKeyInstall();                         // [Spirit] FormKey: spirit-spawn + input-state hooks and the 0x11793D0 key override (idempotent)
void FormKeyCmd(const char* line, char* reply, size_t n);  // `rm spirit formkey on [hex]|off|status`
void FormKeySealNote(uint64_t chr, uint32_t motion, float dist);  // #54190: seal 65A8A8 spawn chr near the player
void FormKeySealDesc(uint32_t id);  // #54190: desc[0] at the 65A8A8 entry
// human #58117: Soul core tuning menu: which 0 SealExitRevealMs, 1 SealExitSmokeFwd, 2 SealExitSmokeSide, 3 SealExitSmokeRepeatMs, 4 FormHideDelayMs,
// 5 SealSpeed, 6 SealTailSpeed. dir 0 = read, +-1 = one step (live + saved to [Spirit]); *live false = saved only, next launch.
double SoulTune(int which, int dir, bool* live); // dir2 = shipped-default reset
int SealBodyOpacityMenu(int dir); // #177762 yokai body. 0 = read, +-1 = 10% step, 2 = 80. Live + [Spirit] SealBodyOpacity.
void SoulTuneReset();
void FormCoreReset();
// human #61869: Player settings 'Soul core transformations' ([Spirit] SoulCoreForms). OFF = the game's own soul cores (no new form, gate
// patch / speed / orb / FormSlot0 / FormKey hooks pass through); a form already up ends normally. dir 0 flips, +-1 sets; saved.
bool SoulCoreForms(bool* hooked);
bool SoulCoreFormsSet(int dir, bool* formUp);
int FormCoreChrOf(const uint16_t* items, int n, uint32_t* chr);  // human #143767: yokai (seal +0x54 spawn chr) per core item, 0 unknown; returns mapped count
int FormCoreSeen(uint32_t* ids, int* dirs, int max);  // id 0 unknown seal; flags 1 L / 2 D / 4 Yang1 / 8 Yang2; 0 history
bool FormCoreTransforms(uint32_t id);
bool FormCoreToggle(uint32_t id);
bool FormCorePendingTransforms(int dir);
bool FormCorePendingSet(int dir, bool transforms);
int FormCoreMapCopy(uint16_t* items, uint32_t* chrs, int cap);  // TASK #138870: item -> yokai map from the game tables; full count, -1 not built
int FormCoreCallGet(uint32_t id);            // TASK #136197: SC_CALL_* (mod/shared/soul_core_api.h)
int FormCoreCallSet(uint32_t id, int call);  // returns the call now in effect; saved [Spirit] FormCoreCalls
bool FormCoreEquippedIds(uint32_t out[2]);  // TASK #137000: Yang 1 / Yang 2 yokai ids (0 = empty or unknown); false = equipment not read yet
int SurveyCoreRecord(unsigned item, uint32_t* count, int* total);  // TASK #140431: records of this item id in the core count table (-1 unreadable)
int SurveyCoreRecordList(char* out, int cap);  // TASK #140431: "slot:id:count" of the live soul core use records
bool FormCoreMoved(uint32_t id);            // TASK #137000: this core's yokai has steered (FormSteerTick armed) at least once; saved [Spirit] FormCoresMoved
#endif  // BR_SOULCORE
}
namespace fight {  // FIGHT group state (always registered when any feature needs it)
extern volatile LONG g_fights;          // BossBattleMode starts this session
extern volatile LONG g_active;          // inside BossBattleMode .. End
extern volatile LONG g_ends;            // BossBattleModeEnd calls this session (the script's own end = the win; Boss Rush)
// placements created in the 60 s before the last BossBattleMode start (" id id ..."), copied under a lock
void LastFightPlacements(char* buf, size_t n);
void ForceEnd(const char* why);
bool CloseBossMode(const char* why);  // #107117: boss mode ended outside BossBattleModeEnd; clears the fight flag and the open state
bool BossModeOpen();
void ConfirmNativeWin(uint32_t mission);
double Now();
}
namespace training {
// Copied read-only evidence; no native readiness or mutation API.
struct EntryCounts { uint64_t create, begin, end, pumps; };
struct MissionSnapshot {
    uint64_t sequence = 0, monotonicMs = 0, missionEpoch = 0;
    uint32_t mission = 0, retry = 0;
    bool missionValid = false, retryValid = false;
    bool missionGap = false; // unknown/skipped samples through first recovery
    uint64_t publicationLosses = 0; // sampled loss total; later losses may be absent
    int32_t playMode = 0;
    uint8_t loading = 0, connection = 0;
    bool loadingValid = false, playModeValid = false, connectionValid = false;
    bool loadingGap = false, playModeGap = false, connectionGap = false;
    // Observed raw changes/recovery boundaries, never native attempts/session IDs.
    uint64_t loadGeneration = 0, sessionGeneration = 0;
    bool sessionValid = false, sessionGap = false;
};
enum class EntryKind : uint8_t { Create, Begin, End };
struct EntryEvent {
    uint64_t sequence = 0, monotonicMs = 0;
    EntryKind kind = EntryKind::Create;
    MissionSnapshot observation; // cached before entry; age/validity remain explicit
};
struct EventLossCounts { uint64_t contention, capacity; };
size_t Events(EntryEvent* out, size_t capacity); // retained oldest-first copy, no drain
EventLossCounts EventLosses(); // independent totals; not native event loss
bool Prepare();
void SetPumpLive(bool installed);
void Pump();
bool Live();
EntryCounts Counts();  // independent atomic totals, not a coherent session snapshot
bool Snapshot(MissionSnapshot& out); // cached copy only; false before publication/when off
uint64_t SnapshotLosses(); // contended pump publications; not native event loss
}
namespace rematch {
bool Prepare();  // reads [Rematch], loads catalogue/entry hooks; not pump-live
void SetPumpLive(bool installed);  // Init publishes pump installation outcome
void Pump();  // shared dispatcher callback; no work until successfully prepared + live
bool Live();
bool PlayerExists();  // PlayerCharacterGet(0) != 0 (any thread; gamerva Verify waits for it)
void NoteNativeWin();  // the running native fight's boss mode ended / mission cleared: a won Fight now attempt may retire at the gate
void NoteWavesEnd();   // unmatched BossBattleModeEnd on a waves row: that end is the win
// Report fight list. 1 Boss Match, 2 Practice, 3 a story boss. Name is the catalogue row, or "".
int FightLogMode();
const char* FightLogName();
const char* FightLogId();
const char* NameForPlacement(uint32_t id);
// UI model: one UI worker only. The in-game renderer uses the snapshot/action ABI.
struct UiRow {
    char text[112];
    uint32_t color;
    bool sel;
};
int UiFill(UiRow* rows, int cap, char* footer, size_t nf);
void UiMove(int dir);
struct CoverInfo { uint64_t token, deadline; uint32_t phase; char reason[160]; };
bool UiActHosted();
bool UiTakeHostMenu();   // #38077: true while the hosted 'Mod menu' row asked the host to show its own first page
void UiClearHostMenu();
bool UiTestFight(const char* id,uint64_t& token,char* reason,size_t n); // UI-worker only, opt-in test caller
bool CoverSnapshot(CoverInfo& out);
void CoverPresented(uint64_t token);
void CoverCancel(uint64_t token);
bool UiAct();   // A; enter child, confirm existing action; true = close
bool UiBack();  // B; cancel confirmation, then parent; true = close at root
void UiOpen();
void UiOpenAt(int which, bool resume = false);  // user #13223: 1 = Boss Rematch page, 2 = Practice page, as the base page (Back closes to the host menu)
void SoulPairTick(bool next, bool prev, bool flag);  // human #135018: F2 next / Shift+F2 previous soul core pair, F6 flag
void TitleWatchdog();  // #79955: UI worker poll, idles a stale rematch state at the title
void RushTick();  // Boss Rush: UI worker poll (~33 ms), drives a running run (menu/boss_rush_menu.h)
void RushSetMenuOpen(bool open);  // 2.0.16-test11: the mod menu is open (the end card's A is then the menu's)
bool WavesGateLive();  // #78735: a Waves row is live, so our gate owns the scroll's end object
void UiMoveListPage(int page);  // user 2026-12-23 v2: Shift + M 'Move list' page (menu/move_list_menu.h), UI worker only
int MoveListTakeReq();  // the page + 1 Nioh3BossRematch_OpenMoveList asked for, 0 = none (consumes it)
void MoveListRequest(int page);
bool MoveListShown();  // the Move list page was on screen in the last 500 ms
void UiGatePage();  // user #6789: the arena Return gate's 2-option page (Return to where I was / Fight again)
void UiChange(int dir);  // Left/Right: edit only a selected startup preference
void UiSettingsPrepare();  // overlay initialization only; no game hooks
bool Toast(char* buf, size_t n, uint32_t& color);
int ScOverlayLines(char (*lines)[64], uint32_t* colors, int max);  // TASK #137000: soul core overlay, 0 = hide
void ScOverlayLook(int* v);  // TASK #137007: 8 ints: size %, x / y per-mille, opacity %, box, colors, font, panel COLORREF
void SoulCallKeyTick(bool f3, bool f4, bool shift);  // TASK #141276: F3 / F4 step Yang 1 / 2 Summon -> Transform -> Fast summon; with Shift, the other way
// pipe commands (remote.cpp): returns the reply text
void Command(const char* line, char* reply, size_t n);
#if BR_SOULCORE
void SpiritSpawnNote(uint64_t state, uint32_t motion);  // #54000: MotionReq from 65ADA6 (chr spawn 65A8A8)
#endif  // BR_SOULCORE
}
namespace ui {
void HostedFightCommand(const char* row,char* reply,size_t n);
bool Start();  // overlay window + input (XInputGetState IAT hook for the gesture / masking)
}
namespace remote {
bool Start();  // \\.\pipe\nioh3bossrematch ([Remote] Pipe = 1)
}

}  // namespace addon
