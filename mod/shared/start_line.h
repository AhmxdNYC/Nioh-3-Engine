// start_line.h - the first thing every module writes in its log: "<Name> <Version> started, on" (or "started, off (...)"). C and C++.
// The user rule: no mod without a log. Every module calls one of these at the top of Nioh3Mod_Init, once its log can be written:
//   N3_START_LOG(Log, api);   it has a log file of its own; Log(fmt, ...) writes one line into it
//   N3_START_CORE(api);       it has none: its lines go through Core into Nioh3Engine.log, and its manifest says
//                             Log=Nioh3Engine.log and LogIn=root
// and a way out of Nioh3Mod_Init that leaves the module dead says why:
//   return N3_CANNOT_WORK(api, "Core.dll is too old for tools");
// Name= and Version= come from the manifest.ini beside the DLL, so the code never repeats them. Checked at commit time
// (tools/fastrel/tests/test_rules.py log) and on the running files (mod/tests/mod_matrix).
#ifndef N3_START_LINE_H
#define N3_START_LINE_H
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "../n3engine/src/core_api.h"

static inline void n3start_key(const wchar_t* ini, const wchar_t* key, char* out, int cap) {
    wchar_t w[64];
    int i = 0;
    GetPrivateProfileStringW(L"Mod", key, L"", w, 64, ini);
    for (; w[i] && i < cap - 1; ++i) out[i] = w[i] >= 32 && w[i] < 127 ? (char)w[i] : '?';
    out[i] = 0;
}
// name[64] and version[64] of the DLL this code is in
static inline void n3start_who(char* name, char* version) {
    HMODULE self = NULL;
    wchar_t p[MAX_PATH + 16] = L"", dll[64] = L"";
    wchar_t* s;
    int i;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void*)&n3start_key, &self))
        GetModuleFileNameW(self, p, MAX_PATH);
    s = wcsrchr(p, L'\\');
    s = s ? s + 1 : p;
    for (i = 0; i < 63 && s[i] && s[i] != L'.'; ++i) dll[i] = s[i];
    dll[i] = 0;
    memcpy(s, L"manifest.ini", sizeof L"manifest.ini");  // p has 16 spare letters for it
    n3start_key(p, L"Name", name, 64);
    n3start_key(p, L"Version", version, 64);
    if (!name[0]) {  // copied without its manifest: the DLL's own name
        for (i = 0; dll[i]; ++i) name[i] = dll[i] < 127 ? (char)dll[i] : '?';
        name[i] = 0;
    }
    if (!version[0]) snprintf(version, 64, "%s", "(no version: manifest.ini missing)");
}
static inline void n3start_text(const Nioh3CoreApi* api, char* name, char* out, int cap) {
    char version[64];
    const volatile long* on;
    n3start_who(name, version);
    on = NIOH3_CORE_HAS_V3(api) && api->mod_flag ? api->mod_flag(name) : NULL;
    snprintf(out, (size_t)cap, "%s %s started, %s", name, version, !on || *on ? "on" : "off (switched off on the Mods page)");
}
static inline void n3start_core(const Nioh3CoreApi* api) {
    char name[64], line[200];
    if (!api || !api->log) return;
    n3start_text(api, name, line, (int)sizeof line);
    api->log(name, N3_LOG_INFO, "%s", line);
}
static inline int n3start_cannot(const Nioh3CoreApi* api, const char* why) {
    char name[64], version[64];
    if (!api || !api->log) return 0;
    n3start_who(name, version);
    api->log(name, N3_LOG_WARN, "%s cannot work: %s", name, why);
    return 0;
}

#define N3_START_LOG(LOGF, api)                                                          \
    do {                                                                                 \
        char n3s_name[64], n3s_line[200];                                                \
        n3start_text((const Nioh3CoreApi*)(api), n3s_name, n3s_line, (int)sizeof n3s_line); \
        LOGF("%s", n3s_line);                                                            \
    } while (0)
#define N3_START_CORE(api) n3start_core((const Nioh3CoreApi*)(api))
#define N3_CANNOT_WORK(api, why) n3start_cannot((const Nioh3CoreApi*)(api), why)
#endif
