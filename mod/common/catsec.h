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

// One write to an ini from a save thread. Another program or thread may have the file open this moment (Mod Forge, a virus scanner,
// another save): asked again for up to half a second. 0 = written, else the last error.
template <class Write>
inline DWORD WriteWaiting(Write&& write) {
    for (int i = 0;; ++i) {
        if (write()) return 0;
        const DWORD e = GetLastError();
        if (i >= 25 || (e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION && e != ERROR_ACCESS_DENIED)) return e ? e : ERROR_WRITE_FAULT;
        Sleep(20);
    }
}

// The file's text of many rows: GetPrivateProfileString opens the file for every key, which takes seconds for a big catalog while a
// virus scanner looks on. One read per section here, with the same rules: the first key of that name, no quotes around a value.
class SectionText {
  public:
    explicit SectionText(const std::wstring& ini) : ini_(ini) {}
    std::wstring Get(const std::wstring& section, const std::wstring& key, const std::wstring& missing) {
        size_t s = 0;
        while (s < read_.size() && read_[s].first != section) ++s;
        if (s == read_.size()) read_.push_back({section, Lines(section)});
        for (const auto& kv : read_[s].second)
            if (!lstrcmpiW(kv.first.c_str(), key.c_str())) return kv.second;
        return missing;
    }

  private:
    using Pairs = std::vector<std::pair<std::wstring, std::wstring>>;
    static std::wstring Trim(const std::wstring& t) {
        const size_t a = t.find_first_not_of(L" \t"), b = t.find_last_not_of(L" \t");
        return a == std::wstring::npos ? L"" : t.substr(a, b - a + 1);
    }
    Pairs Lines(const std::wstring& section) const {
        Pairs out;
        std::wstring b(4096, L'\0');
        DWORD n = 0;
        while (!ini_.empty() && (n = GetPrivateProfileSectionW(section.c_str(), b.data(), (DWORD)b.size(), ini_.c_str())) == b.size() - 2 && b.size() < 1u << 20)
            b.resize(b.size() * 2);
        for (const wchar_t* p = b.c_str(); n && *p; p += wcslen(p) + 1) {
            const std::wstring line = p;
            const size_t eq = line.find(L'=');
            if (eq == std::wstring::npos || Trim(line)[0] == L';') continue;
            std::wstring v = Trim(line.substr(eq + 1));
            if (v.size() > 1 && (v[0] == L'"' || v[0] == L'\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
            out.push_back({Trim(line.substr(0, eq)), v.substr(0, 255)});
        }
        return out;
    }
    const std::wstring& ini_;
    std::vector<std::pair<std::wstring, Pairs>> read_;
};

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
    // Before the section is published: only Reload() reads the file again, so no menu call ever does file work for a big catalog.
    void ReloadOnly(bool on) { reloadOnly_ = on; }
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
    // The mod's own thread: read every row again now. The file is read before the lock is taken.
    void Reload() {
        std::vector<std::string> now;
        SectionText file(ini_);
        for (int i = 0; i < n_; ++i) now.push_back(FromFile(file, defs_[i]));
        AcquireSRWLockExclusive(&lock_);
        for (size_t i = 0; i < now.size(); ++i) Take(i, std::move(now[i]));
        ReleaseSRWLockExclusive(&lock_);
    }
    // By a row's key: its value now, and whether a press on it waits for the next save.
    std::string Now(uint32_t key) {
        AcquireSRWLockShared(&lock_);
        std::string v = key && key <= (uint32_t)n_ ? value_[key - 1] : "";
        ReleaseSRWLockShared(&lock_);
        return v;
    }
    bool Unsaved(uint32_t key) {
        AcquireSRWLockShared(&lock_);
        const bool u = key && key <= (uint32_t)n_ && unsaved_[key - 1];
        ReleaseSRWLockShared(&lock_);
        return u;
    }
    // The same setting changed in a row of the mod's own, which applies and saves it: this row only shows the value. running = the
    // game goes by it now, so no restart is needed for it.
    void Follow(uint32_t key, const std::string& v, bool running) {
        AcquireSRWLockExclusive(&lock_);
        if (key && key <= (uint32_t)n_) {
            value_[key - 1] = v;
            if (running) launch_[key - 1] = v;
            unsaved_[key - 1] = 0;
            ++rev_;
            bool left = false;
            for (char u : unsaved_) left |= u != 0;
            if (!left && save_ == N3SEC_SAVE_UNSAVED) save_ = N3SEC_SAVE_IDLE;
        }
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
            if (const DWORD e = WriteWaiting([&] { return s.Write(d, job->rows[k].second); })) {
                ok[k] = 0;
                if (!err) err = e;
            }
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
        return Ascii(b);
    }
    static std::string Ascii(const std::wstring& w) {
        std::string v;
        for (wchar_t c : w) v += c < 128 ? (char)c : '?';
        return v;
    }
    static std::string FromFile(SectionText& file, const setting_ui::Def& d) {
        return Ascii(file.Get(Wide(d.section), Wide(d.key), Wide(d.initial)));
    }
    void ReadAllLocked() {
        SectionText file(ini_);
        for (int i = 0; i < n_; ++i) Take((size_t)i, FromFile(file, defs_[i]));
    }
    void Take(size_t i, std::string&& v) {  // the file's value; an unsaved press keeps the player's
        if (unsaved_[i] || v == value_[i]) return;
        value_[i] = std::move(v);
        ++rev_;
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
        if (reloadOnly_ || now - checked_ < 500) return;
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
    bool late_ = false, reloadOnly_ = false;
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
