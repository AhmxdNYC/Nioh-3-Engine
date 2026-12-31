// own_ini.h - where a mod's own settings file is. Static tool header, C. Needs g_dir (common/mod_base.h).
// Own ini = <folder of this DLL>\<file>, the place the manifest's Ini= (IniIn=mod, the default) points Mod Forge and the Mods tab at.
// A mod reads its own ini only; a missing file or key = the shipped default.
#ifndef N3_OWN_INI_H
#define N3_OWN_INI_H
// out = <this DLL's folder>\file. self = any address inside this DLL.
static void OwnIniPath(const void* self, const char* file, char out[MAX_PATH]) {
    HMODULE h = 0; char d[MAX_PATH] = "";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)self, &h))
        GetModuleFileNameA(h, d, sizeof d);
    char* s = strrchr(d, '\\'); if (s) *s = 0; else snprintf(d, sizeof d, "%s", g_dir);
    snprintf(out, MAX_PATH, "%s\\%s", d, file);
}
#endif
