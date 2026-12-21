// dev_ini.h - d154 (user 2026-12-21): developer-only switches (debug probes, test overrides) live in Nioh3Training_dev.ini next to
// the Training mod (the game folder in this layout), NOT in Nioh3Training.ini. A release never contains that file, so a player never
// sees these keys: with no dev ini every switch reads its default (0 = off). Our test machine keeps one with the probes on.
// Read by: [Debug] PickLog / GestLog / CurseLog / BuffLog (training.c), [SecondWind] TestAlwaysWin (secondwind.h).
#pragma once
static int DevIniInt(const char* sec, const char* key, int def) {
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\Nioh3Training_dev.ini", g_dir);
    return (int)GetPrivateProfileIntA(sec, key, def, p);
}
static int DevIniPresent(void) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\Nioh3Training_dev.ini", g_dir); return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
