// catsec.h - catalog rows as a page section, the Windows part (audit #1; pure rules: catsec_calc.h).
//
// A performance DLL that owns catalog rows (mod/settings/catalog.json "owner": "<Mod>"; the generator writes them into the DLL's
// own *_catalog_gen.h) keeps their values in its OWN ini and publishes them as one page section:
//     static catsec::Section g_sec;
//     N3CATSEC_PROVIDER(St, g_sec, "Streaming", "EngineFix.Cpu")
//     ... g_sec.Init(ownercat::kRows, ownercat::kRowN, iniPath);
//     api->svc_publish("section.EngineFix.Cpu.Streaming", N3_SECTIONS_VERSION, &St_section, sizeof St_section, "Streaming");
// Every callback is try-only (N3SEC_BUSY while another thread holds the lock). A press writes the ini at once. The values the
// game started with are kept, so "  * restart to apply" shows for a next-launch row changed since. The file is re-read (at most
// every 500 ms, on a changed write time) so a Mod Forge edit shows while the game runs.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>
#include "catsec_calc.h"

namespace catsec {

class Section {
  public:
    void Init(const setting_ui::Def* defs, int n, const wchar_t* ini) {
        AcquireSRWLockExclusive(&lock_);
        defs_ = defs;
        n_ = n < 0 ? 0 : n > kMax ? kMax : n;
        ini_ = ini ? ini : L"";
        ReadAllLocked();
        for (int i = 0; i < n_; ++i) launch_[i] = value_[i];
        mtime_ = WriteTime();
        ReleaseSRWLockExclusive(&lock_);
    }
    const std::wstring& Ini() const { return ini_; }
    // The value now (the ini or the row's shipped default), for the DLL's own start code.
    std::string Value(const char* section, const char* key) {
        AcquireSRWLockShared(&lock_);
        std::string v;
        for (int i = 0; i < n_; ++i)
            if (!strcmp(defs_[i].section, section) && !strcmp(defs_[i].key, key)) v = value_[i];
        ReleaseSRWLockShared(&lock_);
        return v;
    }

    int Count(uint32_t* rows) {
        if (!rows) return N3SEC_BAD_ARG;
        if (!TryAcquireSRWLockExclusive(&lock_)) return N3SEC_BUSY;
        MaybeReloadLocked();
        *rows = (uint32_t)n_;
        ReleaseSRWLockExclusive(&lock_);
        return N3SEC_OK;
    }
    int Row(uint32_t index, N3SectionRow* out, uint32_t bytes) {
        if (!out || bytes < N3SECTIONS_ROW_V1_SIZE) return N3SEC_BAD_ARG;
        if (!TryAcquireSRWLockShared(&lock_)) return N3SEC_BUSY;
        int r = N3SEC_NO_ROW;
        if ((int)index < n_) {
            Fill(defs_[index], index + 1, value_[index], value_[index] != launch_[index], out, bytes);
            r = N3SEC_OK;
        }
        ReleaseSRWLockShared(&lock_);
        return r;
    }
    int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) {
        if (note && cap) note[0] = 0;
        if (!TryAcquireSRWLockExclusive(&lock_)) return N3SEC_BUSY;
        const int i = (int)key - 1;
        int r = N3SEC_NO_ROW;
        if (i >= 0 && i < n_) {
            std::string next;
            r = N3SEC_OK;
            if (Step(defs_[i], value_[i], dir, next)) {
                if (Write(defs_[i], next)) {
                    value_[i] = next;
                    mtime_ = WriteTime();
                } else if (note && cap) {
                    snprintf(note, cap, "Could not write %ls (read-only?). Not changed.", ini_.c_str());
                }
            }
        }
        ReleaseSRWLockExclusive(&lock_);
        return r;
    }
    int Reset(char* note, uint32_t cap) {
        int changed = 0;
        for (int i = 0; i < n_; ++i)
            if (Change((uint32_t)i + 1, N3SEC_DIR_RESET, nullptr, 0) == N3SEC_OK) ++changed;
        if (note && cap) snprintf(note, cap, "Restored %d settings.", changed);
        return N3SEC_OK;
    }

  private:
    static constexpr int kMax = (int)N3SECTIONS_MAX_ROWS;
    static std::wstring Wide(const char* s) {
        std::wstring w;
        for (; s && *s; ++s) w += (wchar_t)(unsigned char)*s;
        return w;
    }
    void ReadAllLocked() {
        for (int i = 0; i < n_; ++i) {
            wchar_t b[256];
            GetPrivateProfileStringW(Wide(defs_[i].section).c_str(), Wide(defs_[i].key).c_str(), Wide(defs_[i].initial).c_str(), b,
                                     256, ini_.c_str());
            std::string v;
            for (const wchar_t* p = b; *p; ++p) v += *p < 128 ? (char)*p : '?';
            value_[i] = v;
        }
    }
    bool Write(const setting_ui::Def& d, const std::string& v) {
        return WritePrivateProfileStringW(Wide(d.section).c_str(), Wide(d.key).c_str(), Wide(v.c_str()).c_str(), ini_.c_str()) != 0;
    }
    ULONGLONG WriteTime() const {
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (ini_.empty() || !GetFileAttributesExW(ini_.c_str(), GetFileExInfoStandard, &a)) return 0;
        return ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
    }
    void MaybeReloadLocked() {
        const ULONGLONG now = GetTickCount64();
        if (now - checked_ < 500) return;
        checked_ = now;
        const ULONGLONG t = WriteTime();
        if (t != mtime_) {
            mtime_ = t;
            ReadAllLocked();
        }
    }
    SRWLOCK lock_ = SRWLOCK_INIT;
    const setting_ui::Def* defs_ = nullptr;
    int n_ = 0;
    std::wstring ini_;
    std::string value_[kMax], launch_[kMax];
    ULONGLONG mtime_ = 0, checked_ = 0;
};

}  // namespace catsec

// One const N3SectionProvider named <P>_section over a catsec::Section object.
#define N3CATSEC_PROVIDER(P, SEC, MOD, HOST)                                                                                       \
    static int P##_count(uint32_t* n) { return (SEC).Count(n); }                                                                \
    static int P##_row(uint32_t i, N3SectionRow* o, uint32_t b) { return (SEC).Row(i, o, b); }                                  \
    static int P##_change(uint32_t k, int32_t d, char* note, uint32_t cap) { return (SEC).Change(k, d, note, cap); }            \
    static int P##_reset(char* note, uint32_t cap) { return (SEC).Reset(note, cap); }                                           \
    static const N3SectionProvider P##_section = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), MOD, HOST, 0, 0, P##_count, \
                                                  P##_row, P##_change, P##_reset};
