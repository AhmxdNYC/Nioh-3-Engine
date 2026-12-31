// forms.cpp - Nioh3SoulCores: the soul core forms (Transform / Fast summon), moved from Boss Rematch's bosslog.cpp (tools plan S25).
// One translation unit: the forms_*.inc parts are the moved text, unchanged but for names (Nioh3SoulCores_* exports, PSkip owner
// "SoulCores", Nioh3SoulCores.ini). Every site is found by byte pattern (sc_sites_gen.h / sc_rvas_gen.h), no build gates (rule 5);
// every patch claims its bytes in the Core ledger first (sc_hooks.cpp). The game-thread work runs from the hooks themselves, as before.
#include "sc_addon.h"
#include "sc_game_rvas.h"
#include "../shared/pattern_skip.h"
#include "seal_use_gate.h"
#include "press_queue.h"
#include "form_tab_chord.h"  // GH #332
#include "../soul_cores/form_core_equipment.h"
#include "seal_data_hits.h"
#include "second_press.h"
#include "sc_menu.h"  // ScGlowPut
#include "steer_wall.h"  // TASK #141407
#include "speed_site.h"
#include "../shared/soul_camera_vertical.h"
#include "../shared/soul_core_api.h"  // the sc_* rules, compiled into this DLL (no ScLogic table any more)
#include "../shared/hit_owner.h"  // TASK #142938
#include "../n3engine/src/core_api.h"
#include "../shared/abi/menustate_abi.h"  // PickMenuGate
#include "../common/game_menu.h"         // PickMenuGate
#include "../shared/abi/soulcores_abi.h"
#include "../common/tool_bind.h"  // N3ToolGet: the GameState tool (forms_steer.inc)
#include "../shared/abi/gamestate_abi.h"
#include "../shared/session_ctx.h"
#include "spirit_upgrade.h"

#include <intrin.h>
#include <tlhelp32.h>
#include "../shared/codepatch.h"  // FreezeGuard

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <map>
#include <set>
#include <cmath>
#include <algorithm>
#include <new>
#include "../controller_features.h"  // human 2026-12-13 [General] ControllerFeatures

extern "C" { int ScDmgGet(int which); int ScDmgSet(int which, int pct); }  // soul_damage_game.h: 0 summons, 1 transformations
namespace addon {
const Nioh3CoreApi* ScCore();  // sc_base.cpp (sc_menu.h): the Core table (ctx writes / reads)
namespace bosslog {
void ScActorFormTick();  // forms_api.inc: a live soul-core yokai seen in a form becomes a form yokai
namespace {

// ---- the few bosslog.cpp helpers the form code reads (Boss Rematch keeps its own copies for its logs) ----
uintptr_t g_imgEnd = 0;
uintptr_t g_base = 0;
// g_base + rva for rva = Grva(0x...) of a game function / global; 0 when rva is 0 (not found on this build)
static uintptr_t GFn(uint32_t rva, const char* what) {
    if (rva) return g_base + rva;
    if (what) PSkip_Off("SoulCores", what, nullptr);
    return 0;
}
double Now() { return fight::Now(); }
uint64_t Qpc() {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    return (uint64_t)q.QuadPart;
}
double g_qpcSec = 0;
uintptr_t G_INV = 0, G_DATA = 0;  // sites g:Inventory, g:DataDb (0 = unresolved: every read fails cleanly)
bool Plaus(uint64_t a) { return a >= 0x10000 && a < 0x00007FFFFFFFFFFFull; }
uint64_t CallerRva(const uint64_t* sp) {
    uint64_t r = 0;
    return Rd((uint64_t)sp, r) ? r - g_base : 0;
}
uint64_t StackArg(const uint64_t* sp, int i) {
    uint64_t r = 0;
    Rd((uint64_t)(sp + i), r);
    return r;
}
uint64_t InvBase() {
    uint64_t a = 0, b = 0;
    if (Rd(G_INV, a) && a && Rd(a, b)) return b;
    return 0;
}
// Per-second line cap of a log hook: Over(second, cap) is true once `cap` calls came in the same whole second (a new second resets).
struct PerSecCap {
    std::atomic<int64_t> sec{-1};
    std::atomic<int> in{0};
    bool Over(int64_t s, int cap) {
        if (sec.exchange(s) != s) in.store(0);
        return in.fetch_add(1) >= cap;
    }
};
uint32_t FnStart(uint64_t addr) {  // primary function start RVA of a code address (follows chained unwind info), 0 = none
    __try {
        DWORD64 ib = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(addr, &ib, nullptr);
        for (int k = 0; rf && k < 8; ++k) {
            const uint8_t* ui = (const uint8_t*)(ib + rf->UnwindData);
            if (!((ui[0] >> 3) & 4)) return ib == g_base ? rf->BeginAddress : 0;  // UNW_FLAG_CHAININFO
            rf = (PRUNTIME_FUNCTION)(ui + 4 + ((ui[2] + 1) & ~1) * 2);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}
bool LooksLikeRet(uint64_t v) {  // v is in the image and the bytes before it are a call
    if (v < g_base + 0x1000 || v >= g_imgEnd) return false;
    uint8_t b[7] = {};
    if (!Copy(b, v - 7, 7)) return false;
    return b[2] == 0xE8                                       // call rel32
           || (b[5] == 0xFF && (b[6] & 0xF8) == 0xD0)         // call reg
           || (b[4] == 0xFF && (b[5] & 0xF8) == 0x50)         // call [reg+d8]
           || (b[1] == 0xFF && (b[2] == 0x15 || (b[2] & 0xF8) == 0x90));  // call [rip+d32] / [reg+d32]
}

// forms_second_press.inc, asked by the files before it. All of it says "no" while [SecondPress] On = 0 (the default) and no yokai is out alone.
std::atomic<bool> g_spOn{false};
std::atomic<uint64_t> g_spRel{0}, g_spRelReq{0};  // the yokai the player jumped out of; the same, asked for at the press
std::atomic<uint64_t> g_spRateWho{0};  // the actor whose way to the last hit is slowed now, and its speed (1 = its own)
std::atomic<float> g_spRate{1.f};
std::atomic<int> g_spTestHeld{0};  // the check over all cores: a d-pad press of its own (1 left)
std::atomic<int> g_spPadBits{0}, g_spDmgPct{0};
std::atomic<ULONGLONG> g_spPadSeen{0}, g_spPadT0{0}, g_spDmgUntil{0};
bool SpPress(int held, double now);
bool SpTakeRelease(uint64_t seal);
void SpAloneTick(double now);
void SpTick(double now);
void SpCapBody(uint64_t chr);
void SpPadHold(WORD* buttons);
#include "forms_probes.inc"
#include "forms_formkey.inc"
#include "forms_face.inc"
#include "forms_steer.inc"
#include "forms_body.inc"
#include "forms_air.inc"
#include "forms_hide4.inc"
#include "forms_hits.inc"
#include "forms_seal_end.inc"
#include "forms_camera.inc"
#include "forms_second_press.inc"

}  // namespace

// PlayerCharacterGet(0) for the pipe commands (sc_commands.cpp): [[g:PlayerTab] + slot 0 offset read from the game's own code]
uint64_t PlayerChrForCommands() {
    if (!G_PTAB) G_PTAB = Site("g:PlayerTab");
    return FkPlayer();
}

#include "forms_api.inc"
#include "forms_ini.inc"

// the soul core hooks: entry probes (InvLog / Body / FormKey need MotionReq + 65A8A8) and the Probes-gated log hooks
static void RegisterInvHooks() {
    OnEntry("EffectCreate", &HkSc<0>);
    OnEntry("ScProbe_1320F2C", &HkSc<1>);
    OnEntry("ScProbe_23CBF9C", &HkSc<2>);
    OnEntry("ScProbe_GSpiritReq", &HkSc<3>);
    OnEntry("ScProbe_GSpiritWork", &HkSc<4>);
    OnEntry("ScProbe_AsyncLoad", &HkSc<5>);
    OnEntry("ScProbe_MotionReq", &HkSc<6>);
    // pc #56435: the log-only probes cost FPS (~100 log lines/s); [Spirit] Probes=1 installs them, 0 (default) leaves them out entirely
    if (g_scProbes.load()) OnEntry("ScProbe_TenshinInput", &HkTenshinInput);
    if (g_scProbes.load()) OnEntry("ScProbe_786C84", &HkTenshinReq);
    if (g_scProbes.load()) {  // #anybuild: the call at 74C27F must still be `call F4DBC` (item def lookup), both by pattern, before it is retargeted
        void* o = nullptr; const char* w = nullptr;
        const uint64_t at = GameAt(Grva(0x74C27F)), callee = GameAt(Grva(0xF4DBC));
        uint8_t b[5] = {};
        int32_t rel = 0;
        if (at && callee && Copy(b, at, 5)) memcpy(&rel, b + 1, 4);
        if (!at || !callee || b[0] != 0xE8 || at + 5 + rel != callee) { w = "call +74C27F -> F4DBC not found on this build"; PSkip_Off("SoulCores", "TenshinForm itemdef probe (call guard)", nullptr); }
        else if (InstallCallRetargetAt((uint8_t*)at, "call:RefreshFormItemDef", (void*)&HkItemDefForm, &o, &w)) g_itemDefOrig = (void* (*)(void*, uint64_t))o;
        if (!g_itemDefOrig) Log("TenshinForm: itemdef hook failed: %s", w ? w : "?");
    }
    if (g_scProbes.load()) OnEntry("ScProbe_SpiritActive", &HkSpiritActive);
    OnEntry("SealProbe_65A8A8", &HkSeal<0>);  // functional: desc[0] for FormKey; its log part is Probes-gated
    if (g_scProbes.load()) {
        OnEntry("ScProbe_B611BC", &HkCoreProbe<0>);
        OnEntry("ScProbe_29EF38", &HkCoreProbe<1>);
        OnEntry("SealProbe_68157C", &HkSeal<1>);
        OnEntry("SealProbe_5BA648", &HkSeal<2>);
        OnEntry("SealProbe_322468", &HkSeal<3>);
        OnEntry("SealProbe_3203EC", &HkSeal<4>);
        OnEntry("SealProbe_3578E0", &HkChrCreated);
    }
}

// Boss Rematch's Register + InitFeatures, soul core part (S25). inv = [Debug] InvLog, [Spirit] Body or [Spirit] FormKey.
static void RegisterForms(bool inv) {
    g_base = g_img.base;
    g_imgEnd = g_img.end;
    g_scProbes.store(IniInt(L"Spirit", L"Probes", 0));
    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    g_qpcSec = 1.0 / (double)fq.QuadPart;
    G_INV = Site("g:Inventory");
    G_DATA = Site("g:DataDb");
    RegisterSpiritIni();
    if (inv) RegisterInvHooks();
}

}  // namespace bosslog

namespace {
DWORD WINAPI FormsInit(void*) {
    const DWORD t0 = GetTickCount();
    const codeready::Result code = WaitDecrypted();
    if (const DWORD ms = GetTickCount() - t0; code.All())
        Log("code ready %lu ms after start", ms);
    else
        Log("code did not reach a known state within %lu ms (%d of %d check spots found: %s) - resolving anyway (every site is still pattern-checked)",
            ms, code.found, codeready::kSpotN, code.Why());
    ResolveAll();
    gamerva::ResolveAs(kComputeMotionSpeedFn, speedsite::kHeadlessPattern);  // the Combat tool may have hooked its head before us
    // Before any [Spirit] FormKey / SoulCoreForms read: a 1.7.90 ini has no SoulCoreForms key.
    if (const int n = UpgradeAbsentSoulCoreForms(IniPath()))
        Log("pre-1.8 ini: SoulCoreForms was absent; wrote FormKey=1 AttackCancel=1 FormHide=4 SealIdleLog=0 SoulCoreForms=1 (%d keys). Other values kept.", n);
    const bool inv = IniInt(L"Debug", L"InvLog", 0) != 0 || IniInt(L"Spirit", L"Body", 0) != 0 ||
                     IniInt(L"Spirit", L"FormKey", 0) != 0;  // #54190: FormKey needs MotionReq + 65A8A8; #54000: the body copy runs from the SC hooks
    bosslog::RegisterForms(inv);
    if (inv) {
        const char* why = nullptr;
        if (InstallGroup("SC", &why)) Log("Forms: group SC installed");
        else Log("Forms: group SC OFF - %s", why ? why : "?");
    }
    if (IniInt(L"Spirit", L"FormKey", 0)) bosslog::FormKeyInstall();  // own switch: installs its SC hooks even without the probes
    // gamerva Verify once the player exists (globals live by then); logs "game RVAs ..."
    if (HANDLE t = CreateThread(nullptr, 0, [](void*) -> DWORD {
            for (int i = 0; i < 600; ++i) {
                uint64_t pt = 0, pl = 0;
                const uintptr_t tab = Site("g:PlayerTab");
                if (tab && Rd(tab, pt) && pt && Rd(pt + gamerva::g_playerSlot0Off, pl) && pl) break;
                Sleep(1000);
            }
            gamerva::Verify();
            return 0;
        }, nullptr, 0, nullptr)) CloseHandle(t);
    Log("forms ready (%lu ms): InvLog/Body/FormKey hooks %s", GetTickCount() - t0, inv ? "on" : "off");
    return 0;
}
}  // namespace

void ScFormsStart() {
    if (const char* why = N3GameStateStart("SoulCores"))  // held from the start: PickMenuGate asks on a d-pad press
        Log("FormCore: %s: a d-pad press in a game menu counts as a soul core press", why);
    if (HANDLE t = CreateThread(nullptr, 0, FormsInit, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace addon

// "soulcores" service (shared/abi/soulcores_abi.h): what the Style Meter and Camera Customization read. soulcores.cpp publishes it.
extern "C" const N3SoulCoresSvc* ScServiceTable(void) {
    using namespace addon;
    static const N3SoulCoresSvc t = {N3_SVC_HDR(N3SoulCoresSvc, N3_SOULCORES_SVC_VERSION), &bosslog::FormUseTick, &bosslog::SoulCameraSession,
                                     &bosslog::SoulCameraTarget, &bosslog::SoulCameraScale};
    return &t;
}

// ---- soul core API exports (mod/shared/soul_core_api.h). S25 / S29: were Nioh3BossRematch_SoulCore*. ----
namespace addon {
// TASK #136197: soul core API exports (mod/shared/soul_core_api.h).
// soul_damage_game.h (this DLL only): the second press of a transformation core
extern "C" int ScSecondPressKiPct(void) { return bosslog::SpKiPct(); }
extern "C" void ScSecondPressSeen(uint64_t attacker, int before, int after) { bosslog::SpHitSeen(attacker, before, after); }
extern "C" int ScSecondPressOn(void) { return bosslog::SpHooked(); }
extern "C" int ScSecondPressPct(uint64_t attacker, int raw) { return bosslog::SpHitPct(attacker, raw); }
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreApiVersion(void) { return SC_API_VERSION; }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreCallCount(void) { return SC_CALL_N; }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) const char* Nioh3SoulCores_SoulCoreCallName(int call) { return sc_call_name(call); }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreDetected(uint32_t* ids, int max) {  // offered to others: soul_core_api.h
    if (!ids || max <= 0) return 0;
    uint32_t tmp[32]; int dirs[32];
    const int n = bosslog::FormCoreSeen(tmp, dirs, max < 32 ? max : 32);
    int k = 0;
    for (int i = 0; i < n; ++i) if (tmp[i]) ids[k++] = tmp[i];  // id 0 = a seal not identified yet, not a core
    return k;
}
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreCallGet(uint32_t id) { return bosslog::FormCoreCallGet(id); }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreCallSet(uint32_t id, int call) { return bosslog::FormCoreCallSet(id, call); }  // offered to others: soul_core_api.h
// TASK #136492 (human #136487): one move sensitivity for every Transform moveable core ([Spirit] FormSteerMove, menu row Move sensitivity).
// TASK #136492: 1 = chr is a soul-core yokai seen in the last 60 s, 2 = seen in a form (soul_damage_game.h asks per hit).
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreActorIs(uint64_t chr) { return bosslog::ScActorIs(chr); }  // offered to others: soul_core_api.h
// Soul core damage % of the summons (soul_damage_game.h, the first of the two rows on the tab)
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreDamageGet(void) { return ScDmgGet(0); }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreDamageSet(int pct) { return ScDmgSet(0, pct); }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreMoveSensGet(void) { return (int)bosslog::SoulTune(20, 0, nullptr); }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreMoveSensSet(int x) {  // offered to others: soul_core_api.h
    const int want = sc_move_sens_clamp(x);
    int v = (int)bosslog::SoulTune(20, 0, nullptr);
    for (int i = 0; i < SC_MOVE_SENS_MAX && v != want; ++i) v = (int)bosslog::SoulTune(20, want > v ? 1 : -1, nullptr);  // same path as the menu row (live + ini)
    return v;
}
// TASK #136502 (API 3): Fast summon yokai speed x10, 0 = same as Transform speed.
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreFastSpeedGet(void) { return (int)std::lround(bosslog::SoulTune(21, 0, nullptr) * 10); }  // offered to others: soul_core_api.h
extern "C" __declspec(dllexport) int Nioh3SoulCores_SoulCoreFastSpeedSet(int x10) {  // offered to others: soul_core_api.h
    const int want = sc_fast_speed_clamp(x10);
    int v = Nioh3SoulCores_SoulCoreFastSpeedGet();
    for (int i = 0; i < 32 && v != want; ++i) v = (int)std::lround(bosslog::SoulTune(21, want > v ? 1 : -1, nullptr) * 10);  // menu path (live + ini)
    return v;
}
}  // namespace addon
