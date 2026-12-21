// meter_onoff.h - ini side of meter_onoff_calc.h (loaded = on, one-time migration). C; include after mod_base.h (g_dir, Log).
// Used by style_meter_game.h, dps_meter_game.h and practice_stats_game.h (frame meter master PS_FRAME_METER).
#ifndef N3_METER_ONOFF_H
#define N3_METER_ONOFF_H
#include "meter_onoff_calc.h"

// sess: the caller's session latch (starts -1). ini: Nioh3Training.ini. sec / innerKey / stampKey: the meter's keys there.
// innerOn: the old inner switch (read by the caller, already 0/1). modsKey: [Mods] key in <game root>\Nioh3Engine.ini.
// Decides once per session; later calls return the latched (or live-toggled) state without touching the files.
static int N3MeterOnLoad(int* sess, const char* ini, const char* sec, const char* innerKey, int innerOn, const char* stampKey, const char* modsKey) {
    const int l = MeterOnLatched(sess);
    if (l >= 0) return l;
    const MeterOnPlan p = MeterOnDecide((int)GetPrivateProfileIntA(sec, stampKey, 0, ini), innerOn);
    *sess = p.on;
    if (p.writeModsOff) {
        char eng[MAX_PATH]; { char ex[MAX_PATH]; DWORD n = GetModuleFileNameA(0, ex, sizeof ex); char* sl = n && n < sizeof ex ? strrchr(ex, '\\') : 0; if (sl) *sl = 0; else snprintf(ex, sizeof ex, "%s", g_dir); snprintf(eng, sizeof eng, "%s\\Nioh3Engine.ini", ex); }  // the loader's file: game folder (Training's g_dir is Mods\\Training)
        WritePrivateProfileStringA("Mods", modsKey, "0", eng);
        Log("METER ON/OFF: [%s] %s was 0: [Mods] %s=0 written, so the meter is not loaded from the next start (turn it on in the Mods page / Mod Forge)", sec, innerKey, modsKey);
    }
    if (p.writeStamp) {
        WritePrivateProfileStringA(sec, innerKey, "1", ini);  // older builds read it as their switch; [Mods] now decides
        WritePrivateProfileStringA(sec, stampKey, "1", ini);
        Log("METER ON/OFF: [%s] %s=1 written: the Mods page ([Mods] %s) is the only on/off from now on", sec, stampKey, modsKey);
    }
    return p.on;
}
// Nioh3Training.ini as Training (TrIniPath) and the menu tabs (modtabs ResolveManifestIni, IniIn=root) find it, for a meter DLL whose g_dir is
// the game folder: Mods\Training\ if it is there, else the game folder if it is there, else Mods\Training\ when that folder exists, else the game folder.
static void N3MeterIniPath(char ini[MAX_PATH]) {
    char mod[MAX_PATH], root[MAX_PATH], dir[MAX_PATH], ex[MAX_PATH];
    DWORD n = GetModuleFileNameA(0, ex, sizeof ex); char* sl = n && n < sizeof ex ? strrchr(ex, '\\') : 0; if (sl) *sl = 0; else snprintf(ex, sizeof ex, "%s", g_dir);
    snprintf(mod, sizeof mod, "%s\\Mods\\Training\\Nioh3Training.ini", ex); snprintf(root, sizeof root, "%s\\Nioh3Training.ini", ex);
    snprintf(dir, sizeof dir, "%s\\Mods\\Training", ex);
    const char* pick = GetFileAttributesA(mod) != INVALID_FILE_ATTRIBUTES ? mod : GetFileAttributesA(root) != INVALID_FILE_ATTRIBUTES ? root
                     : GetFileAttributesA(dir) != INVALID_FILE_ATTRIBUTES ? mod : root;
    snprintf(ini, MAX_PATH, "%s", pick);
}
#endif
