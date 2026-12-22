// Nioh3MenuUi.dll - the MenuUi tool (service "menuui", shared/abi/menuui_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\MenuUi, Tool=1): paints the in-game mod menu into a picture. No settings, no hooks, no game access, no D3D.
// Font: Selawik (Microsoft, SIL Open Font License 1.1, assets/Selawik-OFL.txt, shipped beside the DLL). Rasterizer: stb_truetype.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/n3abort.h"
#include "mu_layout.h"

static const Nioh3CoreApi* g_core;
static HMODULE g_self;
static volatile LONG g_busy;
static int g_fonts;   // 0 = not tried, 1 = ready, -1 = failed
static int g_faults;

static void Log(int lvl, const char* text, int n) {
    if (g_core && g_core->log) g_core->log("MenuUi", lvl, "%s (%d)", text, n);
}
static int32_t Paint(const N3MenuView* view, N3MenuPicture* out) {
    int32_t ok = 0;
    if (InterlockedCompareExchange(&g_busy, 1, 0)) return 0;  // a second caller at the same time gets "no picture"
    __try {
        if (!g_fonts) {
            g_fonts = MuTextInit(g_self) ? 1 : -1;
            if (g_fonts < 0) Log(N3_LOG_ERROR, "the built-in fonts could not be read: no picture", 0);
        }
        if (g_fonts > 0) ok = MuPaint(view, out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
        MuPaintForget();
        if (++g_faults <= 3) Log(N3_LOG_WARN, "a view could not be painted", g_faults);
    }
    InterlockedExchange(&g_busy, 0);
    return ok;
}
static const N3MenuUiApi g_api = {N3_SVC_HDR(N3MenuUiApi, N3_MENUUI_VERSION), Paint};

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "MenuUi", NULL);
    int ok;
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return N3_CANNOT_WORK(api, "this Core.dll is too old for tools (version 4 needed)");
    ok = api->svc_publish(N3_MENUUI_SVC, N3_MENUUI_VERSION, &g_api, (uint32_t)sizeof g_api, "MenuUi");
    Log(ok ? N3_LOG_INFO : N3_LOG_WARN, ok ? "published menuui" : "menuui REFUSED", N3_MENUUI_VERSION);
    return ok ? 7 : 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}
