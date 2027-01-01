// style_switch.h - the shortcut [StyleMeter] HotKey (Shift + L): the Style Meter on / off. It is the switch of the Mods page itself ([Mods] StyleMeter
// in Nioh3Engine.ini, then Core reads it at once), so the page always shows the truth and it works when the game started with the meter off
// (LiveToggle=1 in the manifest: we are loaded and idle). The Input tool reads the key ([Hotkey] in manifest.ini): only while the game is in front.
// Nothing is taken from a press in the open mod menu. A thread of its own: the switch is a file, and Core's tick does not reach us while we are off.
// Pure part: SmSwPlan, SmSwDone (stylemeter/tests/style_switch_test.c).
#pragma once
// what the presses since the last look ask for: -1 nothing, 0 off, 1 on. Two presses are none
static int SmSwPlan(unsigned presses, int menuOpen, int on) { return !(presses & 1) || menuOpen ? -1 : !on; }
// a change on its way: 1 = it is there, -1 = it did not come (5 s), 0 = wait
static int SmSwDone(int want, int on, unsigned long long ms) { return !!want == !!on ? 1 : ms > 5000 ? -1 : 0; }
#ifndef SM_SWITCH_PURE
static int SmSwSave(int on) {  // as the Mods page does it. Another program may hold the file for a moment
    wchar_t p[MAX_PATH];
    const DWORD n = N3P_EngineExeW(p, MAX_PATH);
    wchar_t* s = n && n < MAX_PATH ? wcsrchr(p, L'\\') : 0;
    if (!s || (size_t)(s - p) + 18 >= MAX_PATH) return 0;
    wcscpy(s + 1, L"Nioh3Engine.ini");
    for (int i = 0; i < 10; ++i) { if (i) Sleep(100); if (WritePrivateProfileStringW(L"Mods", L"StyleMeter", on ? L"1" : L"0", p)) return 1; }
    return 0;
}
static void SmSwSay(const char* text) {
    const N3OverlayApi* o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, 0);
    if (o && o->toast) o->toast(text, RGB(0xFF, 0xD2, 0x7A), 2000);
    Log("STYLE METER: shortcut: %s", text);
}
static DWORD WINAPI SmSwThread(LPVOID x) {
    (void)x;
    static N3Key key;
    for (;; Sleep(N3KeyState(&key) >> 8 ? 30 : 250)) {  // no key set: a slow look is enough
        const unsigned n = N3KeyPressed(&key, "StyleMeter", "StyleMeter", "HotKey");
        const char* why = N3InputWhy();
        if (why) Log("STYLE METER: %s", why);
        if (!n) continue;
        const N3MenuStateApi* ms = (const N3MenuStateApi*)N3ToolGet(N3_MENUSTATE_SVC, 1, 0);
        const int want = SmSwPlan(n, ms && ms->menu_open && ms->menu_open(), lg_on());
        if (want < 0) continue;
        if (!SmSwSave(want)) { SmSwSay("Style Meter: Nioh3Engine.ini could not be written"); continue; }
        g_core->mods_changed();
        int done;
        for (const ULONGLONG t = GetTickCount64(); !(done = SmSwDone(want, lg_on(), GetTickCount64() - t));) Sleep(20);
        N3KeyPressed(&key, "StyleMeter", "StyleMeter", "HotKey");  // one press, one change: what came meanwhile is dropped
        SmSwSay(done < 0 ? "Style Meter: the switch did not work, see the Mods page" : want ? "Style Meter ON" : "Style Meter OFF");
    }
}
static void SmSwStart(void) {
    if (!NIOH3_CORE_HAS_V3(g_core) || !g_core->mods_changed) { Log("STYLE METER: this Core is too old for the on / off shortcut"); return; }
    HANDLE t = CreateThread(0, 0, SmSwThread, 0, 0, 0);
    if (t) CloseHandle(t); else Log("STYLE METER: no on / off shortcut (thread, error %lu)", GetLastError());
}
#endif
