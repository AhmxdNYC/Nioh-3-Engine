// master_key.h - the shortcut [AiMaster] SwitchKey (Shift+U): the whole overhaul on / off, the same switch as the row "Smarter enemies" ([AiMaster] Enable).
// Every other setting stays as it is, so on = your own settings again. It works at once, is saved, and the screen says what is true afterwards. The Input tool reads the key ([Hotkey] in manifest.ini):
// only while the game is in front; not while the mod menu is open. U alone does nothing; Shift+U is kept from the game like every Shift shortcut of ours. Pure part: MkSay (tests/ai/master_key_test.c).
#pragma once
#define MK_NAME "Enemy Encounters"
#define MK_NEXT_ON "All extra enemies and changed bosses are back after your next rest."
#define MK_NEXT_OFF "The last extra enemies and changed bosses leave with your next rest."
// want: the setting now; state: is it applied; asked: a run decides for itself; online, tier: why it keeps out for now; ready: the mod is on and its tools are there. *second = the second line. The answer: what to call it
static int MkSay(int want, int state, int asked, int online, int tier, int ready, const char** second) {
    if (!ready) { *second = "The mod is off or one of its tools is missing (Mods page)."; return 0; }
    if (asked) { *second = want ? "This run decides for itself. After it: Enabled." : "This run decides for itself. After it: Disabled."; return state; }
    if (want && !state) { *second = online ? "It waits while somebody plays with you." : tier ? "It waits until this boss fight is over." : "It could not start, see Nioh3EnemyAI.log."; return online || tier; }
    *second = want ? MK_NEXT_ON : MK_NEXT_OFF; return want; }
#ifndef MK_PURE
#include "../../common/input_link.h"
#include "../../common/switch_note.h"
static volatile LONG g_mk_n;   // presses nobody took yet
static DWORD WINAPI MkThread(LPVOID p) { (void)p; static N3Key k; for (;; Sleep(50)) { const uint32_t n = N3KeyPressed(&k, "EnemyAI", "AiMaster", "SwitchKey"); if (n && !N3SwitchBusy()) InterlockedExchangeAdd(&g_mk_n, (LONG)n); } }   // the first look reads files: not in a frame. A press in the open menu is dropped here: the game may stand still there, and the tick with it
static void MkTick(void) {   // from the tick, before AiMasterWatch
    static int run; if (!g_am_ready) return; if (!run) { run = 1; HANDLE t = CreateThread(0, 0, MkThread, 0, 0, 0); if (t) CloseHandle(t); }
    const LONG n = g_mk_n ? InterlockedExchange(&g_mk_n, 0) : 0; if (!(n & 1)) return;
    const int ready = lg_on() && AiKnowsBosses();
    if (ready) { const int want = !g_am_want; SdStore("AiMaster.Enable", want ? "1" : "0"); if (g_mw_ready) g_mw_on = want;   // settings read a moment ago would bring the old choice back
        g_am_want = want; AiMasterApply(AiMayRun(AiWanted(), lg_on(), AiKnowsBosses(), g_on.on, g_ai_tier)); }
    const char* second = ""; const int on = MkSay(g_am_want, g_am_state, g_ai_asked, g_on.on, g_ai_tier, ready, &second); const int shown = N3SwitchNote(MK_NAME, on, second);
    Log("SWITCH KEY: [AiMaster] Enable %d, running %d (%s)%s", g_am_want, g_am_state, second, shown ? "" : ", no message: the mod menu is off"); }
#endif
