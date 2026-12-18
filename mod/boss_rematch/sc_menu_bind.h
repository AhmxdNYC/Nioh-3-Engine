// BossRematch side of the soul-core menu table (TASK #195806).
// Included inside addon::rematch's anonymous namespace, where the tuning header used to be.
// Names and the two tiny page templates stay here. The page bodies live in Nioh3SoulCores.dll.
#pragma once
#include <windows.h>
#include "sc_menu_host.h"
#include "../shared/sc_abi.h"

constexpr int uSoulTune = 950;
constexpr int kItSctOpen = 0xE0000, kItSctBase = 0xE0010, kSctN = 35;
constexpr int kItSctBody = 0xE00F0;
constexpr int kItScForms = 0xE0100;
constexpr int kItScCore = 0xE0200, kScCoreN = 12;
constexpr int kItScEqSlot = 0xE0300, kItScEqCore = 0xE0301, kItScOverlay = 0xE0302;
constexpr int kItScEqYang2 = 0xE0304;
constexpr int uScOverlay = 951;
constexpr int kItScOvOpen = 0xE0303, kItScOvBase = 0xE0310, kScOvN = 7;
enum { kScOvSize = 0, kScOvX, kScOvY, kScOvAlpha, kScOvBox, kScOvColors, kScOvFont };
constexpr int uScEquipList = 952;
constexpr int kItScListBase = 0xE2000, kScListMax = 256;
const uint32_t kScOvTheme[3][4] = {
    {0xB4B4B4, 0xFFFFFF, 0x6CFF6C, 0x181210},
    {0xBE8CA0, 0xFFE1EB, 0xFF78D6, 0x260E1A},
    {0x6E96AA, 0x96E1FF, 0x3CBEFF, 0x081218},
};

static SoulCoresApi* g_sc_menu;
static int g_sc_menu_ok;

static bool ScMenuEnsure() {
    if (g_sc_menu_ok && g_sc_menu) return true;
    HMODULE m = GetModuleHandleW(L"Nioh3SoulCores.dll");
    if (!m) return false;
    SoulCoresApi* (*get)(void) = (SoulCoresApi* (*)(void))GetProcAddress(m, "Nioh3SoulCores_GetApi");
    void (*att)(const ScMenuHost*) = (void (*)(const ScMenuHost*))GetProcAddress(m, "Nioh3SoulCores_AttachMenu");
    if (!get || !att) return false;
    ScMenuHost h = {};
    h.log = [](const char* s) { Log("%s", s); };
    h.ini_path = []() { return IniPath(); };
    h.ini_int = [](const wchar_t* sec, const wchar_t* key, int def) { return IniInt(sec, key, def); };
    h.training_export = [](const char* name) { return TrainingExport(name); };
    h.toast = [](unsigned color, unsigned long long ms, const char* msg) { ToastF(color, ms, "%s", msg); };
    h.enter_page = [](int page) { EnterPage(page); };
    h.command = [](const char* line, char* reply, size_t n) { Command(line, reply, n); };
    h.ms = []() { return (unsigned long long)Ms(); };
    h.ui_enter = [](int page, int sel) { return g_uiPages.Enter(page, sel) ? 1 : 0; };
    h.msg = g_msg;
    h.sel = &g_sel;
    h.confirm = &g_confirm;
    h.soul_tune = bosslog::SoulTune;
    h.seal_body_opacity = bosslog::SealBodyOpacityMenu;
    h.soul_core_forms = bosslog::SoulCoreForms;
    h.soul_core_forms_set = bosslog::SoulCoreFormsSet;
    h.form_core_chr_of = bosslog::FormCoreChrOf;
    h.form_core_seen = bosslog::FormCoreSeen;
    h.form_core_pending = bosslog::FormCorePendingTransforms;
    h.form_core_pending_set = bosslog::FormCorePendingSet;
    h.form_core_call_get = bosslog::FormCoreCallGet;
    h.form_core_call_set = bosslog::FormCoreCallSet;
    h.form_core_equipped = bosslog::FormCoreEquippedIds;
    h.form_core_moved = bosslog::FormCoreMoved;
    h.dlc_lock_core_item = [](int itemId) { return DlcLockCoreItem(itemId); };
    att(&h);
    g_sc_menu = get();
    g_sc_menu_ok = g_sc_menu && g_sc_menu->sct_change ? 1 : 0;
    return g_sc_menu_ok != 0;
}

template <class Add> void SctAddHubRow(Add&& add) { add(kItSctOpen); }
template <class Add> void SctAddPage(Add&& add) { add(kItSctBody); for (int i = 0; i < kSctN; ++i) add(kItSctBase + i); }

static __declspec(noinline) int ScCoreRowCount() {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->core_row_count) return 0;
    int n = g_sc_menu->core_row_count();
    if (n < 0) n = 0;
    if (n > kScCoreN) n = kScCoreN;
    return n;
}
template <class Add> void SctAddCoreRows(Add&& add) {
    const int n = ScCoreRowCount();
    for (int i = 0; i < n; ++i) add(kItScCore + i);
}
static __declspec(noinline) int ScEqRowIds(int* out, int cap) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->eq_row_ids) return 0;
    return g_sc_menu->eq_row_ids(out, cap);
}
template <class Add> void ScEqAddRows(Add&& add) {
    int ids[8];
    const int n = ScEqRowIds(ids, 8);
    for (int i = 0; i < n; ++i) add(ids[i]);
}
static __declspec(noinline) int ScListIds(int* out, int cap) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->list_ids) return 0;
    return g_sc_menu->list_ids(out, cap);
}
template <class Add> void ScListAddPage(Add&& add) {
    int ids[kScListMax];
    const int n = ScListIds(ids, kScListMax);
    for (int i = 0; i < n; ++i) add(ids[i]);
}

static __declspec(noinline) bool SctChange(int item, int dir) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->sct_change) return false;
    return g_sc_menu->sct_change(item, dir) != 0;
}
static __declspec(noinline) bool SctRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->sct_row_text) return false;
    return g_sc_menu->sct_row_text(item, sel ? 1 : 0, mk, buf, n, color) != 0;
}
static __declspec(noinline) const char* SctFooter(int item) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->sct_footer) return 0;
    return g_sc_menu->sct_footer(item);
}
static __declspec(noinline) void ScPairTickImpl(bool next, bool prev, bool flag) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->pair_tick) return;
    g_sc_menu->pair_tick(next ? 1 : 0, prev ? 1 : 0, flag ? 1 : 0);
}
static __declspec(noinline) const char* ScListTitle() {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->list_title) return "";
    const char* s = g_sc_menu->list_title();
    return s ? s : "";
}
static __declspec(noinline) bool ScOverlayOn() {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->overlay_on) return false;
    return g_sc_menu->overlay_on() != 0;
}
static __declspec(noinline) const char* ScOverlayTag(uint32_t chr, bool formsOn) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->overlay_tag) return "?";
    const char* s = g_sc_menu->overlay_tag(chr, formsOn ? 1 : 0);
    return s ? s : "?";
}
static __declspec(noinline) int ScOvGet(int w) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->ov_get) return 0;
    return g_sc_menu->ov_get(w);
}
static __declspec(noinline) void ScOvPageReset() {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->ov_page_reset) return;
    g_sc_menu->ov_page_reset();
}
static __declspec(noinline) bool ScCoreName(uint16_t item, char* out, int cap) {
    if (out && cap > 0) out[0] = 0;
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->core_name) return false;
    return g_sc_menu->core_name(item, out, cap) != 0;
}
static __declspec(noinline) uint16_t ScSlotItem(int y) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->slot_item) return 0xFFFF;
    return (uint16_t)g_sc_menu->slot_item(y);
}
static __declspec(noinline) void ScCallKey(int y, bool back = false) {
    if (!ScMenuEnsure() || !g_sc_menu || !g_sc_menu->call_key) return;
    g_sc_menu->call_key(y, back ? 1 : 0);
}
