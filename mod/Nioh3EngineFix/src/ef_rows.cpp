// ef_rows.cpp - the provider of Engine Fix's own menu rows (ef_rows.h).
//
// Saving: a press changes memory only. When the menu closes (commit) a thread writes the keys that differ from what they were before
// the first press since the last save (common/save_diff_calc.h), each only when the file does not hold that value already.
// Mod Forge while the game runs: it touches ".shrine-reload" next to the ini after a write. A thread of ours sees that (no file work on
// the game's frame), reads our keys and applies the ones whose text moved; a row with an unsaved press keeps the player's value.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include "../../common/catsec.h"
#include "../../perf/extraperf.h"
#include "ef_gameopt.h"
#include "ef_rows_catalog.h"
#include "../../common/coremod.h"
#include "../../common/shrine_live.h"
#include "menu_shipped_defaults.h"

namespace efrows {
#include "../../common/save_diff_calc.h"
#include "ef_rows_preset_calc.h"
namespace {
constexpr uint32_t kCatalogKey = 1000;  // keys above this: the catalog rows
constexpr const wchar_t* kAbsent = L"\x01";

SRWLOCK g_lock = SRWLOCK_INIT;
RowHost g_host;
std::wstring g_ini;
std::vector<const Row*> g_rows;
Sink g_base;                // the values before the first press since the last save
Sink g_left;                // what a failed save could not write: the next one takes it along
Sink g_resetOnly;           // rows that cannot be used now, put back to their default: only the ini gets it
Sink g_told;                // what the catalog's rows for the same settings show
std::vector<uint32_t> g_twin;  // per row: the catalog's row for the same setting, 0 = none
uint32_t g_shown = 0;       // our rows at the last count: the catalog's come after them
bool g_dirty = false;
bool g_saving = false;
bool g_ended = false;       // the save before the catalog's has ended the preset (or could not): not a second time
bool g_catalogNext = false; // our save runs or just ended and the menu was told to come back: the catalog's rows are next
std::atomic<uint32_t> g_save{N3SEC_SAVE_IDLE}, g_saveError{0};
std::vector<std::wstring> g_seen;  // per row: the ini text we know

struct Lock {
    bool ok;
    Lock() : ok(TryAcquireSRWLockExclusive(&g_lock) != 0) {}
    ~Lock() { if (ok) ReleaseSRWLockExclusive(&g_lock); }
};

#define ROWLOG(...) do { if (g_host.log) g_host.log("MENU: " __VA_ARGS__); } while (0)

std::wstring Wide(const char* s) { return std::wstring(s, s + strlen(s)); }  // section and key names are ASCII
std::wstring IniText(const char* section, const char* key) {
    if (!section[0]) return kAbsent;  // a row without a key in our ini
    wchar_t b[256];
    GetPrivateProfileStringW(Wide(section).c_str(), Wide(key).c_str(), kAbsent, b, 256, g_ini.c_str());
    return b;
}
const char* Missing(const Row& r, bool full = false) { return r.missing ? r.missing(r, full) : nullptr; }
bool Shown(const Row& r) { return !r.key_only && (!r.shown || r.shown(r)); }
bool Saved(const Row& r) { return !r.w.info && (r.key_only || r.saved_unusable || (Shown(r) && !Missing(r))); }
// The text of the ini (or of the shipped default) as the row's whole number.
int Parse(const Row& r, const wchar_t* text) {
    if (!r.percent) return _wtoi(text);
    const double v = _wtof(text) * 100.0;
    return v > -1e6 && v < 1e6 ? (int)std::lround(v) : 0;
}
// ExtraPerf levels (and XRES, all that Risky and Extreme differ in) load as written only with Preset = 0 (else the file's preset overrides them next launch); XHALF follows.
const wchar_t* const kLevelKeys[] = {L"XCLD", L"XFOG", L"XGI", L"XSHD", L"XSHF", L"XLOD", L"XTER", L"XPRT", L"XAO", L"XFOGS", L"XSSR", L"XRES", nullptr};
const wchar_t* const kLevelCompanions[] = {L"Preset", L"XHALF", nullptr};
const savediff::Group kSaveGroups[] = {{L"ExtraPerf", kLevelKeys, kLevelCompanions}};
Now NowOf(const Row& r) {
    if (const char* why = Missing(r)) {
        Now n;
        n.value = Say(kDim, "%s", why);
        n.usable = false;
        return n;
    }
    return r.now(r);
}
const Row* Find(uint32_t key) {
    for (const Row* r : g_rows)
        if (r->w.key == key) return Shown(*r) ? r : nullptr;
    return nullptr;
}
Sink Collect() {
    Sink out;
    for (const Row* r : g_rows)
        if (Saved(*r)) r->save(*r, out);
    return out;
}
void BeforeEdit() {
    if (!g_dirty) g_base = Collect();
    g_dirty = true;
    if (g_save != N3SEC_SAVE_RUNNING) g_save = N3SEC_SAVE_UNSAVED;
}
uint32_t Twin(const std::wstring& section, const std::wstring& key) {
    for (size_t n = 0; n < g_rows.size(); ++n)
        if (g_twin[n] && key == Wide(g_rows[n]->key) && section == Wide(g_rows[n]->section)) return g_twin[n];
    return 0;
}
std::string Ascii(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? (char)c : '?';
    return s;
}
// Rows of ours that moved: the catalog's row for the same setting shows it too; that of the row just set in any case (it may hold an
// unsaved press of its own). The lock is held.
void TellCatalog(const Row* set = nullptr) {
    Sink now = Collect();
    for (size_t i = 0; i + 2 < now.size(); i += 3) {
        const long t = savediff::Find(g_told, now[i], now[i + 1]);
        const bool same = t >= 0 && g_told[(size_t)t + 2] == now[i + 2];
        if (same && !(set && now[i + 1] == Wide(set->key) && now[i] == Wide(set->section))) continue;
        if (const uint32_t twin = Twin(now[i], now[i + 1])) catalog::Follow(twin, Ascii(now[i + 2]), true);
    }
    g_told = std::move(now);
}
int Default(const Row& r) { return Parse(r, Wide(shipped_defaults::Get(r.section, r.key, "0")).c_str()); }
void LogRow(const Row& r) { ROWLOG("%s%s%s -> %s", r.w.label, r.w.tech[0] ? " " : "", r.w.tech, NowOf(r).value.s); }

// ---- the callbacks (the lock is only tried: a busy lock = ask again)
int Count(uint32_t* n) {
    if (!n) return N3SEC_BAD_ARG;
    uint32_t cat = 0;
    if (const int r = catalog::Count(&cat)) return r;
    Lock l;
    if (!l.ok) return N3SEC_BUSY;
    g_shown = 0;
    for (const Row* r : g_rows) g_shown += Shown(*r) ? 1 : 0;
    *n = g_shown + cat;
    return N3SEC_OK;
}
int RowAt(uint32_t i, N3SectionRow* o, uint32_t bytes) {
    if (!o || bytes < N3SECTIONS_ROW_V1_SIZE) return N3SEC_BAD_ARG;
    uint32_t shown = 0;
    {
        Lock l;
        if (!l.ok) return N3SEC_BUSY;
        shown = g_shown;
        const uint32_t own = i;
        for (const Row* r : g_rows) {
            if (own >= shown) break;
            if (!Shown(*r) || i--) continue;
            const Now now = NowOf(*r);
            Fill(r->w, now, o, bytes);
            if (r->w.reset && !Missing(*r) && now.raw != Default(*r)) o->flags |= N3SEC_ROW_NOT_DEFAULT;
            if (const char* why = Missing(*r, true)) snprintf(o->what, sizeof o->what, "%s", why);
            return N3SEC_OK;
        }
    }
    if (i < shown) return N3SEC_NO_ROW;
    const int res = catalog::Row(i - shown, o, bytes);
    if (res == N3SEC_OK && std::find(g_twin.begin(), g_twin.end(), o->key) != g_twin.end()) o->flags &= ~N3SEC_ROW_NOT_DEFAULT;  // our own row counts it
    if (res == N3SEC_OK) o->key += kCatalogKey;
    return res;
}
int Change(uint32_t key, int32_t dir, char* note, uint32_t cap) {
    if (note && cap) note[0] = 0;
    Lock l;
    if (!l.ok) return N3SEC_BUSY;
    if (key > kCatalogKey) return catalog::Change(key - kCatalogKey, dir, note, cap);
    const Row* r = Find(key);
    if (!r) return N3SEC_NO_ROW;
    if (r->w.info) return N3SEC_BAD_ARG;
    if (Missing(*r) && (dir != N3SEC_DIR_RESET || r->saved_unusable)) return N3SEC_UNAVAILABLE;
    if (dir == N3SEC_DIR_RESET && !r->w.reset) return N3SEC_BAD_ARG;
    BeforeEdit();
    if (Missing(*r)) {
        for (const char* t : {r->section, r->key, shipped_defaults::Get(r->section, r->key, "0")}) g_resetOnly.push_back(Wide(t));
        return N3SEC_OK;
    }
    if (dir == N3SEC_DIR_RESET) {
        r->reset(*r, Default(*r));
        TellCatalog(r);
        return N3SEC_OK;
    }
    if (r->press) r->press(*r, dir);
    else r->set(*r, r->next(*r, r->now(*r).raw, dir));
    TellCatalog(r);
    LogRow(*r);
    return N3SEC_OK;
}
int SetRaw(uint32_t key, const char* raw, char* note, uint32_t cap) {
    if (note && cap) note[0] = 0;
    Lock l;
    if (!l.ok) return N3SEC_BUSY;
    if (key > kCatalogKey) return catalog::SetRaw(key - kCatalogKey, raw, note, cap);
    const Row* r = Find(key);
    if (!r) return N3SEC_NO_ROW;
    if (r->w.info) return N3SEC_BAD_ARG;
    if (Missing(*r)) return N3SEC_UNAVAILABLE;
    int v = 0;
    if (!Whole(raw, v)) return N3SEC_BAD_ARG;
    BeforeEdit();
    r->set(*r, v);
    TellCatalog(r);
    LogRow(*r);
    return N3SEC_OK;
}
int Reset(char* note, uint32_t cap) {
    uint32_t n = 0;
    std::vector<uint32_t> keys;
    {
        Lock l;
        if (!l.ok) return N3SEC_BUSY;
        for (const Row* r : g_rows)
            if (r->w.reset) keys.push_back(r->w.key);
    }
    for (uint32_t k : keys)
        if (Change(k, N3SEC_DIR_RESET, nullptr, 0) == N3SEC_OK) ++n;
    uint32_t cat = 0;
    catalog::Count(&cat);
    for (uint32_t k = 1; k <= cat; ++k)
        if (Change(kCatalogKey + k, N3SEC_DIR_RESET, nullptr, 0) == N3SEC_OK) ++n;
    if (note && cap) snprintf(note, cap, "Restored %u settings.", n);
    return N3SEC_OK;
}
int Help(uint32_t key, N3SectionHelp* o, uint32_t bytes) {
    if (key > kCatalogKey) return catalog::Help(key - kCatalogKey, o, bytes);
    if (!o || bytes < (uint32_t)sizeof *o) return N3SEC_BAD_ARG;
    Lock l;
    if (!l.ok) return N3SEC_BUSY;
    const Row* r = Find(key);
    if (!r) return N3SEC_NO_ROW;
    memset(o, 0, sizeof *o);
    snprintf(o->what, sizeof o->what, "%s", Missing(*r) ? Missing(*r, true) : r->w.what);
    snprintf(o->effect, sizeof o->effect, "%s", Missing(*r) ? "" : r->w.effect);
    return N3SEC_OK;
}
int Choice(uint32_t key, uint32_t i, char* raw, uint32_t rc, char* shown, uint32_t sc) {
    return key > kCatalogKey ? catalog::Choice(key - kCatalogKey, i, raw, rc, shown, sc) : N3SEC_BAD_ARG;
}

struct Job {
    std::wstring ini;
    Sink keys;
};
DWORD SaveRun(const Job* job) {  // one try; 0 or the first error
    DWORD err = 0;
    size_t wrote = 0, same = 0;
    GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, job->ini.c_str());  // drop the cached view
    for (size_t i = 0; i + 2 < job->keys.size(); i += 3) {
        const wchar_t *s = job->keys[i].c_str(), *k = job->keys[i + 1].c_str(), *v = job->keys[i + 2].c_str();
        wchar_t cur[256];
        GetPrivateProfileStringW(s, k, kAbsent, cur, 256, job->ini.c_str());
        if (!wcscmp(cur, v)) ++same;
        else if (WritePrivateProfileStringW(s, k, v, job->ini.c_str())) ++wrote;
        else if (!err) err = GetLastError();
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, job->ini.c_str());
    if (err) ROWLOG("save: %zu of %zu keys written, first error %lu", wrote, job->keys.size() / 3, err);
    else ROWLOG("save: %zu keys written to the ini (%zu already held that value)", wrote, same);
    return err;
}
DWORD WINAPI SaveThread(void* p) {
    Job* job = static_cast<Job*>(p);
    DWORD err = SaveRun(job);
    for (int i = 1; err && i < savediff::kSaveTries; ++i) {  // keys already written are left alone
        Sleep(savediff::kSavePauseMs);
        err = SaveRun(job);
    }
    AcquireSRWLockExclusive(&g_lock);
    for (size_t i = 0; i + 2 < job->keys.size() && !err; i += 3)  // our own write is no news
        for (size_t n = 0; n < g_rows.size(); ++n)
            if (job->keys[i] == Wide(g_rows[n]->section) && job->keys[i + 1] == Wide(g_rows[n]->key)) g_seen[n] = job->keys[i + 2];
    if (err) {  // still unsaved: closing the menu tries again
        savediff::AddUnsaved(g_left, job->keys);
        if (!g_dirty) g_base = Collect();
        g_dirty = true;
    }
    std::string v;
    for (size_t i = 0; i + 2 < job->keys.size() && !err; i += 3)  // keys written along (a level sets Preset = 0) and defaults of rows that cannot be used
        if (const uint32_t twin = Twin(job->keys[i], job->keys[i + 1]); twin && !catalog::Unsaved(twin, v) && v != Ascii(job->keys[i + 2]))
            catalog::Follow(twin, Ascii(job->keys[i + 2]), false);
    g_saveError = err;
    g_save = err ? N3SEC_SAVE_FAILED : g_dirty ? N3SEC_SAVE_UNSAVED : N3SEC_SAVE_OK;
    ReleaseSRWLockExclusive(&g_lock);
    delete job;
    return 0;
}
int FilePreset() { return (int)GetPrivateProfileIntW(L"ExtraPerf", L"Preset", 0, g_ini.c_str()); }
bool EndsPreset(int preset, const Sink& keys) {
    return preset > 0 && (savediff::Find(keys, L"ExtraPerf", L"Preset") >= 0 ||
                          presetleave::SetByHand(keys, extraperf::PresetWantsWorldShading(preset), extraperf::PresetRdPct(preset) > 0));
}
// The same for what was set on the "All config" pages: the catalog writes only the keys set there. A preset set there stays.
bool CatalogEndsPreset() {
    Sink set;
    std::string v;
    for (size_t n = 0; n < g_rows.size(); ++n)
        if (g_twin[n] && catalog::Unsaved(g_twin[n], v)) PutText(set, g_rows[n]->section, g_rows[n]->key, Wide(v.c_str()));
    if (set.empty() || savediff::Find(set, L"ExtraPerf", L"Preset") >= 0) return false;
    const int preset = FilePreset();
    if (preset <= 0 || savediff::Find(Collect(), L"ExtraPerf", L"Preset") < 0) return false;  // no lever found: the preset's keys are not ours to write
    for (size_t i = 0; i + 2 < set.size(); i += 3)
        if (savediff::Triggers(kSaveGroups[0], set[i], set[i + 1])) return true;
    return EndsPreset(preset, set);
}
// What a save writes: the keys the player changed; all a preset decides when it ends one that stands in the ini.
Sink ToSave(bool ends) {
    const Sink now = Collect();
    auto pick = [&](const Sink& base) { return savediff::Pick(base, true, now, kSaveGroups, sizeof kSaveGroups / sizeof kSaveGroups[0]); };
    const Sink keys = pick(g_base);
    return ends || EndsPreset(FilePreset(), keys) ? pick(presetleave::Without(g_base)) : keys;
}
int CommitCatalog() {
    std::string v;
    for (size_t n = 0; n < g_rows.size(); ++n)  // our own write is no news
        if (g_twin[n] && catalog::Unsaved(g_twin[n], v)) g_seen[n] = Wide(v.c_str());
    return catalog::Commit();
}
int Commit() {
    Lock l;
    if (!l.ok || g_save == N3SEC_SAVE_RUNNING) return N3SEC_BUSY;
    N3SectionStatus cat{};
    if (catalog::Status(&cat, sizeof cat) || cat.save == N3SEC_SAVE_RUNNING) return N3SEC_BUSY;  // one writer of the file at a time
    if (g_ini.empty()) return N3SEC_OK;
    if (g_catalogNext && g_save == N3SEC_SAVE_FAILED) {  // ours could not be written: not again before the next close, or this never ends
        const int r = CommitCatalog();
        if (r != N3SEC_BUSY) g_catalogNext = g_ended = false;
        return r;
    }
    g_catalogNext = false;
    const bool ends = !g_ended && CatalogEndsPreset();
    if (!g_dirty && !ends) {
        g_ended = false;
        return CommitCatalog();
    }
    if (!g_dirty) g_base = Collect();
    Job* job = new Job{g_ini, {}};
    g_saving = true;
    job->keys = ToSave(ends);
    g_saving = false;
    job->keys.insert(job->keys.end(), g_resetOnly.begin(), g_resetOnly.end());
    savediff::AddUnsaved(job->keys, g_left);
    ROWLOG("save: writing %zu changed keys", job->keys.size() / 3);
    for (size_t i = 0; i + 2 < job->keys.size() && i < 3 * 24; i += 3)
        ROWLOG("save:   [%ls] %ls = %ls", job->keys[i].c_str(), job->keys[i + 1].c_str(), job->keys[i + 2].c_str());
    if (HANDLE t = CreateThread(nullptr, 0, SaveThread, job, 0, nullptr)) {
        g_save = N3SEC_SAVE_RUNNING;  // the thread needs the lock before it can change this
        g_dirty = false;
        g_ended = ends;
        g_resetOnly.clear();
        g_left.clear();
        CloseHandle(t);
        g_catalogNext = cat.save == N3SEC_SAVE_UNSAVED || cat.save == N3SEC_SAVE_FAILED;
        return g_catalogNext ? N3SEC_BUSY : N3SEC_OK;
    }
    g_saveError = GetLastError();
    g_save = N3SEC_SAVE_FAILED;
    delete job;
    return CommitCatalog();  // ours are still unsaved: the next close tries again
}
int Status(N3SectionStatus* o, uint32_t bytes) {
    if (const int r = catalog::Status(o, bytes)) return r;
    const uint32_t mine = g_save;
    auto rank = [](uint32_t s) { return s == N3SEC_SAVE_RUNNING ? 4 : s == N3SEC_SAVE_FAILED ? 3 : s == N3SEC_SAVE_UNSAVED ? 2 : s == N3SEC_SAVE_OK ? 1 : 0; };
    if (rank(mine) >= rank(o->save)) {
        o->save = mine;
        o->save_error = g_saveError;
    }
    StatsLines(*o);
    return N3SEC_OK;
}

const N3SectionProvider kTable = {N3_SVC_HDR(N3SectionProvider, N3_SECTIONS_VERSION), "EngineFix", "EngineFix.Game", N3SEC_CAP_LARGE | N3SEC_CAP_STAYS, 0,
                                  Count, RowAt, Change, Reset, nullptr, Help, Choice, SetRaw, Commit, Status, nullptr};

// ---- Mod Forge edits
void TakeFile() {  // watch thread
    GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, g_ini.c_str());  // drop the cached view
    catalog::TakeFile();  // all reading comes first: once a change shows, nobody holds the file
    std::vector<std::wstring> now;
    for (const Row* r : g_rows) now.push_back(IniText(r->section, r->key));  // g_rows never changes after Start
    AcquireSRWLockExclusive(&g_lock);  // short: the menu asks again next frame
    const Sink before = Collect();
    for (size_t i = 0; i < g_rows.size(); ++i) {
        const Row& r = *g_rows[i];
        if (now[i] == g_seen[i]) continue;
        g_seen[i] = now[i];
        if (!r.file || !(r.key_only || Shown(r)) || Missing(r) || now[i] == kAbsent) continue;
        const long b = g_dirty ? savediff::Find(g_base, Wide(r.section), Wide(r.key)) : -1;
        const long w = b < 0 ? -1 : savediff::Find(before, Wide(r.section), Wide(r.key));
        if (w >= 0 && g_base[(size_t)b + 2] != before[(size_t)w + 2]) continue;  // an unsaved press wins
        r.file(r, Parse(r, now[i].c_str()));
        ROWLOG("Shrine live: [%s] %s -> %ls", r.section, r.key, now[i].c_str());
    }
    if (g_dirty) savediff::Absorb(g_base, before, Collect());  // these moves are the file's, not the player's
    TellCatalog();
    ReleaseSRWLockExclusive(&g_lock);
}
DWORD WINAPI WatchThread(void*) {
    const std::wstring trigger = shrine_live::TriggerPathForIni(g_ini);
    shrine_live::FileStamp last = shrine_live::StatFile(trigger);
    for (;;) {
        Sleep(500);
        StatsTick();
        gameopt::Poll();
        GpuPoll();
        if (g_ini.empty()) continue;
        const shrine_live::FileStamp now = shrine_live::StatFile(trigger);
        if (now == last) continue;
        last = now;
        if (now.exists) TakeFile();
    }
}
DWORD WINAPI PublishThread(void*) {
    for (int i = 0; i < 240; ++i, Sleep(500)) {
        const Nioh3CoreApi* c = CoreApi();
        if (!NIOH3_CORE_HAS_V4(c)) continue;
        const int ok = c->svc_publish("section.EngineFix.Game.EngineFix", N3_SECTIONS_VERSION, &kTable, (uint32_t)sizeof kTable, "EngineFix");
        if (!ok) ROWLOG("Engine Fix's rows were not accepted by Core");
        return 0;
    }
    return 0;
}
void Thread(LPTHREAD_START_ROUTINE fn) {
    if (HANDLE t = CreateThread(nullptr, 0, fn, nullptr, 0, nullptr)) CloseHandle(t);
}
}  // namespace

const RowHost& Host() { return g_host; }
bool SetTwin(const char* section, const char* key, int v) {
    for (const Row* r : g_rows) {
        if (strcmp(r->section, section) || strcmp(r->key, key)) continue;
        if (!Shown(*r) || Missing(*r)) return false;
        BeforeEdit();
        r->set(*r, v);
        TellCatalog(r);
        return true;
    }
    return false;
}
bool Saving() { return g_saving; }
const wchar_t* IniPath() { return g_ini.c_str(); }
void PutText(Sink& out, const char* section, const char* key, const std::wstring& v) {
    out.push_back(Wide(section));
    out.push_back(Wide(key));
    out.push_back(v);
}
int Flip(const Row&, int cur, int) { return !cur; }
void ResetSwitch(const Row& r, int v) { r.set(r, v == 1); }
void Put(Sink& out, const char* section, const char* key, int v) { PutText(out, section, key, std::to_wstring(v)); }
void SaveNow(const Row& r, Sink& out) {
    const int v = r.now(r).raw;
    if (!r.percent) return Put(out, r.section, r.key, v);
    wchar_t t[16];
    swprintf(t, 16, L"%.2f", v / 100.0);
    PutText(out, r.section, r.key, t);
}
const char* HookMissing() { return Host().knownBuild ? "hook was not found - see the log" : "not found on this game version - see the log"; }
const N3SectionProvider* Table() { return &kTable; }

void Start(const RowHost& host) {
    if (!g_rows.empty()) return;
    g_host = host;
    g_ini = host.iniPath ? host.iniPath : L"";
    g_host.iniPath = nullptr;  // not kept: g_ini holds the copy
    GameStart();
    CpuStart(g_ini.c_str());
    ExpStart(g_ini.c_str());
    FgStart(g_ini.c_str());
    VrsStart();
    const Page pages[] = {GameRows(), CpuRows(), ExpRows(), FgRows(), VrsRows(), GpuRows()};
    for (const Page& p : pages)
        for (int i = 0; i < p.n; ++i) g_rows.push_back(&p.rows[i]);
    for (const Row* r : g_rows) g_seen.push_back(IniText(r->section, r->key));
    catalog::Start(g_ini.c_str());
    for (const Row* r : g_rows) g_twin.push_back(catalog::Find(r->section, r->key));
    g_told = Collect();
    Thread(PublishThread);
    Thread(WatchThread);
}

}  // namespace efrows
