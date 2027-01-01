// cf_defaults.h - a changed default reaches an ini that an earlier version left behind (shared/ini_defaults.h; an update keeps every ini).
// 3.0.0 and 3.0.1 shipped Cancel's Dodge and Mist switched on, 3.0.2 ships them off. Once, at the first start with this table: a value that
// still is the old default goes off, then [IniDefaults] Rev is written, so whoever turns one on afterwards keeps it. Every other value
// stays. A new install has the Rev in its ini. Test: tests/cn_calc_test.c.
#ifndef N3_CF_DEFAULTS_H
#define N3_CF_DEFAULTS_H
#include "../shared/ini_defaults.h"
#define CF_DEFAULTS_REV 30002
static const IniDefHist kCfOn[] = {{30000, L"1"}};
static const IniDefKey kCfDefaults[] = {{L"Cancel", L"Dodge", L"0", kCfOn, 1}, {L"Cancel", L"Mist", L"0", kCfOn, 1}};
static void (*g_cfDefLog)(const char* fmt, ...);
static void CfDefSay(const wchar_t* sec, const wchar_t* key, const wchar_t* from, const wchar_t* to, const char* why) {
    if (g_cfDefLog) g_cfDefLog("COMBAT FLOW: %ls.%ls %ls -> %ls: %s", sec, key, from, to, why);
}
static int CfDefaults(const char* ini, void (*log)(const char* fmt, ...)) {  // -1 = no ini yet: the defaults in the code count
    wchar_t w[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP, 0, ini, -1, w, MAX_PATH)) return -1;
    g_cfDefLog = log;
    return IniDefaultsApply(w, kCfDefaults, 2, CF_DEFAULTS_REV, CfDefSay);
}
#endif
