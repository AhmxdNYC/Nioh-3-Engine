// Stub NIOH3-Plugin-Loader plugin for loader_smoke "pl" (TASK #197602). Writes <plugins_dir>\<dll name>.txt with
// what the host passed, then returns true; a dll named *Refuse* returns false, *Crash* faults (host must survive).
// *Slow* first takes 2 s and then, like a plugin that checks the game's code, writes to <dll name>-saw.txt whether g_laterPlace of the test program is untouched.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct Nioh3PluginInitializeParam {
    uint32_t loader_api_version;
    uint16_t game_version_major, game_version_minor, game_version_patch, game_version_build;
    const char* game_version_string;
    const char* game_root_dir;
    const char* plugins_dir;
};

static HMODULE g_self;

extern "C" __declspec(dllexport) bool nioh3_plugin_initialize(const Nioh3PluginInitializeParam* p) {
    if (!p) return false;
    char me[MAX_PATH];
    GetModuleFileNameA(g_self, me, MAX_PATH);
    const char* base = strrchr(me, '\\') ? strrchr(me, '\\') + 1 : me;
    if (strstr(base, "Slow")) {
        Sleep(2000);
        const auto* const at = (volatile LONG*)GetProcAddress(GetModuleHandleW(nullptr), "g_laterPlace");
        char saw[MAX_PATH * 2];
        snprintf(saw, sizeof saw, "%s\\%s-saw.txt", p->plugins_dir, base);
        FILE* s = nullptr;
        if (fopen_s(&s, saw, "wb") == 0 && s) fputs(!at ? "no place" : *at ? "changed" : "stock", s), fclose(s);
    }
    if (strstr(base, "Crash")) { volatile int* z = nullptr; *z = 1; }
    char out[MAX_PATH * 2];
    snprintf(out, sizeof out, "%s\\%s.txt", p->plugins_dir, base);
    FILE* f = nullptr;
    if (fopen_s(&f, out, "wb") == 0 && f) {
        fprintf(f, "api=%u ver=%s root=%s dir=%s\n", p->loader_api_version, p->game_version_string, p->game_root_dir, p->plugins_dir);
        fclose(f);
    }
    return strstr(base, "Refuse") == nullptr;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) {
    if (r == DLL_PROCESS_ATTACH) g_self = h;
    return TRUE;
}
