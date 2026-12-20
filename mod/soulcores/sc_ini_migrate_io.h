// sc_ini_migrate_io.h - the file side of the one-time Nioh3SoulCores.ini migration (tools plan S25). Win32 profile calls only,
// so tests/sc_ini_migrate_test.cpp runs it on temp files. Rules: sc_ini_migrate_calc.h. Used by sc_base.cpp ScIniInit.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cwchar>
#include "sc_ini_migrate_calc.h"

inline bool FileThere(const wchar_t* p) { return p && p[0] && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
// Keys (non-comment lines) of one section, 0 when the section or file is missing.
inline int SectionKeyCount(const wchar_t* sec, const wchar_t* ini) {
    static wchar_t buf[32768];
    const DWORD n = GetPrivateProfileSectionW(sec, buf, 32768, ini);
    int k = 0;
    for (DWORD i = 0; i < n; i += (DWORD)wcslen(buf + i) + 1)
        if (buf[i] && buf[i] != L';') ++k;
    return k;
}
inline int MigrateFromBr(const wchar_t* br, const wchar_t* sc) {
    static wchar_t names[16384], buf[32768];
    int moved = 0;
    const DWORD nn = GetPrivateProfileSectionNamesW(names, 16384, br);
    for (DWORD i = 0; i < nn && names[i]; i += (DWORD)wcslen(names + i) + 1) {
        const wchar_t* sec = names + i;
        if (sc_mig_section_moves(sec)) {
            const DWORD n = GetPrivateProfileSectionW(sec, buf, 32768, br);
            if (n && WritePrivateProfileSectionW(sec, buf, sc)) ++moved;
            continue;
        }
        // shared section: only its Soul Cores keys
        const DWORD n = GetPrivateProfileSectionW(sec, buf, 32768, br);
        for (DWORD j = 0; j < n; j += (DWORD)wcslen(buf + j) + 1) {
            wchar_t kv[1024];
            wcsncpy_s(kv, buf + j, _TRUNCATE);
            wchar_t* eq = wcschr(kv, L'=');
            if (!eq) continue;
            *eq = 0;
            wchar_t* k = kv;
            while (*k == L' ' || *k == L'\t') ++k;
            for (wchar_t* e = eq - 1; e >= k && (*e == L' ' || *e == L'\t'); --e) *e = 0;
            const wchar_t* v = eq + 1;
            while (*v == L' ' || *v == L'\t') ++v;
            if (sc_mig_key_moves(sec, k) && WritePrivateProfileStringW(sec, k, v, sc)) ++moved;
        }
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, sc);  // flush the profile cache
    return moved;
}
// One crouch cancel key of the Training ini: true + its value when present and not empty.
inline bool CcTrainingValue(const wchar_t* tr, int i, wchar_t* v, DWORD cap) {
    GetPrivateProfileStringW(kScCcMigKeys[i].fromSec, kScCcMigKeys[i].fromKey, L"\x1", v, cap, tr);
    return v[0] && !(v[0] == 1 && !v[1]);
}
inline int CcTrainingKeyCount(const wchar_t* tr) {
    if (!FileThere(tr)) return 0;
    int k = 0;
    wchar_t v[512];
    for (int i = 0; i < SC_CC_MIG_N; ++i) if (CcTrainingValue(tr, i, v, 512)) ++k;
    return k;
}
inline bool CcMigrated(const wchar_t* sc) { return GetPrivateProfileIntW(SC_CC_MARK_SEC, SC_CC_MARK_KEY, 0, sc) != 0; }
// Copies the crouch cancel keys the Training ini has into [CrouchCancel] of the Soul Cores ini (over the shipped defaults), then sets the
// marker. tr may be null / missing (marker only). Returns the keys copied.
inline int MigrateCcFromTraining(const wchar_t* tr, const wchar_t* sc) {
    int moved = 0;
    wchar_t v[512];
    if (tr && FileThere(tr))
        for (int i = 0; i < SC_CC_MIG_N; ++i)
            if (CcTrainingValue(tr, i, v, 512) && WritePrivateProfileStringW(SC_CC_SEC, kScCcMigKeys[i].toKey, v, sc)) ++moved;
    WritePrivateProfileStringW(SC_CC_MARK_SEC, SC_CC_MARK_KEY, L"1", sc);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, sc);
    return moved;
}
inline bool WriteShipped(const wchar_t* sc, const char* text, DWORD len) {
    HANDLE f = CreateFileW(sc, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const BOOL ok = WriteFile(f, text, len, &w, nullptr);
    CloseHandle(f);
    return ok && w == len;
}
