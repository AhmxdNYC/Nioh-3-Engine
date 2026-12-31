// master_key.h - the shortcut [AiMaster] SwitchKey (Shift+U): the whole overhaul on / off, the same switch as the row "Smarter enemies" ([AiMaster] Enable).
// Is the mod itself off on the Mods page ([Mods] EnemyAI=0, also when the game started that way: LiveToggle=1 in the manifest keeps us loaded and idle), the key turns both on: the Mods switch the way the
// Mods page does it (the ini, then Core reads it at once), [AiMaster] Enable as well. Off again is [AiMaster] Enable alone. No other mod is ever switched (user 2026-12-31).
// Every other setting stays as it is, so on = your own settings again. It works at once, is saved, and the screen says what is true afterwards. The Input tool reads the key ([Hotkey] in manifest.ini):
// only while the game is in front; not while the mod menu is open. U alone does nothing; Shift+U is kept from the game like every Shift shortcut of ours. Pure part: MkSay (tests/ai/master_key_test.c).
#pragma once
#define MK_NAME "Enemy Encounters"
#define MK_NEXT_ON "All extra enemies and changed bosses are back after your next rest."
#define MK_NEXT_OFF "The last extra enemies and changed bosses leave with your next rest."
#define MK_NO_TOOL "One of its tools is missing (Mods\\Tools)."
#define MK_NO_FILE "It is off on the Mods page, and Nioh3Engine.ini could not be written."
enum { MK_NOTHING, MK_SAY_TOOL, MK_FLIP, MK_MOD_ON };
// what the presses since the last frame do: two are none. tools: the Combat and Bosses tools are there; mod: the Mods page's switch; busy: that switch is on its way
static int MkPlan(int presses, int tools, int mod, int busy) { return !(presses & 1) || busy ? MK_NOTHING : !tools ? MK_SAY_TOOL : mod ? MK_FLIP : MK_MOD_ON; }
// the Mods switch on its way: 1 = it is on, -1 = it did not work (the file refused, or nothing happened for 5 s), 0 = wait
static int MkArrived(int mod, int failed, unsigned long long ms) { return mod ? 1 : failed || ms > 5000 ? -1 : 0; }
// want: the setting now; state: is it applied; asked: a run decides for itself; online, tier: why it keeps out for now; ready: its tools are there and the mod is on. *second = the second line. The answer: what to call it
static int MkSay(int want, int state, int asked, int online, int tier, int ready, const char** second) {
    if (!ready) { *second = MK_NO_TOOL; return 0; }
    if (asked) { *second = want ? "This run decides for itself. After it: Enabled." : "This run decides for itself. After it: Disabled."; return state; }
    if (want && !state) { *second = online ? "It waits while somebody plays with you." : tier ? "It waits until this boss fight is over." : "It could not start, see Nioh3EnemyAI.log."; return online || tier; }
    *second = want ? MK_NEXT_ON : MK_NEXT_OFF; return want; }
#ifndef MK_PURE
#include "../../common/input_link.h"
#include "../../common/switch_note.h"
static volatile LONG g_mk_n;   // presses nobody took yet
static volatile LONG g_mk_up; static ULONGLONG g_mk_t;   // the Mods switch: 1 = the thread below is to turn it on, 2 = written, 3 = the file refused; since when
static void MkModOn(void) {   // as the Mods page does it: the ini, then Core reads it again and turns our flag. Not in a frame: it is a file
    wchar_t p[MAX_PATH]; const DWORD n = N3P_EngineExeW(p, MAX_PATH); wchar_t* s = n && n < MAX_PATH ? wcsrchr(p, L'\\') : 0; int ok = 0;
    if (s && (size_t)(s - p) + 18 < MAX_PATH && NIOH3_CORE_HAS_V3(g_ea_core) && g_ea_core->mods_changed) { wcscpy(s + 1, L"Nioh3Engine.ini");
        for (int i = 0; i < 10 && !ok; ++i) { if (i) Sleep(100); ok = WritePrivateProfileStringW(L"Mods", L"EnemyAI", L"1", p) != 0; } }   // another program may hold the file for a moment
    InterlockedExchange(&g_mk_up, ok ? 2 : 3); if (ok) g_ea_core->mods_changed(); }
static DWORD WINAPI MkThread(LPVOID p) { (void)p; static N3Key k; for (;; Sleep(50)) { const uint32_t n = N3KeyPressed(&k, "EnemyAI", "AiMaster", "SwitchKey"); if (n && !N3SwitchBusy()) InterlockedExchangeAdd(&g_mk_n, (LONG)n); if (g_mk_up == 1) MkModOn(); } }   // the first look reads files: not in a frame. A press in the open menu is dropped here: the game may stand still there, and the tick with it
static void MkTick(void) {   // from the tick, before AiMasterWatch
    static int run; if (!g_am_ready) return; if (!run) { run = 1; HANDLE t = CreateThread(0, 0, MkThread, 0, 0, 0); if (t) CloseHandle(t); }
    const LONG n = g_mk_n ? InterlockedExchange(&g_mk_n, 0) : 0; int does = MkPlan((int)n, AiKnowsBosses(), lg_on(), g_mk_up != 0);   // while the switch is on its way a press counts for nothing: one press, one change
    if (does == MK_MOD_ON) { g_mk_t = GetTickCount64(); InterlockedExchange(&g_mk_up, 1); Log("SWITCH KEY: the mod is off on the Mods page: [Mods] EnemyAI=1"); return; }
    if (g_mk_up) { const int a = MkArrived(lg_on(), g_mk_up == 3, GetTickCount64() - g_mk_t); if (!a) return; InterlockedExchange(&g_mk_up, 0);
        if (a < 0) { N3SwitchNote(MK_NAME, 0, MK_NO_FILE); Log("SWITCH KEY: " MK_NO_FILE); return; }
        does = MK_FLIP; if (g_mw_ready) g_mw_on = 0; g_am_want = 0; }   // the flip below makes it 1: on is what the press asked for, whatever the setting was
    if (does == MK_NOTHING) return; const int ready = does == MK_FLIP;
    if (ready) { const int want = !g_am_want; SdStore("AiMaster.Enable", want ? "1" : "0"); if (g_mw_ready) g_mw_on = want;   // settings read a moment ago would bring the old choice back
        g_am_want = want; AiMasterApply(AiMayRun(AiWanted(), lg_on(), AiKnowsBosses(), g_on.on, g_ai_tier)); }
    const char* second = ""; const int on = MkSay(g_am_want, g_am_state, g_ai_asked, g_on.on, g_ai_tier, ready, &second); const int shown = N3SwitchNote(MK_NAME, on, second);
    Log("SWITCH KEY: [AiMaster] Enable %d, running %d (%s)%s", g_am_want, g_am_state, second, shown ? "" : ", no message: the mod menu is off"); }
#endif
