// controller_features.h path test (audit M3). Built twice by controller_features_path_test.py:
//   -DCF_PROBE -shared : a mod DLL that includes controller_features.h (copied in as Nioh3EngineFix.dll / Nioh3Training.dll /
//                        Nioh3BossRematch.dll / .asi), exporting what the header resolves, reads and writes;
//   host exe           : copied into a fake game folder as Nioh3.exe, loads the probes named on its command line and checks them.
// host usage: Nioh3.exe <want ini (relative to the game folder)> <want Saved 0|1> <probe rel path>...
#include <windows.h>
#include <stdio.h>
#include <string.h>
#ifdef CF_PROBE
#ifndef _N3_OLD
#define N3_CONTROLLER_FEATURES_OWNER  // the ini side (EngineFix's)
#include "../../controller_features.h"
#endif
__declspec(dllexport) int CfIni(char* p, DWORD cap) { return ControllerFeaturesIni(p, cap); }
__declspec(dllexport) int CfSaved(void) { return ControllerFeaturesSaved(); }
__declspec(dllexport) int CfSave(int on) { return ControllerFeaturesSave(on); }
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID x) { (void)h; (void)r; (void)x; return TRUE; }
#else
typedef int (*IniFn)(char*, DWORD);
typedef int (*SavedFn)(void);
typedef int (*SaveFn)(int);
int main(int argc, char** argv) {
    char root[MAX_PATH], want[MAX_PATH * 2];
    DWORD n = GetModuleFileNameA(0, root, sizeof root);
    if (!n || n >= sizeof root || argc < 4) { printf("usage\n"); return 2; }
    strrchr(root, '\\')[1] = 0;
    snprintf(want, sizeof want, "%s%s", root, argv[1]);
    const int wantSaved = atoi(argv[2]);
    HMODULE m[8] = {0};
    for (int i = 3; i < argc && i < 11; ++i) {
        char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s%s", root, argv[i]);
        m[i - 3] = LoadLibraryA(p);
        if (!m[i - 3]) { printf("FAIL load %s (%lu)\n", p, GetLastError()); return 1; }
    }
    int fails = 0;
    for (int i = 3; i < argc && i < 11; ++i) {  // every loaded probe resolves the same real file
        HMODULE h = m[i - 3];
        IniFn ini = (IniFn)GetProcAddress(h, "CfIni"); SavedFn saved = (SavedFn)GetProcAddress(h, "CfSaved");
        char got[MAX_PATH + 32] = {0};
        if (!ini || !saved || !ini(got, sizeof got)) { printf("FAIL %s: no path\n", argv[i]); ++fails; continue; }
        if (_stricmp(got, want)) { printf("FAIL %s: ini %s, want %s\n", argv[i], got, want); ++fails; }
        if (saved() != wantSaved) { printf("FAIL %s: Saved %d, want %d\n", argv[i], saved(), wantSaved); ++fails; }
    }
    // the last probe (Boss Rematch's Player row) saves: the real file changes, and nothing is written beside the probe
    SaveFn save = (SaveFn)GetProcAddress(m[argc - 4], "CfSave");
    SavedFn saved = (SavedFn)GetProcAddress(m[argc - 4], "CfSaved");
    const int flip = !wantSaved;
    if (!save || !save(flip)) { printf("FAIL save\n"); ++fails; }
    else if (GetPrivateProfileIntA("General", "ControllerFeatures", 7, want) != flip || saved() != flip) { printf("FAIL save did not reach %s\n", want); ++fails; }
    {
        char stray[MAX_PATH * 2], *s;
        snprintf(stray, sizeof stray, "%s%s", root, argv[argc - 1]);
        s = strrchr(stray, '\\'); snprintf(s + 1, sizeof stray - (s + 1 - stray), "Nioh3EngineFix.ini");
        if (_stricmp(stray, want) && GetFileAttributesA(stray) != INVALID_FILE_ATTRIBUTES) {
            char v[8]; GetPrivateProfileStringA("General", "ControllerFeatures", "", v, sizeof v, stray);
            if (atoi(v) == flip && v[0]) { printf("FAIL stray write %s\n", stray); ++fails; }
        }
    }
    printf(fails ? "FAILED (%d)\n" : "ok\n", fails);
    return fails ? 1 : 0;
}
#endif
