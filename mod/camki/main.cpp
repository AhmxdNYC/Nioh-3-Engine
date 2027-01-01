// Nioh3CamKiProbe. An ini can set distance, lens, and a right/up camera position offset.
// Two diagnostic keys, off until set in the ini or on Mod Forge's shortcuts page, both read-only:
// DiagShotKey: snapshot A (stick LEFT), B (stick RIGHT), C (stick STILL), then a diff.
// DiagKiKey: dump the Ki-pulse ring after about 10 R1 pulses.
// Log: Nioh3CamKiProbe.log next to this ASI.
//
// Files: camera.cpp (the camera feature), screen.cpp (game screen open -> camera released), diag.cpp (research),
// hook.cpp (entry hooks), game.cpp (player), rt.cpp (log, safe memory), logic.h (pure helpers, tests/probe_test.cpp).
#include "rt.h"

#include "../shared/camki_ini.h"
#include "../shared/known_build.h"
#include "../n3engine/src/core_api.h"
#include "../shared/start_line.h"
#include "../shared/livegate.h"  // [Mods] CamKi, live
#include "../common/engine_paths.h"
#include "../common/input_link.h"
#include "../common/switch_note.h"
#include "cam_pages.h"
#include "cam_post.h"
#include "camera.h"
#include "diag.h"
#include "game.h"
#include "../shared/gamerva.h"
#include "rvas_gen.h"
#include "screen.h"
#include "../shared/n3abort.h"

static const char* kVer = "1.0.33-camlog";

static volatile LONG g_run = 1;
static int g_protonOff;
static int g_protonDelay;
static int g_playerSeen;  // a player existed once: the game code is decrypted (cam_post.cpp gives its pattern a last try then)
static int g_unknownBuild;  // #77: pattern lookups run on this worker; keep it below the game threads until they are done

int CamKiOn(void) { return lg_on(); }

// LiveToggle=1: we are loaded while the mod is off. A game that started that way gets our hooks only when the mod is turned on, so another
// camera mod keeps the game's code as it is.
static volatile LONG g_hooksMay = 1, g_bound;  // g_bound: the live flag is known
static bool OffAtStart(void) {
    wchar_t p[MAX_PATH];
    const DWORD n = N3P_EngineExeW(p, MAX_PATH);
    wchar_t* s = n && n < MAX_PATH ? wcsrchr(p, L'\\') : nullptr;
    if (!s || (size_t)(s - p) + 18 >= MAX_PATH) return false;
    wcscpy_s(s + 1, MAX_PATH - (size_t)(s + 1 - p), L"Nioh3Engine.ini");
    return GetPrivateProfileIntW(L"Mods", L"CamKi", 1, p) == 0;
}

static void InstallHooks(uint64_t base) {
    if (!g_hooksMay) {
        if (!g_bound || !CamKiOn()) return;
        g_hooksMay = 1;
        Log("camera customization turned on: installing the camera hooks");
    }
    InstallDiagHooks(base);
    InstallCameraHooks(base);
}

static void LogBanner(void) {
    Log("==== %s ====", kVer);
    Log("Diagnostics: DiagShotKey and DiagKiKey in [CamKiProbe] are off unless you set a key (for example F7 and F8).");
    Log("DiagShotKey: stand still, press it with the camera stick LEFT, then RIGHT, then STILL. The camera search starts at the first press (GitHub #98).");
    Log("DiagKiKey: attack, tap R1 at short gaps, then press it. KiTick floats are status+0x98.");
    Log("Nioh3CamKiProbe.ini beside this ASI: CamDist 50..4000 (camera +B0), CamFovDeg 20..90 (camera +40, radians). A missing key stays on the game.");
    Log("CamYawDeg -180..180 and CamPitchDeg -80..80 orbit the eye around the look target at 243ed0 (return 2afc59). 0 or missing = today's camera. +290/+294 stay stick deltas.");
    Log("CamOffsetRight / CamOffsetUp (world units, same as CamDist, -400..400): move the eye and target together along the camera right and up vectors at 243ed0 (return 2afc59). 0 or missing = native camera.");
    Log("LockOnStrength 0..100 (missing = 100): scales the aim 2AB9F8 chases, only while camera+4D0 is set (gate 481290, target at state+AE0). 0 leaves that aim. 100 is the game. Free look is not changed.");
    Log("Camera history: one CAM record a second, last 30 s go into every player report (no key needed, #123844).");
    Log("LockOnPull -100..100 (missing = 0): scales the turn to the locked enemy at 2B2164. -100 no turn, 0 the game, 100 three times as fast, never past the enemy.");
    Log("Writes happen at the entry of 9565e4 (before the eye offset reads +B0) and again at the entry of 2b0e4c.");
    Log("A game menu, the equipment appearance screen, or photo mode releases those writes until the screen closes.");
}

// Proton delay: returns 1 (after a 50 ms sleep) while the hooks must still wait, 0 once they may go in.
static int ProtonWaiting(uint64_t base, DWORD protonT0) {
    uint64_t actor = 0;
    float pos[4] = {0, 0, 0, 0};
    /* Boot walks the pad entity list while its next link is still 0
       (mov edx,[rbx+10h] at Nioh3.exe+0x430a3e). Patching the camera
       functions in DllMain makes that walk crash on Proton. Wait until
       the boot crash window has passed and a player exists. */
    if ((GetTickCount() - protonT0) < 8000 || !base || !Player(base, &actor, pos)) {
        Sleep(50);
        return 1;
    }
    Log("Linux/Proton: player is in the world, installing camera hooks");
    g_protonDelay = 0;
    return 0;
}

// Per tick with the game module: diag camera watch; once a player exists, the one-time RVA verify and the diag search.
static void WatchPlayer(uint64_t base) {
    uint64_t actor = 0;
    float pos[4] = {0, 0, 0, 0};
    DiagWatchCamera(base);
    if (Player(base, &actor, pos)) {
        static int verified;
        if (!verified) {
            verified = 1;
            g_playerSeen = 1;
            gamerva::Verify();  // code is decrypted once the player exists; on another build this fills the lookup cache
        }
        DiagSearchStep(base);
    }
}

// [CamKiProbe] CamZoomKey (Shift+Y): the saved distance off / on, at once. The message says what the camera does afterwards.
// While the mod is off the mod menu sees the key, turns the mod on and hands the press on (WhenOff=act): that press means on.
static void ZoomKey(uint64_t base) {
    static N3Key key;
    static int was = -1;
    static ULONGLONG onUntil;  // a press before this means on
    const bool pressed = (N3KeyPressed(&key, "CamKi", CAMKI_INI_SECTION, CAMKI_KEY_ZOOM_KEY) & 1u) != 0;
    const int on = CamKiOn();  // after the key: a press that was handed on comes after the switch
    const ULONGLONG now = GetTickCount64();
    if (on && was == 0) onUntil = now + 3000;
    was = on;
    if (!pressed || !on || N3SwitchBusy()) return;
    if (base) InstallHooks(base);  // turned on since the top of this loop: in place before the message asks
    const bool woke = now < onUntil;
    if (woke && onUntil - now > 300) onUntil = now + 300;  // the same press counted twice; the player's next one switches as always
    const bool saved = CamZoomToggle(woke);
    LoadCamIni();
    const int zoom = CamDistOn();
    const int shown = N3SwitchNote("Camera Zoom Out", zoom, saved ? "" : "The settings file could not be written.");
    Log("CAM shortcut: zoom out %s%s%s", zoom ? "on" : "off", saved ? "" : ", NOT saved", shown ? "" : ", no message: the mod menu is off");
}

static DWORD WINAPI Worker(LPVOID) {
    uint32_t beat = 0, iniBeat = 0;
    int wasOn = 1;
    OpenLog();
    LogBanner();
    if (g_protonOff) { Log("Linux/Proton: probe idle"); return 0; }
    DWORD protonT0 = GetTickCount();
    // GH #272: Worker only runs 12ms INI/screen polling and one-time gamerva::Verify(); keep it BELOW_NORMAL always
    // so world-entry scanning never steals a core from [App]Game on 4-core CPUs.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    (void)g_unknownBuild;
    while (g_run) {
        uint64_t base = (uint64_t)GetModuleHandleW(L"Nioh3.exe");
        if (g_protonDelay && ProtonWaiting(base, protonT0)) continue;
        if (base) {
            PollScreen(base);
            InstallHooks(base);
        }
        const int on = CamKiOn();
        if (on != wasOn || GetTickCount() - iniBeat > 2000) {
            if (on != wasOn) Log("camera customization %s", on ? "on" : "off (the game's own camera)");
            wasOn = on;
            LoadCamIni();
            CamPostTick(base, g_playerSeen);  // 2.0.28: Camera effects off (was EngineFix XPOST)
            iniBeat = GetTickCount();
        }
        if (base) WatchPlayer(base);
        if (on) DiagKeys(base);
        ZoomKey(base);
        CamRecSample(base);  // #123844: one record a second (no player = a "no player" record)
        if (GetTickCount() - beat > 10000) {
            beat = GetTickCount();
            DiagHeartbeat(base);
            CameraHeartbeat(base);
        }
        Sleep(12);
    }
    CloseLog();
    return 0;
}


// Menu: 0 while Proton hooks are still waiting or switched off, so rows do not look live yet.
static int Nioh3CamKiProbeActive(void) {
    return (g_protonOff || g_protonDelay) ? 0 : 1;
}

// Loader entry (TASK #195988). Same version number the other modules return. DllMain already started the worker.
// 2.0.28: the Camera Customization page is CamKi's own (page.CamKi, the mod menu hosts the tab) and the Camera effects off hook
// claims its bytes in Core's hook ledger.
extern "C" __declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "CamKi", Log);
    const Nioh3CoreApi* core = (const Nioh3CoreApi*)api;
    lg_bind(core, "CamKi");
    g_bound = 1;
    CamPostSetCore(core);
    const int page = CamPagesPublish(core, Nioh3CamKiProbeActive);
    Log("Nioh3Mod_Init: Core v%u, page.CamKi %s", core ? core->version : 0u, page ? "published" : "not published (no Core v4)");
    return 7;
}

/* Wine/Proton only. Windows returns 1 and patches in DllMain, same as before.
   0 (default): worker patches after 8s and a live player. The boot crash is
   mov edx,[rbx+10h] at +0x430a3e, the pad list's first link still 0 (Ally #62930).
   1: patch in DllMain (the 1.8.2 path that crashed).
   2: never patch. */
static int ProtonMode(void) {
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    wchar_t path[MAX_PATH];
    if (!nt || !GetProcAddress(nt, "wine_get_version")) return 1;
    if (!BesideAsi(L"" CAMKI_INI_FILE, path)) return 2;
    const int mode = GetPrivateProfileIntW(L"" CAMKI_INI_SECTION, L"" CAMKI_KEY_ON_PROTON, 0, path);
    if (mode == 1 || mode == 2) return mode;
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_mod = (HMODULE)h;
        DisableThreadLibraryCalls((HMODULE)h);
        OpenLog();
        uint64_t base = (uint64_t)GetModuleHandleW(L"Nioh3.exe");
        if (base) {  // Grva: identity on v2.02, byte-pattern lookup (rvas.json) on another build
            const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew);
            // #77: shared check (mod/shared/known_build.h); gamerva::Init pattern-scans whenever rvas.json's key build differs
            const int kind = n3kb_classify((uintptr_t)base);
            gamerva::Init((uintptr_t)base, kind != N3KB_UNKNOWN && nt->FileHeader.TimeDateStamp == gamerva::rvas::kBuildTimestamp, Log);
            g_unknownBuild = kind == N3KB_UNKNOWN;
            if (kind == N3KB_STRIPPED) Log("known-stripped: v2.02 code without the Steam DRM wrapper (SizeOfImage 0x%X)", (unsigned)nt->OptionalHeader.SizeOfImage);
        }
        const int mode = ProtonMode();
        if (mode == 2) {
            g_protonOff = 1;
            Log("Linux/Proton: camera hooks off (OnProton=2)");
            base = 0;
        } else if (mode == 0) {
            g_protonDelay = 1;
            Log("Linux/Proton: camera hooks wait for a player (patching now crashes the pad list at +430a3e)");
            base = 0;
        }
        g_hooksMay = !OffAtStart();
        if (base) InstallHooks(base);
        CreateThread(0, 0, Worker, 0, 0, 0);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_run = 0;
        LogFlushAtDetach();
    }
    return TRUE;
}
