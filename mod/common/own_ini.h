// own_ini.h - a mod's own settings file and the one-time move of its keys out of Nioh3Training.ini (batch F). Static tool header, C.
// Needs Log (common/mod_base.h); includes shared/meter_onoff.h for N3MeterIniPath (where Training's ini is). Pure rules: own_ini_calc.h.
// Own ini = <folder of this DLL>\<file>, the place the manifest's Ini= (IniIn=mod, the default) points Mod Forge and the Mods tab at.
// The migration runs once (stamp [Migrated] FromTraining=1 in the own ini), on any thread, before the mod reads its settings.
#ifndef N3_OWN_INI_H
#define N3_OWN_INI_H
#include "own_ini_calc.h"
#include "../shared/meter_onoff.h"  // N3MeterIniPath (self-contained: a mod that only wants OwnIniPath need not include it)
// out = <this DLL's folder>\file. self = any address inside this DLL.
static void OwnIniPath(const void* self, const char* file, char out[MAX_PATH]) {
    HMODULE h = 0; char d[MAX_PATH] = "";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)self, &h))
        GetModuleFileNameA(h, d, sizeof d);
    char* s = strrchr(d, '\\'); if (s) *s = 0; else snprintf(d, sizeof d, "%s", g_dir);
    snprintf(out, MAX_PATH, "%s\\%s", d, file);
}
typedef struct { const char* section; const char* key; int shared; } OwnIniKey;  // key 0 = every key of the section
static int OwnIniHas(const char* sec, const char* key, const char* ini) {
    char v[8]; return GetPrivateProfileStringA(sec, key, "\x01", v, sizeof v, ini) != 1 || v[0] != '\x01';
}
static void OwnIniOne(const char* own, const char* old, const char* sec, const char* key, int shared, int* moved) {
    char v[512];
    const int haveOld = OwnIniHas(sec, key, old), haveNew = OwnIniHas(sec, key, own);
    const int plan = OwnIniKeyPlan(0, haveOld, haveNew, shared);
    if (plan == OWNINI_KEEP) return;
    if (!haveNew) { GetPrivateProfileStringA(sec, key, "", v, sizeof v, old); WritePrivateProfileStringA(sec, key, v, own); }
    if (plan == OWNINI_MOVE) WritePrivateProfileStringA(sec, key, 0, old);
    ++*moved;
}
// Moves (or copies, for shared keys) the listed keys once. Returns the number of keys taken over (0 = nothing / ran before).
static int OwnIniMigrate(const char* own, const OwnIniKey* keys, int n, const char* tag) {
    if (!OwnIniNeedRun(GetPrivateProfileIntA("Migrated", "FromTraining", 0, own) != 0)) return 0;
    char old[MAX_PATH]; N3MeterIniPath(old);
    int moved = 0;
    if (GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES) {
        for (int i = 0; i < n; ++i) {
            if (keys[i].key) { OwnIniOne(own, old, keys[i].section, keys[i].key, keys[i].shared, &moved); continue; }
            char sec[8192]; const DWORD m = GetPrivateProfileSectionA(keys[i].section, sec, sizeof sec, old);
            char names[64][64]; int nn = 0;
            for (const char* q = sec; m && *q && nn < 64; q += strlen(q) + 1) {
                const char* eq = strchr(q, '='); const size_t l = eq ? (size_t)(eq - q) : strlen(q);
                if (l && l < 64) { memcpy(names[nn], q, l); names[nn][l] = 0; ++nn; }
            }
            for (int k = 0; k < nn; ++k) OwnIniOne(own, old, keys[i].section, names[k], keys[i].shared, &moved);
        }
    }
    WritePrivateProfileStringA("Migrated", "FromTraining", "1", own);
    Log("%s: settings file %s (%d key(s) taken over once from %s)", tag, own, moved, old);
    return moved;
}
#endif
