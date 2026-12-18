// Nioh3SoulCores.dll (TASK #195806).
// Swap bodies, soul-core logic and the tuning menu. The loader loads this before BossRematch and Training.
// Training and BossRematch resolve the table. They do not link us.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <atomic>
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#include "../common/mod_base.h"
#include "../shared/sc_abi.h"

static ScTrainHost g_train;
static void (*const ScFileLog)(const char*, ...) = Log;
static void (*g_tr_log)(const char*, ...) = 0;

#undef Log
#define Log(...) do { if (g_tr_log) g_tr_log(__VA_ARGS__); } while (0)

#define N3T_API static
#include "../common/game_read.h"
#include "../soul_cores/soul_core_swap_game.h"
#undef N3T_API
#undef Log

#include "../shared/soul_core_api.h"
#include "../boss_rematch/sc_menu_host.h"

static ScMenuHost g_mh;
static int* g_sc_sel;
static char* g_sc_msg;
static int* g_sc_confirm;

struct ScMenuFns {
    int (*sct_change)(int, int);
    int (*sct_row_text)(int, int, const char*, char*, size_t, uint32_t*);
    const char* (*sct_footer)(int);
    void (*pair_tick)(int, int, int);
    const char* (*list_title)(void);
    int (*list_ids)(int*, int);
    int (*eq_row_ids)(int*, int);
    int (*core_row_count)(void);
    int (*overlay_on)(void);
    const char* (*overlay_tag)(uint32_t, int);
    int (*ov_get)(int);
    void (*ov_page_reset)(void);
    int (*core_name)(unsigned, char*, int);
    unsigned (*slot_item)(int);
    void (*call_key)(int, int);
    const uint32_t* (*ov_theme)(int);
};
static ScMenuFns g_mf;

namespace addon {
static void Log(const char* fmt, ...) {
    char b[1400];
    va_list ap; va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (g_mh.log) g_mh.log(b);
}
static const wchar_t* IniPath() { return g_mh.ini_path ? g_mh.ini_path() : L""; }
static int IniInt(const wchar_t* sec, const wchar_t* key, int def) { return g_mh.ini_int ? g_mh.ini_int(sec, key, def) : def; }

namespace bosslog {
static double SoulTune(int which, int dir, bool* live) { return g_mh.soul_tune ? g_mh.soul_tune(which, dir, live) : 0; }
static int SealBodyOpacityMenu(int dir) { return g_mh.seal_body_opacity ? g_mh.seal_body_opacity(dir) : 0; }
static bool SoulCoreForms(bool* hooked) { return g_mh.soul_core_forms ? g_mh.soul_core_forms(hooked) : false; }
static bool SoulCoreFormsSet(int dir, bool* formUp) { return g_mh.soul_core_forms_set ? g_mh.soul_core_forms_set(dir, formUp) : false; }
static int FormCoreChrOf(const uint16_t* items, int n, uint32_t* chr) { return g_mh.form_core_chr_of ? g_mh.form_core_chr_of(items, n, chr) : 0; }
static int FormCoreSeen(uint32_t* ids, int* dirs, int max) { return g_mh.form_core_seen ? g_mh.form_core_seen(ids, dirs, max) : 0; }
static bool FormCorePendingTransforms(int dir) { return g_mh.form_core_pending ? g_mh.form_core_pending(dir) : false; }
static bool FormCorePendingSet(int dir, bool transforms) { return g_mh.form_core_pending_set ? g_mh.form_core_pending_set(dir, transforms) : false; }
static int FormCoreCallGet(uint32_t id) { return g_mh.form_core_call_get ? g_mh.form_core_call_get(id) : -1; }
static int FormCoreCallSet(uint32_t id, int call) { return g_mh.form_core_call_set ? g_mh.form_core_call_set(id, call) : call; }
static bool FormCoreEquippedIds(uint32_t out[2]) { return g_mh.form_core_equipped ? g_mh.form_core_equipped(out) : false; }
static bool FormCoreMoved(uint32_t id) { return g_mh.form_core_moved ? g_mh.form_core_moved(id) : false; }
}

namespace rematch {
static void ToastF(unsigned color, unsigned long long ms, const char* fmt, ...) {
    char b[512];
    va_list ap; va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (g_mh.toast) g_mh.toast(color, ms, b);
}
static void* TrainingExport(const char* name) { return g_mh.training_export ? g_mh.training_export(name) : 0; }
static void Command(const char* line, char* reply, size_t n) { if (g_mh.command) g_mh.command(line, reply, n); }
static unsigned long long Ms() { return g_mh.ms ? g_mh.ms() : 0; }

namespace {
constexpr uint32_t cWhite = 0xFFFFFF, cGray = 0xB4B4B4, cDim = 0x7A7A7A, cGreen = 0x6CFF6C, cYellow = 0x40E6FF, cOrange = 0x3C8CFF, cCyan = 0xFFE08C, cRed = 0x5050FF;
static void EnterPage(int page) { if (g_mh.enter_page) g_mh.enter_page(page); }
struct ScUiShim { int Enter(int page, int sel) { return g_mh.ui_enter ? g_mh.ui_enter(page, sel) : 0; } };
static ScUiShim g_uiPages;

namespace rcore {
static inline const char* DlcLockRowName() { return "BUY DLC SUPPORT TEAM NINJA"; }
}
static const char* DlcLockCoreItem(int itemId) { return g_mh.dlc_lock_core_item ? g_mh.dlc_lock_core_item(itemId) : nullptr; }

#define g_sel (*g_sc_sel)
#define g_msg g_sc_msg
#define g_confirm (*g_sc_confirm)
#include "../soul_cores/soul_core_tuning_menu.h"
#undef g_sel
#undef g_msg
#undef g_confirm

struct ScMenuReg {
    ScMenuReg() {
        g_mf.sct_change = [](int item, int dir) { return SctChange(item, dir) ? 1 : 0; };
        g_mf.sct_row_text = [](int item, int sel, const char* mk, char* buf, size_t n, uint32_t* color) { return SctRowText(item, sel != 0, mk, buf, n, color) ? 1 : 0; };
        g_mf.sct_footer = [](int item) { return SctFooter(item); };
        g_mf.pair_tick = [](int next, int prev, int flag) { ScPairTickImpl(next != 0, prev != 0, flag != 0); };
        g_mf.list_title = []() { return ScListTitle(); };
        g_mf.list_ids = [](int* out, int cap) {
            uint16_t ids[256];
            int n = ScListOrder(ids, 256);
            if (n > cap) n = cap;
            for (int i = 0; i < n; ++i) out[i] = kItScListBase + i;
            return n;
        };
        g_mf.eq_row_ids = [](int* out, int cap) {
            int n = 0;
            if (n < cap) out[n++] = kItScOverlay;
            if (n < cap) out[n++] = kItScOvOpen;
            if (!TrainingExport("Nioh3Training_SoulCoreEquip")) return n;
            if (n < cap) out[n++] = kItScEqCore;
            if (n < cap) out[n++] = kItScEqYang2;
            return n;
        };
        g_mf.core_row_count = []() {
            uint32_t ids[kScCoreN]; int dirs[kScCoreN];
            return bosslog::FormCoreSeen(ids, dirs, kScCoreN);
        };
        g_mf.overlay_on = []() { return ScOverlayOn() ? 1 : 0; };
        g_mf.overlay_tag = [](uint32_t chr, int formsOn) { return ScOverlayTag(chr, formsOn != 0); };
        g_mf.ov_get = ScOvGet;
        g_mf.ov_page_reset = ScOvPageReset;
        g_mf.core_name = [](unsigned item, char* out, int cap) { return ScCoreName((uint16_t)item, out, cap) ? 1 : 0; };
        g_mf.slot_item = [](int y) { return (unsigned)ScSlotItem(y); };
        g_mf.call_key = [](int y, int back) { ScCallKey(y, back != 0); };
        g_mf.ov_theme = [](int theme) -> const uint32_t* {
            if (theme < 0 || theme > 2) theme = 0;
            return kScOvTheme[theme];
        };
    }
} g_sc_menu_reg;
}
}
}

static void ScClearReq(void) { InterlockedExchange(&g_scw_req, 0); }

static SoulCoresApi g_api;
static int g_api_ready;

static void FillApi(void) {
    g_api.abi = SC_API_VERSION;
    g_api.Tick = ScwTick;
    g_api.ClearReq = ScClearReq;
    g_api.LogName = ScnLogName;
    g_api.State = Nioh3Training_SoulCoreState;
    g_api.Equip = Nioh3Training_SoulCoreEquip;
    g_api.EquipResult = Nioh3Training_SoulCoreEquipResult;
    g_api.Catalog = Nioh3Training_SoulCoreCatalog;
    g_api.EquipItem = Nioh3Training_SoulCoreEquipItem;
    g_api.EquipItemYang = Nioh3Training_SoulCoreEquipItemYang;
    g_api.Name = Nioh3Training_SoulCoreName;
    g_api.NameCached = Nioh3Training_SoulCoreNameCached;
    g_api.call_name = sc_call_name;
    g_api.move_sens_clamp = sc_move_sens_clamp;
    g_api.call_valid = [](int c) { return sc_call_valid(c) ? 1 : 0; };
    g_api.call_forms = [](int c) { return sc_call_forms(c) ? 1 : 0; };
    g_api.call_norm = sc_call_norm;
    g_api.call_game_path = [](int c) { return sc_call_game_path(c) ? 1 : 0; };
    g_api.fast_speed_clamp = sc_fast_speed_clamp;
    g_api.fast_speed_mul = sc_fast_speed_mul;
    g_api.fast_phase_name = sc_fast_phase_name;
    g_api.fast_edge_clamp = sc_fast_edge_clamp;
    g_api.fast_pose_ms_clamp = sc_fast_pose_ms_clamp;
    g_api.fast_pose_mul = sc_fast_pose_mul;
    g_api.fast_pose_learn = sc_fast_pose_learn;
    g_api.fast_pose_tail_rate = sc_fast_pose_tail_rate;
    g_api.fast_phase_mul = sc_fast_phase_mul;
    g_api.fast_at_first = [](int a, int b, float c, int d, int e) { return sc_fast_at_first(a, b, c, d, e) ? 1 : 0; };
    g_api.fast_past_last = [](int a, int b, float c, int d) { return sc_fast_past_last(a, b, c, d) ? 1 : 0; };
    g_api.fast_chr_end = [](int dataOk, int bursts, int untimed, int spawns, int chainCut, int everHit, int liveBursts, int openNow, int pastLast) {
        return sc_fast_chr_end(dataOk != 0, bursts, untimed, spawns, chainCut != 0, everHit != 0, liveBursts, openNow != 0, pastLast != 0);
    };
    g_api.fast_start_arm = [](int certain, int actPos, int firstIdx, float frame, int firstStart, int leadFrames, int ageMs, int minAgeMs, float startMul) {
        return sc_fast_start_arm(certain != 0, actPos, firstIdx, frame, firstStart, leadFrames, ageMs, minAgeMs, startMul) ? 1 : 0;
    };
    g_api.fast_hit_counts = [](int usable, int actPos, int firstIdx, float frame, int firstStart, int leadFrames) {
        return sc_fast_hit_counts(usable != 0, actPos, firstIdx, frame, firstStart, leadFrames) ? 1 : 0;
    };
    g_api.fast_group_phase = [](int startOn, int msSinceArm, int startCapMs, int nDone, int nBlock, int openAny, int msSinceLastClose, int graceMs) {
        return sc_fast_group_phase(startOn != 0, msSinceArm, startCapMs, nDone, nBlock, openAny != 0, msSinceLastClose, graceMs);
    };
    g_api.fast_spawn_moving = [](float fFirst, float fNow, int msSinceAdvance, float minLead, int holdMs) {
        return sc_fast_spawn_moving(fFirst, fNow, msSinceAdvance, minLead, holdMs) ? 1 : 0;
    };
    g_api.fast_hit_tail = [](int actKind, int everHitAct, int lastEnd, float frame, int colliderOpen) {
        return sc_fast_hit_tail(actKind, everHitAct != 0, lastEnd, frame, colliderOpen != 0) ? 1 : 0;
    };
    g_api.fast_chr_phase = [](int dataOk, int actKind, int inSpawnAct, int everHitAct, int colliderOpen, int ageMs, int minAgeMs, int capMs, float startMul, float endMul, int holdEnd) {
        return sc_fast_chr_phase(dataOk != 0, actKind, inSpawnAct != 0, everHitAct != 0, colliderOpen != 0, ageMs, minAgeMs, capMs, startMul, endMul, holdEnd != 0);
    };
    g_api.call_step = sc_call_step;
    g_api.call_moveable = [](int explicitCall, int globalSteer) { return sc_call_moveable(explicitCall, globalSteer != 0) ? 1 : 0; };
    g_api.table_clear = sc_table_clear;
    g_api.table_get = sc_table_get;
    g_api.table_set = [](ScCallTable* t, uint32_t id, int call) { return sc_table_set(t, id, call) ? 1 : 0; };
    g_api.table_parse = sc_table_parse;
    g_api.vtab_clear = sc_vtab_clear;
    g_api.vtab_get = sc_vtab_get;
    g_api.vtab_set = [](ScValTable* t, uint32_t id, int v, int lo, int hi) { return sc_vtab_set(t, id, v, lo, hi) ? 1 : 0; };
    g_api.vtab_parse = sc_vtab_parse;
    g_api.vtab_format = sc_vtab_format;
    g_api.core_speed = sc_core_speed;
    g_api.table_format = sc_table_format;
    g_api.sct_change = g_mf.sct_change;
    g_api.sct_row_text = g_mf.sct_row_text;
    g_api.sct_footer = g_mf.sct_footer;
    g_api.pair_tick = g_mf.pair_tick;
    g_api.list_title = g_mf.list_title;
    g_api.list_ids = g_mf.list_ids;
    g_api.eq_row_ids = g_mf.eq_row_ids;
    g_api.core_row_count = g_mf.core_row_count;
    g_api.overlay_on = g_mf.overlay_on;
    g_api.overlay_tag = g_mf.overlay_tag;
    g_api.ov_get = g_mf.ov_get;
    g_api.ov_page_reset = g_mf.ov_page_reset;
    g_api.core_name = g_mf.core_name;
    g_api.slot_item = g_mf.slot_item;
    g_api.call_key = g_mf.call_key;
    g_api.ov_theme = g_mf.ov_theme;
}

extern "C" __declspec(dllexport) SoulCoresApi* Nioh3SoulCores_GetApi(void) {
    if (!g_api_ready) { FillApi(); g_api_ready = 1; }
    return &g_api;
}
extern "C" __declspec(dllexport) void Nioh3SoulCores_AttachTrain(const ScTrainHost* h) {
    if (!h) return;
    g_train = *h;
    g_tr_log = h->Log;
}
extern "C" __declspec(dllexport) void Nioh3SoulCores_AttachMenu(const ScMenuHost* h) {
    if (!h) return;
    g_mh = *h;
    g_sc_msg = h->msg;
    g_sc_sel = h->sel;
    g_sc_confirm = h->confirm;
}
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    (void)api;
    return 7;
}

extern "C" void N3CcInit(void);  // crouchcancel.c (TASK #197465): the crouch cancel trainer's own mod_base copy

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, ScFileLog);
        ScFileLog("Nioh3SoulCores loaded, base %p", (void*)B);
        N3CcInit();
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
