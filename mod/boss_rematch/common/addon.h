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

#define ADDON_VERSION "1.6.0"

namespace codeready {
struct Result;  // shared/code_ready.h
}

namespace addon {

// ---- log (Nioh3BossRematch.log next to the ASI) ----
void Log(const char* fmt, ...);
const wchar_t* IniPath();
const wchar_t* ModDir();  // with trailing backslash
// Data file `name`: beside this module when it is there, else in the game root (layout 1 / not yet moved by the installer), else beside this module. TASK #197037
std::wstring DataPath(const wchar_t* name);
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
codeready::Result WaitDecrypted(uint32_t giveUpMs);  // until the game code is decrypted; before ResolveAll
int SiteIndex(const char* name);  // table index of a site by name, -1 = unknown
// hook prologue length of a resolved site on this build; the prologue starts at byte *offset of *pattern
unsigned SiteHead(int i, const char** pattern, unsigned* offset);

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

// ---- features ----
void LootClearEnsureTick();  // loot_clear.cpp: Core game-thread tick that clears dropped loot when training.retry changes (shared/gate_ctx.h)
namespace keepgear {
void Install();  // log new items that reach the inventory during a mod arena trip (the gear protection itself is the Trips tool's)
void Tick();     // per frame: trip bookkeeping
}  // namespace keepgear
namespace bosslog {
void Register(bool boss, bool rm, bool inv);  // handlers; installed by main
}
namespace fight {  // FIGHT group state (always registered when any feature needs it)
extern volatile LONG g_fights;          // BossBattleMode starts this session
extern volatile LONG g_active;          // inside BossBattleMode .. End
extern volatile LONG g_ends;            // BossBattleModeEnd calls this session (the script's own end = the win)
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
void LogPartners();  // Init's thread, last: one line for each of Training / the Trips tool that is not there once every mod had time to load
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
const char* UiTakeGoto();  // F-tr: a cross-tab jump row (the Return gate's Training rows) asked the host to open this service's tab
                           // ("page.Training"); returns it once and clears it, nullptr = none. The page adapter sets N3PG_F_GOTO + CLOSE_REQ.
bool UiTestFight(const char* id,uint64_t& token,char* reason,size_t n); // UI-worker only, opt-in test caller
bool CoverSnapshot(CoverInfo& out);
void CoverPresented(uint64_t token);
void CoverCancel(uint64_t token);
bool UiAct();   // A; enter child, confirm existing action; true = close
bool UiBack();  // B; cancel confirmation, then parent; true = close at root
void UiOpen();
void UiOpenAt(int which, bool resume = false);  // user #13223: 1 = Boss Rematch page, 2 = Practice page, as the base page (Back closes to the host menu)
void TitleWatchdog();  // #79955: UI worker poll, idles a stale rematch state at the title
bool WavesGateLive();  // #78735: a Waves row is live, so our gate owns the scroll's end object
bool FightRowLesson();  // the current fight row is a lesson row (ctx fight.lesson, shared/gate_ctx.h: Training's lesson line)
void UiGatePage();  // user #6789: the arena Return gate's 2-option page (Return to where I was / Fight again)
void UiChange(int dir);  // Left/Right: edit only a selected startup preference
void UiSettingsPrepare();  // overlay initialization only; no game hooks
bool Toast(char* buf, size_t n, uint32_t& color);
// pipe commands (remote.cpp): returns the reply text
void Command(const char* line, char* reply, size_t n);
}
namespace ui {
void GateCtxTick();  // ui.cpp: the shared/gate_ctx.h beats and the Return gate use counter (UI worker)
void HostedFightCommand(const char* row,char* reply,size_t n);
bool Start();  // overlay window + input (XInputGetState IAT hook for the gesture / masking)
void SetMenuKeys(const wchar_t* hotkey, int gesture);  // B8: [Menu] Hotkey / PadGesture live (nullptr / -1 = unchanged)
}
namespace remote {
bool Start();  // \\.\pipe\nioh3bossrematch ([Remote] Pipe = 1)
}

}  // namespace addon
