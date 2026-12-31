// controller_features_ini.h - the ini side of [General] ControllerFeatures (meaning and history: mod/controller_features.h).
// The setting is the menu's: it is read and saved in Nioh3Menu.ini (shared/menu_ini.h), and menu_main.cpp publishes the session value
// for every other mod. Built into Nioh3Menu.dll only:
//   ControllerFeaturesIni / ControllerFeaturesSaved / ControllerFeaturesSave, and a ControllerFeaturesOn that reads the ini once.
#pragma once
#define N3_CONTROLLER_FEATURES_OWNER
#include <windows.h>
#include "../../shared/menu_ini.h"
static __inline int ControllerFeaturesIni(char* p, DWORD cap) { return N3Menu_IniA(p, cap) != 0; }  // 0 = no path
// The saved setting (what the next game start uses).
static __inline int ControllerFeaturesSaved(void) {
    char p[MAX_PATH + 32];
    return !ControllerFeaturesIni(p, sizeof p) || GetPrivateProfileIntA("General", "ControllerFeatures", 1, p) != 0;
}
static __inline int ControllerFeaturesSave(int on) {
    char p[MAX_PATH + 32];
    wchar_t w[MAX_PATH + 32];
    if (N3Menu_IniW(w, MAX_PATH + 32)) N3Menu_MakeFolder(w);
    return ControllerFeaturesIni(p, sizeof p) && WritePrivateProfileStringA("General", "ControllerFeatures", on ? "1" : "0", p);
}
// What this session runs with: read once, never changes until the game restarts. In C++ all files of the module share the one value.
#ifdef __cplusplus
inline int ControllerFeaturesOn(void) {
#else
static __inline int ControllerFeaturesOn(void) {
#endif
    static volatile LONG state;  // 0 = not read yet, 1 = off, 2 = on
    LONG s = state;
    if (!s) { s = ControllerFeaturesSaved() ? 2 : 1; InterlockedExchange(&state, s); }
    return s == 2;
}
