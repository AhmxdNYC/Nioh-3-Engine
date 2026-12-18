// human 2026-12-13 [General] ControllerFeatures in Nioh3EngineFix.ini (default 1), read once by EngineFix, Training and BossRematch.
// 0 = no mod code hooks, reads, masks or injects controller input: the game is the only one in this process reading the pad, at its
// stock time. Keyboard features (F10 menu, hotkeys) stay. The pad-list crash guards stay: they only protect the game's own lists.
// Menu row: Player > Controller features (BossRematch rematch.cpp). A change applies at the next game start.
#pragma once
#include <windows.h>
#include <string.h>
// Nioh3EngineFix.ini beside this mod file. 0 = path not available.
static __inline int ControllerFeaturesIni(char* p, DWORD cap) {
    HMODULE self = 0; char* e; DWORD n;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(const void*)&ControllerFeaturesIni, &self)) return 0;
    n = GetModuleFileNameA(self, p, cap);
    e = (n && n < cap) ? strrchr(p, '\\') : 0;
    if (!e || (DWORD)(e + 1 - p) + sizeof "Nioh3EngineFix.ini" > cap) return 0;
    memcpy(e + 1, "Nioh3EngineFix.ini", sizeof "Nioh3EngineFix.ini");
    return 1;
}
// The saved setting (what the next game start uses).
static __inline int ControllerFeaturesSaved(void) {
    char p[MAX_PATH + 32];
    return !ControllerFeaturesIni(p, sizeof p) || GetPrivateProfileIntA("General", "ControllerFeatures", 1, p) != 0;
}
static __inline int ControllerFeaturesSave(int on) {
    char p[MAX_PATH + 32];
    return ControllerFeaturesIni(p, sizeof p) && WritePrivateProfileStringA("General", "ControllerFeatures", on ? "1" : "0", p);
}
// What this session runs with: read once, never changes until the game restarts.
// The Style Meter and Frame Meter DLLs host this pointer. Their own copy would read the ini beside the DLL and miss the real file.
#if !defined(N3_STYLEMETER_DLL) && !defined(N3_FRAMEMETER_DLL)
static __inline int ControllerFeaturesOn(void) {
    static volatile LONG state;  // 0 = not read yet, 1 = off, 2 = on
    LONG s = state;
    if (!s) { s = ControllerFeaturesSaved() ? 2 : 1; InterlockedExchange(&state, s); }
    return s == 2;
}
#endif
