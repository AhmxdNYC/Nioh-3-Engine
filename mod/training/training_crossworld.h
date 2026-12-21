// Training's part of the old cross-world file. C2: the DarkRealm bodies (stream window, placeable skip, cross-world switch Xw*, return put-back
// Xr*, prewarm) moved to the Trips tool (tools/trips/trips_xworld.h); Training keeps the freeze declarations, the recorder and Fight now.
static volatile LONG g_fz_hold; static int g_fz_vk_freeze; static int FzHoldSet(int on, const char* why);  // user #22589 Practice freeze (practice_freeze_game.h)
static volatile LONG g_dbg_frozen; static float DbgTimeScale(void); static void DbgFreeze(int on); static volatile LONG g_menu_frozen; static void MenuFreeze(int on, const char* why);  // F9 debug freeze (defined with the hotkeys below)  // bridge 6550: return trip after a cancelled prewarm
// C1b: g_home / g_homeKeep / g_rh (Return to where I was) moved to the Trips tool (tools/trips/trips_return.h); trips_access.h points the names there.
// user #9291/#9296: screen recording tied to Boss Rematch. [Record] Enable = 1: at every Fight now (Boss Rematch menu / Fight again) start the recorder
// script ([Record] Script, default <game dir>\Nioh3FightRecorder.ps1) once, hidden; it captures ~3 fps half-size jpgs into [Record] OutRoot\rec_<stamp>\
// and stops by itself at 'RETURN done', when the game exits, 90 s after a fight end with no new Fight now, or after MaxMinutes. 0 (default) = off.
static int g_cfg_rec = 0; static char g_rec_script[MAX_PATH], g_rec_out[MAX_PATH]; static int g_rec_max = 20; static HANDLE g_rec_proc;
static void RecStart(const char* why) {
    if (!g_cfg_rec) return;
    if (g_rec_proc) { if (WaitForSingleObject(g_rec_proc, 0) == WAIT_TIMEOUT) return; CloseHandle(g_rec_proc); g_rec_proc = 0; }
    if (GetFileAttributesA(g_rec_script) == INVALID_FILE_ATTRIBUTES) { static int nl; if (nl++ < 3) Log("RECORD: script %s not found, no recording", g_rec_script); return; }
    char cmd[3 * MAX_PATH + 160]; snprintf(cmd, sizeof cmd, "powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"%s\" -GamePid %lu -OutRoot \"%s\" -MaxMinutes %d", g_rec_script, GetCurrentProcessId(), g_rec_out, g_rec_max);
    STARTUPINFOA si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; memset(&pi, 0, sizeof pi);
    if (CreateProcessA(0, cmd, 0, 0, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, 0, 0, &si, &pi)) { g_rec_proc = pi.hProcess; CloseHandle(pi.hThread); Log("RECORD: recorder started (%s), pid %lu -> %s\\rec_<stamp>", why, pi.dwProcessId, g_rec_out); }
    else Log("RECORD: CreateProcess failed (%lu)", GetLastError());
}
// C1b: HomeCapture's body moved to the Trips tool (tools/trips/trips_return.h); it calls RecStart back through the host table (Record).
static void HomeCapture(int world, const float* pos, const char* why) { if (g_tv) g_tv->HomeCapture(world, pos, why); }
N3T_API int Nioh3Training_FightNow(uint32_t mission);
#define N3_FN_HEAD
#include "training_fightnow.h"
#undef N3_FN_HEAD
#define N3_FN_BODY
#include "training_fightnow.h"
#undef N3_FN_BODY
