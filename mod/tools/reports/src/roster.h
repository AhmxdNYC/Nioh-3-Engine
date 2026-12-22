// roster.h - our modules as the crash report names them: read from Core's "modules" table (shared/abi/modules_abi.h), no list here.
// A mod gets its settings and DLL hash into the report with ReportIni=1 in its manifest. Used by crashblame ("ours" names), crashreport
// (sha list, settings sections), crashupload (versions, settings, log tails) and reportsend (log paths, versions).
// Seed() asks Core for the table: Start, background threads and the Report box. Everything else only reads what Seed() kept and the
// table's fixed rows (no lock, no allocation), so a crash may call it. No table (no Core, or an older one): only Engine Fix is known.
#pragma once
#include <windows.h>
#include <cwchar>
#include <string>
#include "module_table.h"
#include "roster_path_calc.h"
#include "../../../common/engine_paths.h"
#include "../../../shared/report_ctx.h"

namespace roster {

constexpr size_t kCap = MAX_PATH * 2;
constexpr const wchar_t* kMain = L"EngineFix";
inline const N3ModulesApi* volatile g_api = nullptr;
inline wchar_t g_root[kCap];  // engine root (common/engine_paths.h), trailing backslash
inline volatile LONG g_rootReady = 0;

inline void Seed() {
    if (!g_api) g_api = module_table::Api();
    if (g_rootReady) return;
    wchar_t exe[kCap];
    const DWORD n = N3P_EngineExeW(exe, (DWORD)kCap);
    if (n && n < kCap && roster_path::FolderOf(exe, n, g_root, kCap)) InterlockedExchange(&g_rootReady, 1);
}

inline int32_t Count() { const N3ModulesApi* t = g_api; return t ? t->count() : 0; }
inline const N3ModuleInfo* Row(int32_t i) { const N3ModulesApi* t = g_api; return t ? t->get(i, sizeof(N3ModuleInfo)) : nullptr; }

// `file` is "Nioh3<key>.dll" or, in an old install, "Nioh3<key>.asi" (any case).
inline bool IsFile(const wchar_t* file, const wchar_t* key) {
    const size_t k = wcslen(key);
    return file && !_wcsnicmp(file, L"Nioh3", 5) && !_wcsnicmp(file + 5, key, k) && (!_wcsicmp(file + 5 + k, L".dll") || !_wcsicmp(file + 5 + k, L".asi"));
}

// One of our modules. files = the row with its files: normally m itself, or the old .asi in the game folder that has its place.
struct Entry { const N3ModuleInfo* m; const N3ModuleInfo* files; };
inline Entry At(int32_t i) {
    const N3ModuleInfo* m = Row(i);
    if (!N3ModMayRead(m) || (m->flags & N3MOD_F_OLD_COPY)) return {nullptr, nullptr};
    const bool notHere = m->state == N3MOD_SKIPPED || m->state == N3MOD_MISSING;
    for (int32_t k = 0, n = Count(); k < n; ++k) {
        const N3ModuleInfo* o = Row(k);
        if (N3ModMayRead(o) && (o->flags & N3MOD_F_OLD_COPY) && !strcmp(o->name, m->name) && (notHere || o->image)) return {m, o};
    }
    if (m->state == N3MOD_SKIPPED) return {nullptr, nullptr};  // a second folder of the same name
    return {m, m};
}
inline Entry ByKey(const wchar_t* key) {
    for (int32_t i = 0, n = Count(); i < n; ++i) {
        const Entry e = At(i);
        if (e.m && IsFile(e.m->dll, key)) return e;
    }
    return {nullptr, nullptr};
}
inline bool SharesIni(const Entry& e) { return e.m && (e.m->flags & N3MOD_F_REPORT_INI) && e.files->ini[0]; }
// Its log belongs to this session: a mod that is off or was not loaded may have an old one. (The state of an old .asi is not known.)
inline bool Runs(const Entry& e) {
    if (!e.m) return false;
    const int32_t s = e.files->state;
    return (e.files->flags & N3MOD_F_OLD_COPY) || s == N3MOD_LOADING || s == N3MOD_LOADED || s == N3MOD_FAULTED;
}

inline const wchar_t* NameOf(const wchar_t* path) {
    const wchar_t* b = path;
    for (const wchar_t* q = path; *q; ++q) if (roster_path::IsSep(*q)) b = q + 1;
    return b;
}
inline bool FileThere(const wchar_t* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
// Where the row's file `full` (its ini / log) is now: there, else in the engine root (not moved to the mod's folder yet), else in
// ownDir (the caller's folder). None: the place it belongs. false = the row names none.
inline bool Find(const wchar_t* full, const wchar_t* ownDir, wchar_t* out, size_t cap) {
    wchar_t dir[kCap];
    if (!full || !full[0] || !roster_path::FolderOf(full, wcslen(full), dir, kCap)) { if (cap) out[0] = 0; return false; }
    const wchar_t* dirs[3] = {dir, g_rootReady ? g_root : nullptr, ownDir};
    return roster_path::Pick(dirs, 3, NameOf(full), FileThere, out, cap) >= 0;
}

// A module without a version resource (an old build, or one already unloaded) is ours only under the file name of one of our mods.
inline bool IsOurName(const char* n) {
    if (!n) return false;
    wchar_t w[96];
    size_t k = 0;
    for (; n[k] && k + 1 < 96; ++k) w[k] = (unsigned char)n[k] < 128 ? (wchar_t)n[k] : L'?';
    w[k] = 0;
    if (n[k]) return false;
    if (IsFile(w, kMain)) return true;
    for (int32_t i = 0, c = Count(); i < c; ++i) {
        const N3ModuleInfo* m = Row(i);
        if (!N3ModMayRead(m) || _wcsnicmp(m->dll, L"Nioh3", 5) != 0) continue;
        const wchar_t* dot = wcsrchr(m->dll, L'.');
        const size_t stem = dot ? (size_t)(dot - m->dll) : wcslen(m->dll);
        if (k == stem + 4 && !_wcsnicmp(w, m->dll, stem) && (!_wcsicmp(w + stem, L".dll") || !_wcsicmp(w + stem, L".asi"))) return true;
    }
    return false;
}

// These two also publish the version of the running build (shared/report_ctx.h); it wins over the table's, which is the manifest's.
struct CtxVersion { const wchar_t* key; const char* ctx; bool dotted; };
inline constexpr CtxVersion kCtxVersions[] = {{L"BossRematch", N3_REPORT_BR_VERSION, true}, {L"Training", N3_REPORT_TR_VERSION, false}};
inline const CtxVersion* CtxVersionOf(const wchar_t* file) {
    for (const CtxVersion& v : kCtxVersions) if (IsFile(file, v.key)) return &v;
    return nullptr;
}

// "BossRematch" -> "Boss Rematch"
inline void Spaced(const char* in, char* out, size_t cap) {
    size_t k = 0;
    for (const char* p = in; *p && k + 2 < cap; ++p) {
        if (p != in && *p >= 'A' && *p <= 'Z' && p[-1] >= 'a' && p[-1] <= 'z') out[k++] = ' ';
        out[k++] = *p;
    }
    out[k] = 0;
}
// Section title of a settings file: "Boss Rematch settings (Nioh3BossRematch.ini)". Engine Fix's has always been "mod settings (...)".
inline void SettingsTitle(const N3ModuleInfo& m, const wchar_t* iniName, char* out, size_t cap) {
    char name[96] = "mod";
    if (!IsFile(m.dll, kMain)) Spaced(m.name, name, sizeof name);
    snprintf(out, cap, "%s settings (%ls)", name, iniName);
}
inline std::string PlainName(const N3ModuleInfo& m) {  // "PlayerLog" -> "player log". Allocates: the Report box only
    char name[96];
    Spaced(m.name, name, sizeof name);
    std::string s = name;
    for (char& c : s) c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
    return s;
}

}  // namespace roster
