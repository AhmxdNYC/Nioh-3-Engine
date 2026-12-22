// catsec.h - catalog rows as a page section, the Windows part (audit #1; pure rules: catsec_calc.h).
//
// A performance DLL that owns catalog rows (mod/settings/catalog.json "owner": "<Mod>"; the generator writes them into the DLL's
// own *_catalog_gen.h) keeps their values in its OWN ini and publishes them as one page section:
//     static catsec::Section g_sec;
//     N3CATSEC_PROVIDER(St, g_sec, "Streaming", "EngineFix.Cpu")
//     ... g_sec.Init(ownercat::kRows, ownercat::kRowN, iniPath);
//     api->svc_publish("section.EngineFix.Cpu.Streaming", N3_SECTIONS_VERSION, &St_section, sizeof St_section, "Streaming");
// Every callback is try-only (N3SEC_BUSY while another thread holds the lock). A press writes the ini at once, or, after
// SaveOnClose(true), when the menu closes (N3SectionProvider.commit): on a thread of its own, only the rows pressed since the last
// save, each only when the file does not hold that value already. The values the game started with are kept, so "  * restart to
// apply" shows for a next-launch row changed since. The file is re-read (at most every 500 ms, on a changed write time) so a Mod
// Forge edit shows while the game runs; a row with an unsaved press keeps the player's value.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>
#include <utility>
#include <vector>
#include "catsec_calc.h"

namespace catsec {

class Section {
  public:
    void Init(const setting_ui::Def* defs, int n, const wchar_t* ini) {
        AcquireSRWLockExclusive(&lock_);
        defs_ = defs;
        n_ = n < 0 ? 0 : n > kMax ? kMax : n;
        ini_ = ini ? ini : L"";
        value_.assign((size_t)n_, {});
        unsaved_.assign((size_t)n_, 0);
        ReadAllLocked();
        launch_ = value_;
        mtime_ = WriteTime();
        ++rev_;
        ReleaseSRWLockExclusive(&lock_);
    }
    const std::wstring& Ini() const { return ini_; }
    // Before the section is published: presses are saved when the menu closes, not one by one.
    void SaveOnClose(bool on) { late_ = on; }
    // The value now (the ini or the row's shipped default), for the DLL's own start code.
    std::string Value(const char* section, const char* key) { return Get(value_, section, key); }
    // The value the game started with.
    std::string Launch(const char* section, const char* key) { return Get(launch_, section, key); }

    int Count(uint32_t* rows) {
        if (!rows) return N3SEC_BAD_ARG;
        if (!TryAcquireSRWLockExclusive(&lock_)) return N3SEC_BUSY;
        MaybeReloadLocked();
        *rows = (uint32_t)n_;
        ReleaseSRWLockExclusive(&lock_);
        return N3SEC_OK;
    }
    int Revision(uint64_t* rev) {
        if (!rev) return N3SEC_BAD_ARG;
        if (!TryAcquireSRWLockExclusive(&lock_)) return N3SEC_BUSY;
        MaybeReloadLocked();
        *rev = rev_;
        ReleaseSRWLockExclusive(&lock_);
        return N3SEC_OK;
    }
    int Row(uint32_t index, N3SectionRow* out, uint32_t bytes) {
        if (!out || bytes < N3SECTIONS_ROW_V1_SIZE) return N3SEC_BAD_ARG;
        if (!TryAcquireSRWLockShared(&lock_)) return N3SEC_BUSY;
        int r = N3SEC_NO_ROW;
        if (index < (uint32_t)n_) {
            Fill(defs_[index], index + 1, value_[index], value_[index] != launch_[index], out, bytes);
            r = N3SEC_OK;
        }
        ReleaseSRWLockShared(&lock_);
        return r;
    }
    int Help(uint32_t key, N3SectionHelp* out, uint32_t bytes) {  // the rows' texts never change: no lock
        if (!out || bytes < (uint32_t)sizeof *out) return N3SEC_BAD_ARG;
        if (!key || key > (uint32_t)n_) return N3SEC_NO_ROW;
        FillHelp(defs_[key - 1], out);
        return N3SEC_OK;
    }
    int Choice(uint32_t key, uint32_t i, char* raw, uint32_t raw_cap, char* shown, uint32_t shown_cap) {
        if (!key || key > (uint32_t)n_) return N3SEC_NO_ROW;
        return catsec::Choice(defs_[key - 1], i, raw, raw_cap, shown, shown_cap) ? N3SEC_OK : N3SEC_BAD_ARG;
    }
    int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) {
        return Edit(key, note, cap, [&](const setting_ui::Def& d, const std::string& now, std::string& next) {
            if (!Step(d, now, dir, next)) next = now;
            return true;
        });
    }
    // One row set to a value the mod chose itself (a switch row whose saved value is not a plain step). Same rules as Change.
    int Set(uint32_t key, const char* value, char* note, uint32_t cap) {
        if (note && cap) note[0] = 0;
        if (!value) return N3SEC_BAD_ARG;
        return Edit(key, note, cap, [&](const setting_ui::Def&, const std::string&, std::string& next) { next = value; return true; });
    }
    // One row to a value from outside (N3SectionProvider.set): only a value the row can have.
    int SetRaw(uint32_t key, const char* raw, char* note, uint32_t cap) {
        return Edit(key, note, cap, [&](const setting_ui::Def& d, const std::string&, std::string& next) { return Accept(d, raw, next); });
    }
    // The mod's own thread: re-read the file when another program (Mod Forge) wrote it, so live rows apply with the menu closed.
    void Poll() {
        AcquireSRWLockExclusive(&lock_);
        MaybeReloadLocked();
        ReleaseSRWLockExclusive(&lock_);
    }
    int Reset(char* note, uint32_t cap) {
        int changed = 0;
        for (int i = 0; i < n_; ++i)
            if (Change((uint32_t)i + 1, N3SEC_DIR_RESET, nullptr, 0) == N3SEC_OK) ++changed;
        if (note && cap) snprintf(note, cap, "Restored %d settings.", changed);
        return N3SEC_OK;
    }
    // The menu closed: start saving the unsaved rows. BUSY = ask again (the lock, or the save before this one still runs).
    int Commit() {
        if (!TryAcquireSRWLockExclusive(&lock_)) return N3SEC_BUSY;
        if (save_ == N3SEC_SAVE_RUNNING) {
            ReleaseSRWLockExclusive(&lock_);
            return N3SEC_BUSY;
        }
        Job* job = nullptr;
        for (int i = 0; i < n_; ++i) {
            if (!unsaved_[(size_t)i]) continue;
            if (!job) job = new Job{this, {}};
            job->rows.push_back({i, value_[(size_t)i]});
        }
        if (job) save_ = N3SEC_SAVE_RUNNING;
        ReleaseSRWLockExclusive(&lock_);
        if (!job) return N3SEC_OK;
        if (HANDLE t = CreateThread(nullptr, 0, SaveThread, job, 0, nullptr)) CloseHandle(t);
        else SaveThread(job);  // no thread to be had: rather a slow frame than a lost setting
        return N3SEC_OK;
    }
    int Status(N3SectionStatus* out, uint32_t bytes) {
        if (!out || bytes < (uint32_t)sizeof *out) return N3SEC_BAD_ARG;
        if (!TryAcquireSRWLockShared(&lock_)) return N3SEC_BUSY;
        memset(out, 0, sizeof *out);
        out->save = save_;
        out->save_error = saveError_;
        ReleaseSRWLockShared(&lock_);
        return N3SEC_OK;
    }

  private:
    static constexpr int kMax = (int)N3SECTIONS_MAX_ROWS_LARGE;
    struct Job {
        Section* s;
        std::vector<std::pair<int, std::string>> rows;
    };
    static DWORD WINAPI SaveThread(LPVOID p) {
        Job* job = static_cast<Job*>(p);
        Section& s = *job->s;
        DWORD err = 0;
        std::vector<char> ok(job->rows.size(), 1);
        for (size_t k = 0; k < job->rows.size(); ++k) {
            const setting_ui::Def& d = s.defs_[job->rows[k].first];
            if (s.Read(d, L"\x01") == job->rows[k].second) continue;  // the file has it already
            if (s.Write(d, job->rows[k].second)) continue;
            ok[k] = 0;
            if (!err) err = GetLastError();
        }
        AcquireSRWLockExclusive(&s.lock_);
        bool left = false;
        for (size_t k = 0; k < job->rows.size(); ++k)  // a row pressed again meanwhile stays unsaved
            if (ok[k] && s.value_[(size_t)job->rows[k].first] == job->rows[k].second) s.unsaved_[(size_t)job->rows[k].first] = 0;
        for (char u : s.unsaved_) left |= u != 0;
        s.saveError_ = err;
        s.save_ = err ? N3SEC_SAVE_FAILED : left ? N3SEC_SAVE_UNSAVED : N3SEC_SAVE_OK;
        ReleaseSRWLockExclusive(&s.lock_);
        delete job;
        return 0;
    }
    std::string Get(const std::vector<std::string>& from, const char* section, const char* key) {
        AcquireSRWLockShared(&lock_);
        std::string v;
        for (int i = 0; i < n_; ++i)
            if (!strcmp(defs_[i].section, section) && !strcmp(defs_[i].key, key)) v = from[(size_t)i];
        ReleaseSRWLockShared(&lock_);
        return v;
    }
    // pick(def, value now, next) = false: not a value of this row
    template <class Pick>
    int Edit(uint32_t key, char* note, uint32_t cap, Pick&& pick) {
        if (note && cap) note[0] = 0;
        if (!TryAcquireSRWLockExclusive(&lock_)) return N3SEC_BUSY;
        int r = N3SEC_NO_ROW;
        if (key && key <= (uint32_t)n_) {
            const size_t i = key - 1;
            std::string next;
            r = pick(defs_[i], value_[i], next) ? N3SEC_OK : N3SEC_BAD_ARG;
            if (r == N3SEC_OK && next != value_[i]) {
                if (late_) {
                    unsaved_[i] = 1;
                    if (save_ != N3SEC_SAVE_RUNNING) save_ = N3SEC_SAVE_UNSAVED;
                } else if (!Write(defs_[i], next)) {
                    if (note && cap) snprintf(note, cap, "Could not write %ls (read-only?). Not changed.", ini_.c_str());
                    next = value_[i];
                } else {
                    mtime_ = WriteTime();
                }
                if (next != value_[i]) {
                    value_[i] = next;
                    ++rev_;
                }
            }
        }
        ReleaseSRWLockExclusive(&lock_);
        return r;
    }
    static std::wstring Wide(const char* s) {
        std::wstring w;
        for (; s && *s; ++s) w += (wchar_t)(unsigned char)*s;
        return w;
    }
    std::string Read(const setting_ui::Def& d, const wchar_t* missing) const {
        wchar_t b[256];
        GetPrivateProfileStringW(Wide(d.section).c_str(), Wide(d.key).c_str(), missing, b, 256, ini_.c_str());
        std::string v;
        for (const wchar_t* p = b; *p; ++p) v += *p < 128 ? (char)*p : '?';
        return v;
    }
    void ReadAllLocked() {
        for (int i = 0; i < n_; ++i) {
            if (unsaved_[(size_t)i]) continue;
            std::string v = Read(defs_[i], Wide(defs_[i].initial).c_str());
            if (v == value_[(size_t)i]) continue;
            value_[(size_t)i] = std::move(v);
            ++rev_;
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
    std::vector<std::string> value_, launch_;
    std::vector<char> unsaved_;  // pressed since the last save (SaveOnClose)
    bool late_ = false;
    uint32_t save_ = N3SEC_SAVE_IDLE, saveError_ = 0;
    uint64_t rev_ = 0;
    ULONGLONG mtime_ = 0, checked_ = 0;
};

}  // namespace catsec

// One const N3SectionProvider named <P>_section over a catsec::Section object. TITLE = the name over its block ("Frame Pacing"),
// shown only for a row the menu has no place for.
#define N3CATSEC_PROVIDER_T(P, SEC, MOD, HOST, TITLE)                                                                             \
    static int P##_count(uint32_t* n) { return (SEC).Count(n); }                                                                \
    static int P##_row(uint32_t i, N3SectionRow* o, uint32_t b) { return (SEC).Row(i, o, b); }                                  \
    static int P##_change(uint32_t k, int32_t d, char* note, uint32_t cap) { return (SEC).Change(k, d, note, cap); }            \
    static int P##_reset(char* note, uint32_t cap) { return (SEC).Reset(note, cap); }                                           \
    static int P##_revision(uint64_t* r) { return (SEC).Revision(r); }                                                          \
    static int P##_help(uint32_t k, N3SectionHelp* o, uint32_t b) { return (SEC).Help(k, o, b); }                               \
    static int P##_choice(uint32_t k, uint32_t i, char* r, uint32_t rc, char* s, uint32_t sc) { return (SEC).Choice(k, i, r, rc, s, sc); } \
    static int P##_set(uint32_t k, const char* raw, char* note, uint32_t cap) { return (SEC).SetRaw(k, raw, note, cap); }       \
    static int P##_commit() { return (SEC).Commit(); }                                                                          \
    static int P##_status(N3SectionStatus* o, uint32_t b) { return (SEC).Status(o, b); }                                        \
    static const N3SectionProvider P##_section = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), MOD, HOST, N3SEC_CAP_LARGE, 0, \
                                                  P##_count, P##_row, P##_change, P##_reset, P##_revision, P##_help, P##_choice, \
                                                  P##_set, P##_commit, P##_status, TITLE};
#define N3CATSEC_PROVIDER(P, SEC, MOD, HOST) N3CATSEC_PROVIDER_T(P, SEC, MOD, HOST, nullptr)
