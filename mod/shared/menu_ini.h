/* menu_ini.h - the one place that says where Nioh3Menu.ini is and which settings are in it (Menu & Overlay, 2.0.28).
   C and C++, kernel32 only, safe in DllMain. Every program that asks for these settings
   includes this file and gets the same answers. No fallback to Nioh3EngineFix.ini: a missing
   file or key is the default.
     N3Menu_IniW/A   full path of <Mods>\Tools\Menu\Nioh3Menu.ini. Returns its length, 0 = no path (out is empty).
     N3Menu_MakeFolder  call it before writing the file: a fresh or hand-made install may not have the folder.
     N3Menu_Has      1 = [section] key is in Nioh3Menu.ini. Kept equal to mod/settings/catalog.json (owner "Menu") by
                     mod/settings/test_catalog.py. */
#ifndef N3_MENU_INI_H
#define N3_MENU_INI_H
#include <windows.h>
#include <string.h>
#include "../common/engine_paths.h"

static __inline DWORD N3Menu_IniW(wchar_t* out, DWORD cap) {
    static const wchar_t rel[] = L"Tools\\Menu\\Nioh3Menu.ini";
    const DWORD n = N3P_ModsDirW(out, cap), r = (DWORD)(sizeof rel / sizeof *rel - 1);
    if (!n || n + r + 1 > cap) { if (out && cap) out[0] = 0; return 0; }
    memcpy(out + n, rel, sizeof rel);
    return n + r;
}
static __inline DWORD N3Menu_IniA(char* out, DWORD cap) {
    static const char rel[] = "Tools\\Menu\\Nioh3Menu.ini";
    const DWORD n = N3P_ModsDirA(out, cap), r = (DWORD)(sizeof rel - 1);
    if (!n || n + r + 1 > cap) { if (out && cap) out[0] = 0; return 0; }
    memcpy(out + n, rel, sizeof rel);
    return n + r;
}
/* Makes the folder of `file` (and the ones above it) when it is missing: Windows writes a new ini, but never its folder. 1 = it is there. */
static __inline int N3Menu_MakeFolder(const wchar_t* file) {
    wchar_t p[MAX_PATH + 64];
    DWORD i, last = 0;
    for (i = 0; file && file[i] && i < sizeof p / sizeof *p; ++i) {
        p[i] = file[i];
        if (i > 2 && (p[i] == L'\\' || p[i] == L'/')) last = i;  /* not the drive's */
    }
    if (!last || i == sizeof p / sizeof *p) return 0;
    p[last] = 0;
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return 1;
    for (i = 3; i <= last; ++i)
        if (i == last || p[i] == L'\\' || p[i] == L'/') {
            const wchar_t c = p[i];
            p[i] = 0;
            CreateDirectoryW(p, NULL);
            p[i] = c;
        }
    p[last] = 0;
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}
static __inline int N3Menu_Has(const char* section, const char* key) {
    if (!lstrcmpiA(section, "Overlay") || !lstrcmpiA(section, "Update")) return 1;
    if (!lstrcmpiA(section, "Menu"))  /* a frame generation guard: Engine Fix's; the stop flags: the GameState tool's */
        return lstrcmpiA(key, "FrameGenToggle") != 0 && lstrcmpiA(key, "PauseHintFlags") != 0;
    if (!lstrcmpiA(section, "General"))
        return !lstrcmpiA(key, "ControllerFeatures") || !lstrcmpiA(key, "StartupPopup") || !lstrcmpiA(key, "StartupPopupSeconds") ||
               !lstrcmpiA(key, "StartupPopupDelay");
    if (!lstrcmpiA(section, "Report")) return !lstrcmpiA(key, "SteamKeyboard");  /* typing in the menu's Report box */
    return !lstrcmpiA(section, "Perf") && !lstrcmpiA(key, "InputHistCache");  /* the input display's own drawing */
}
#endif
