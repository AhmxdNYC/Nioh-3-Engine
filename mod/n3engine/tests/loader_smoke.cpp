// Offline loader smoke (#162900). Run from a staged fake game root holding this exe, Nioh3Engine.asi, Common/Core.dll,
// stub dlls for ColorFilters/Diagnostics/FramePacing/Streaming/FpsShaders/EngineFix/BossInsert/SoulCores/EnemyAI/StyleMeter/FrameMeter/ArtsProficiency/PlayerLog/TokoyamiWatch/Training/CamKi/Jumpscare/BossRush (CombatFlow missing on purpose).
// Expects in Nioh3Engine.log: those modules loaded with init 7, CombatFlow missing.
// "dbl": leftover root Nioh3ColorFilters.asi, Nioh3Diagnostics.asi, Nioh3FramePacing.asi, Nioh3Streaming.asi, Nioh3FpsShaders.asi, Nioh3Training.asi, Nioh3StyleMeter.asi, Nioh3FrameMeter.asi and Nioh3CamKiProbe.asi are skipped once each (TASK #196308).
#undef NDEBUG
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <share.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <thread>
#include <vector>
#include "../src/core_api.h"
#include "../src/startgate.h"
#include "../../shared/abi/combos_abi.h"
#include "../../shared/abi/pages_abi.h"
#include "../../shared/abi/modules_abi.h"
#include "../../shared/abi/start_abi.h"
#include "../../shared/n3manifest.h"
#include "../../shared/n3modlist.h"
#include "../../shared/plugins_wait.h"

static const N3ModuleInfo* ModRow(const N3ModulesApi* m, const char* name) {
    for (int i = 0; m && i < m->count(); ++i) { const N3ModuleInfo* r = m->get(i, sizeof *r); if (r && !strcmp(r->name, name)) return r; }
    return nullptr;
}
// what must hold for every row: the size and time of the file it names, no NULL text, nothing left half loaded
static void CheckModules(const N3ModulesApi* m, const std::wstring& root, int& bad) {
    for (int i = 0; i < m->count(); ++i) {
        const N3ModuleInfo* r = m->get(i, sizeof *r);
        if (!r || !r->name || !r->version || !r->folder || !r->dll || !r->ini || !r->log || !r->report_file || !r->file) { printf("FAIL modules: row %d has a NULL\n", i); ++bad; continue; }
        WIN32_FILE_ATTRIBUTE_DATA d = {};
        const std::wstring full = std::wstring(r->folder) + r->dll;
        const bool there = GetFileAttributesExW(full.c_str(), GetFileExInfoStandard, &d) != 0;
        const ULARGE_INTEGER t = {{d.ftLastWriteTime.dwLowDateTime, d.ftLastWriteTime.dwHighDateTime}};
        if (_wcsicmp(full.c_str(), (root + L"\\" + std::wstring(r->file, r->file + strlen(r->file))).c_str()) || r->file_size != d.nFileSizeLow || r->file_time != t.QuadPart ||
            (r->state == N3MOD_MISSING) == there || r->state == N3MOD_LOADING || (r->state == N3MOD_WAITING && !(r->flags & N3MOD_F_OLD_COPY)) ||
            (r->state == N3MOD_LOADED && !r->image)) { printf("FAIL modules: row %d %s state %d size %llu\n", i, r->file, (int)r->state, (unsigned long long)r->file_size); ++bad; }
    }
    if (m->get(m->count(), 8) || m->get(-1, 8) || m->get(0, sizeof(N3ModuleInfo) + 1)) { puts("FAIL modules: a row that is not there"); ++bad; }
}
// want: "Mods\\X\\X.dll" -> state, fault code; for the modes that only look at the log otherwise
struct WantRow { const char* file; int state; uint32_t code; };
static void WantRows(const std::wstring& root, const WantRow* w, size_t n, int& bad) {
    HMODULE core = GetModuleHandleW(L"Core.dll");
    auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* a = get ? get(4) : nullptr;
    const N3ModulesApi* m = a ? (const N3ModulesApi*)a->svc_get(N3_MODULES_SVC, 1, nullptr) : nullptr;
    if (!m) { puts("FAIL no modules service"); ++bad; return; }
    CheckModules(m, root, bad);
    for (size_t k = 0; k < n; ++k) {
        int seen = 0;
        for (int i = 0; i < m->count(); ++i) {
            const N3ModuleInfo* r = m->get(i, sizeof *r);
            if (!r || _stricmp(r->file, w[k].file)) continue;
            ++seen;
            if (r->state != w[k].state || r->fault_code != w[k].code) { printf("FAIL modules: %s state %d code %08X\n", r->file, (int)r->state, (unsigned)r->fault_code); ++bad; }
        }
        if (seen != 1) { printf("FAIL modules: %s has %d rows\n", w[k].file, seen); ++bad; }
    }
}

static std::string ReadAll(const wchar_t* p) {
    if (const HMODULE core = GetModuleHandleW(L"Core.dll"))  // Core writes its log on a thread of its own
        if (const auto sync = (int (*)(uint32_t))GetProcAddress(core, "Nioh3Core_LogSync")) sync(5000);
    std::string s;
    FILE* f = nullptr;
    // _wfsopen + _SH_DENYNO: _wfopen_s opens with _SH_SECURE (no other writer), so a poll that landed while the loader was
    // logging made its fopen("a") fail and those lines were lost (flaky "missing" FAILs)
    f = _wfsopen(p, L"rb", _SH_DENYNO);
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}

// "tools" (Core v4): a fake game pump call in this exe's code section, matching the tick pattern exactly once (n3svc::kTickPattern).
// Core chains its E8; the test then "is the game": it calls whatever the E8 now points to and checks the subscribers ran in order.
#pragma section(".text")
__declspec(allocate(".text")) static unsigned char g_fake_pump[] = {
    0xE8, 0, 0, 0, 0, 0x48, 0x8B, 0xD3, 0xE8, 0, 0, 0, 0, 0x48, 0x8B, 0x0D, 0x11, 0x22, 0x33, 0x44, 0xC3, 0xCC, 0xCC, 0xCC};
static volatile long g_pump_native_calls;
static uint64_t FakeNativePump(uint64_t c, uint64_t d, uint64_t r8, uint64_t r9) {
    InterlockedIncrement(&g_pump_native_calls);
    return c + d + r8 + r9;
}
static char g_tick_trace[64];
static void TickA(void* ctx) { size_t n = strlen(g_tick_trace); if (n < 60) { g_tick_trace[n] = *(const char*)ctx; g_tick_trace[n + 1] = 0; } }
static void TickFault(void*) { volatile int* z = nullptr; *z = 1; }
static int RunTools(const std::wstring& root, const std::wstring& log);
static int RunFaults(const std::wstring& root, const std::wstring& log, const std::wstring& stub, bool reports);

static int RunGate(const std::wstring& root, const std::wstring& log, const std::wstring& stub, const std::string& what);
static int RunPluginsWait();
static int RunTell(const std::wstring& root, const std::wstring& log, const std::wstring& stub, const std::string& how);

static bool PutFile(const std::wstring& path, const std::string& text) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") || !f) return false;
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
    return true;
}
static std::string Narrow(const std::wstring& w) { std::string s; for (wchar_t c : w) s.push_back((char)c); return s; }
static std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }
static void MakeDirs(const std::wstring& dir) {  // dir ends in a backslash
    for (size_t k = dir.find(L'\\', 3); k != std::wstring::npos; k = dir.find(L'\\', k + 1)) CreateDirectoryW(dir.substr(0, k).c_str(), nullptr);
}
// "stage <stub.dll>": every module of n3modlist.h as a stub DLL and no manifest (CombatFlow stays missing on purpose).
static int Stage(const std::wstring& root, const std::wstring& stub) {
    for (auto& m : kMods) {
        if (!wcscmp(m.name, L"CombatFlow")) continue;
        const std::wstring p = root + L"\\" + m.rel;
        MakeDirs(p.substr(0, p.find_last_of(L'\\') + 1));
        if (!CopyFileW(stub.c_str(), p.c_str(), FALSE)) { printf("FAIL stage %ls\n", m.rel); return 1; }
    }
    return 0;
}
// The mods the loader named, in its order: "X loaded", "X loaded dormant", "X off", "X missing".
static std::string LoadedOrder(const std::string& s) {
    std::string out;
    for (size_t a = 0; a < s.size();) {
        size_t e = s.find('\n', a);
        if (e == std::string::npos) e = s.size();
        const std::string ln = s.substr(a, e - a);
        a = e + 1;
        size_t k = ln.find("Loader: ");
        if (k == std::string::npos) continue;
        const std::string t = ln.substr(k + 8);
        const size_t sp = t.find(' ');
        if (sp == std::string::npos || t.compare(0, 5, "tool ") == 0) continue;
        const std::string what = t.substr(sp + 1);
        if (what.compare(0, 6, "loaded") == 0 || what.compare(0, 5, "off (") == 0 || what.compare(0, 7, "missing") == 0) out += (out.empty() ? "" : " ") + t.substr(0, sp);
    }
    return out;
}
// The counts follow n3modlist.h, which is generated from the manifests: a new mod changes no number here.
static const int kN = (int)(sizeof kMods / sizeof *kMods);
static std::string Done(int loaded, int total) { return "done: " + std::to_string(loaded) + " of " + std::to_string(total) + " modules loaded"; }
static std::string KnownOrder() { std::string s; for (auto& m : kMods) s += (s.empty() ? "" : " ") + Narrow(m.name); return s; }
static std::string RunLoader(const std::wstring& root, const std::wstring& log) {
    std::string s;
    if (!LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str())) { printf("FAIL load asi %lu\n", GetLastError()); return s; }
    for (int i = 0; i < 1200 && s.find("Loader: done:") == std::string::npos; ++i) { Sleep(50); s = ReadAll(log.c_str()); }
    return s;
}
// "order": the shipped manifests (mod\\<dir>\\manifest.ini, run from mod\\n3engine) next to the stubs give the load order of n3modlist.h kMods
// and the on / off state each manifest asks for (DefaultOn=, LiveToggle=). A shipped mod that is not in kMods fails: run tools/gen_mods.py.
// With a plugin DLL ("order <plugin.dll>") the plugin is switched on: the mods with BeforeGame=1 load first, in their order (so Diagnostics and
// FramePacing are in front of Engine Fix, which looks for them once), then the plugin, then the others in theirs.
static int RunOrder(const std::wstring& root, const std::wstring& log, const std::wstring& plugin) {
    const std::wstring ini = root + L"\\Nioh3Engine.ini";
    std::vector<std::wstring> put;
    std::vector<std::string> offByDefault, live, early;  // names
    int bad = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(L"..\\*", &fd);
    if (h == INVALID_HANDLE_VALUE) { puts("FAIL order: run from mod\\n3engine"); return 1; }
    do {
        const std::string text = ReadAll((std::wstring(L"..\\") + fd.cFileName + L"\\manifest.ini").c_str());
        n3m::Manifest m;
        std::string err;
        if (text.empty()) continue;
        if (!n3m::Parse(text, m, err)) { printf("FAIL order: %ls: %s\n", fd.cFileName, err.c_str()); ++bad; continue; }
        if (!m.ignored.empty()) { printf("FAIL order: %ls: %s\n", fd.cFileName, m.ignored[0].c_str()); ++bad; }
        if (m.tool) continue;
        std::wstring dir;
        for (auto& k : kMods) if (n3m::Lower(Narrow(k.name)) == n3m::Lower(m.name)) dir = std::wstring(k.rel).substr(0, std::wstring(k.rel).find_last_of(L'\\') + 1);
        if (dir.empty()) { printf("FAIL order: %s is not in n3modlist.h kMods\n", m.name.c_str()); ++bad; continue; }
        if (!m.defaultOn) offByDefault.push_back(m.name);
        if (m.liveToggle) live.push_back(m.name);
        if (m.beforeGame) early.push_back(m.name);
        if (!PutFile(root + L"\\" + dir + L"manifest.ini", text)) { MakeDirs(root + L"\\" + dir); if (!PutFile(root + L"\\" + dir + L"manifest.ini", text)) { puts("FAIL order staging"); ++bad; } }
        put.push_back(root + L"\\" + dir + L"manifest.ini");
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (put.size() != (size_t)kN) { printf("FAIL order: %zu of our modules have a manifest\n", put.size()); ++bad; }
    std::string want = KnownOrder();
    HANDLE gm = nullptr;
    if (!plugin.empty()) {
        CreateDirectoryW((root + L"\\plugins").c_str(), nullptr);
        gm = CreateMutexA(nullptr, TRUE, "Nioh3_Mutex");
        if (!gm || !CopyFileW(plugin.c_str(), (root + L"\\plugins\\APlug.dll").c_str(), FALSE)) { puts("FAIL order: plugin staging"); ++bad; }
        want.clear();
        for (const bool first : {true, false})
            for (auto& k : kMods) if ((std::count(early.begin(), early.end(), Narrow(k.name)) > 0) == first) want += (want.empty() ? "" : " ") + Narrow(k.name);
        for (const char* n : {"Diagnostics", "FramePacing"})
            if (want.find(n) > want.find("EngineFix")) { printf("FAIL order: %s must be in front of EngineFix with a plugin on\n", n); ++bad; }
    }
    const std::string s = RunLoader(root, log), got = LoadedOrder(s);
    if (!plugin.empty()) {
        const size_t p = s.find("APlug.dll: nioh3_plugin_initialize true");
        for (auto& k : kMods) {
            const std::string n = Narrow(k.name);
            const bool first = std::count(early.begin(), early.end(), n) > 0;
            if (p == std::string::npos || (s.find("Loader: " + n + " ") < p) != first) { printf("FAIL order: %s must be %s the plugin\n", n.c_str(), first ? "before" : "after"); ++bad; }
        }
        CloseHandle(gm);
    }
    if (got != want) { printf("FAIL order:\n  want %s\n  got  %s\n", want.c_str(), got.c_str()); ++bad; }
    for (auto& k : kMods) {
        const std::string n = Narrow(k.name);
        const bool js = std::count(offByDefault.begin(), offByDefault.end(), n) > 0, none = n == "CombatFlow";
        const std::string w = "Loader: " + n + (none ? " missing" : js ? (std::count(live.begin(), live.end(), n) ? " loaded dormant ([Mods] " + n + "=0, live toggle) + init (7)" : " off ([Mods] " + n + "=0)") : " loaded + init (7)");
        if (s.find(w) == std::string::npos) { printf("FAIL order: missing '%s'\n", w.c_str()); ++bad; }
        // its lines through Core keep the area they had when the log header listed the mods
        if (n == "Streaming" || n == "ColorFilters" || n == "FpsShaders") {
            HMODULE core = GetModuleHandleW(L"Core.dll");
            auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
            const Nioh3CoreApi* a = get ? get(4) : nullptr;
            if (a) a->log(n.c_str(), N3_LOG_INFO, "area check");
            const std::string t = n == "Streaming" ? "[stream] " : n == "ColorFilters" ? "[outfit] " : "[fps] ";
            if (ReadAll(log.c_str()).find("[info]" + t + n + ": area check") == std::string::npos) { printf("FAIL order: %s's log area\n", n.c_str()); ++bad; }
        }
        const int v = (int)GetPrivateProfileIntW(L"Mods", k.name, -1, ini.c_str());
        if (v != (js ? 0 : -1)) { printf("FAIL order: [Mods] %s=%d\n", n.c_str(), v); ++bad; }
    }
    for (auto& p : put) DeleteFileW(p.c_str());
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    printf("loader_smoke order%s OK (%zu manifests)\n", plugin.empty() ? "" : " with a plugin", put.size());
    return 0;
}
// "drop": made-up mods, one folder each and no source edit. Performance\\ is scanned like Mods\\, Order= puts a mod between two of ours,
// a mod without it loads last, LiveToggle= / LoadWhenOff= / DefaultOn= work for a mod nobody here knows, and a damaged manifest of ours costs nothing.
static int RunDrop(const std::wstring& root, const std::wstring& log, const std::wstring& plugin) {
    const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll", ini = root + L"\\Nioh3Engine.ini";
    auto mod = [&](const wchar_t* dir, const char* name, const char* keys) {
        MakeDirs(root + L"\\" + dir);
        const std::string dll = std::string(name) + ".dll";
        return PutFile(root + L"\\" + dir + L"manifest.ini", "[Mod]\nName=" + std::string(name) + "\nDll=" + dll + "\n" + keys) &&
               CopyFileW(stub.c_str(), (root + L"\\" + dir + Wide(dll)).c_str(), FALSE);
    };
    if (!mod(L"Performance\\DropPerf\\", "DropPerf", "Order=65\nReportArea=FPS\n") || !mod(L"Mods\\DropMod\\", "DropMod", "ReportArea=meters\n") ||
        !mod(L"Mods\\DropLive\\", "DropLive", "LiveToggle=1\nDefaultOn=0\nReportArea=thirdparty\n") || !mod(L"Mods\\DropOff\\", "DropOff", "DefaultOn=0\n") ||
        !mod(L"Mods\\DropClean\\", "DropClean", "LoadWhenOff=1\nDefaultOn=0\n") || !mod(L"Mods\\DropNeeds\\", "DropNeeds", "Requires=DropClean\n") ||
        !mod(L"Mods\\DropPlug\\", "DropPlug", "LiveToggle=1\nDefaultOn=0\n") || !mod(L"Mods\\DropPlug2\\", "DropPlug2", "LoadWhenOff=1\nDefaultOn=0\n") ||
        !CopyFileW(plugin.c_str(), (root + L"\\Mods\\DropPlug\\DropPlug.dll").c_str(), FALSE) || !CopyFileW(plugin.c_str(), (root + L"\\Mods\\DropPlug2\\DropPlug2.dll").c_str(), FALSE) ||
        !PutFile(root + L"\\Mods\\Weather\\manifest.ini", "[Mod]\nName=\n")) { puts("FAIL drop staging"); return 1; }
    // a mod that became another one (ship.ini Replaces=), its DLL still there: not loaded, its settings and its switch go into the new one
    if (!mod(L"Mods\\CombatFlow\\", "Nioh3CombatFlow", "") || !mod(L"Mods\\ExtraWeapons\\", "Nioh3ExtraWeapons", "") ||
        !PutFile(root + L"\\Mods\\CombatFlow\\manifest.ini", "[Mod]\nName=CombatFlow\nDll=Nioh3CombatFlow.dll\nIni=Nioh3CombatFlow.ini\nIniIn=mod\n") ||
        !PutFile(root + L"\\Mods\\CombatFlow\\Nioh3CombatFlow.ini", "[ExtraWeapons]\nEnabled=0\nControl=0\nHudOverlay=1\n") ||
        !PutFile(root + L"\\Mods\\ExtraWeapons\\manifest.ini", "[Mod]\nName=ExtraWeapons\nDll=Nioh3ExtraWeapons.dll\n") ||
        !PutFile(root + L"\\Mods\\ExtraWeapons\\Nioh3ExtraWeapons.ini", "[ExtraWeapons]\nEnabled=1\nSamurai3=1204:77:3\n")) { puts("FAIL drop staging"); return 1; }
    WritePrivateProfileStringW(L"Mods", L"ExtraWeapons", L"1", ini.c_str());
    const std::string s = RunLoader(root, log);
    const std::string got = LoadedOrder(s);
    const size_t flow = got.find(" CombatFlow");
    std::string want = KnownOrder();
    want.replace(want.find("EngineFix"), 9, "DropPerf EngineFix");
    want += " DropClean DropLive DropMod DropNeeds DropOff DropPlug DropPlug2";
    int bad = 0;
    {
        const std::wstring cf = root + L"\\Mods\\CombatFlow\\", ci = cf + L"Nioh3CombatFlow.ini";
        const auto is = [](const std::wstring& f, const wchar_t* sec, const wchar_t* key, const wchar_t* v) { wchar_t b[64]; GetPrivateProfileStringW(sec, key, L"-", b, 64, f.c_str()); return !wcscmp(b, v); };
        if (flow == std::string::npos || GetModuleHandleW(L"Nioh3ExtraWeapons.dll") || !is(ci, L"ExtraWeapons", L"Enabled", L"1") || !is(ci, L"ExtraWeapons", L"Samurai3", L"1204:77:3") ||
            !is(ci, L"ExtraWeapons", L"HudOverlay", L"1") || !is(ini, L"Mods", L"CombatFlow", L"1") || !is(ini, L"Mods", L"ExtraWeapons", L"-") || !is(ini, L"Moved", L"ExtraWeapons", L"1") ||
            GetFileAttributesW((cf + L"Old settings\\Nioh3ExtraWeapons.ini").c_str()) == INVALID_FILE_ATTRIBUTES) { puts("FAIL drop: Extra Weapons did not become Combat Flow"); ++bad; }
    }
    if (got != want) { printf("FAIL drop:\n  want %s\n  got  %s\n", want.c_str(), got.c_str()); ++bad; }
    for (const char* w : {"DropPerf loaded + init (7)", "DropMod loaded + init (7)", "DropLive loaded dormant ([Mods] DropLive=0, live toggle) + init (7)",
                          "DropOff off ([Mods] DropOff=0)", "DropClean off ([Mods] DropClean=0)", "DropClean: its Init ran (7) only to put back what it changed (LoadWhenOff=1)",
                          "DropNeeds needs DropClean, which is off", "Extra Weapons is part of CombatFlow now", "Extra Weapons: 2 settings went into CombatFlow", "DropPlug off ([Mods] DropPlug=0)", "DropPlug2 off ([Mods] DropPlug2=0)", "manifest Mods\\Weather\\manifest.ini skipped", "Weather loaded + init (7)"})
        if (s.find(w) == std::string::npos) { printf("FAIL drop: missing '%s'\n", w); ++bad; }
    // a wrapped plugin has no Nioh3Mod_Init that could be told it is off: neither key may start it
    if (GetModuleHandleW(L"DropPlug.dll") || GetModuleHandleW(L"DropPlug2.dll")) { puts("FAIL drop: a switched-off plugin was loaded"); ++bad; }
    HMODULE core = GetModuleHandleW(L"Core.dll");
    auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* a = get ? get(4) : nullptr;
    volatile long* f = a ? a->mod_flag("DropLive") : nullptr;
    if (!f || *f != 0) { puts("FAIL drop: DropLive's Core flag is not 0"); ++bad; }
    WritePrivateProfileStringW(L"Mods", L"DropLive", L"1", ini.c_str());  // the player turns it on: live, no restart
    if (a) a->mods_changed();
    std::string s2;
    for (int i = 0; i < 100 && s2.find("Stub: SetEnabled(1)") == std::string::npos; ++i) { Sleep(50); s2 = ReadAll(log.c_str()); }
    if (!f || *f != 1 || s2.find("Stub: SetEnabled(1)") == std::string::npos) { puts("FAIL drop: DropLive did not turn on live"); ++bad; }
    // what a mod logs through Core gets ReportArea= of its manifest, under its own name or its DLL's; an unknown area or no manifest = core
    if (a) for (const char* n : {"DropPerf", "Nioh3DropMod", "DropLive", "NoSuchMod", "Loader"}) a->log(n, N3_LOG_INFO, "area check");
    s2 = ReadAll(log.c_str());
    for (const char* w : {"[dropperf][info][fps] DropPerf: area check", "[dropmod][info][meters] Nioh3DropMod: area check", "[droplive][info][core] DropLive: area check",
                          "[nosuchmod][info][core] NoSuchMod: area check", "[loader][info][update] Loader: area check"})
        if (s2.find(w) == std::string::npos) { printf("FAIL drop: missing '%s'\n", w); ++bad; }
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    puts("loader_smoke drop OK");
    return 0;
}

// "combos": a mod combo is one Combo= line and one N3ComboBind call (stub_combo.cpp). Two made-up mods nobody here knows get a row in Core's
// list and a switch that works, with nothing added to Core, to Mod Combos or to the partner. modCombos: also through the built Mod Combos DLL.
static int RunCombos(const std::wstring& root, const std::wstring& log, const std::wstring& stub, const std::wstring& modCombos) {
    auto mod = [&](const char* name, const std::wstring& dll, const char* keys) {
        const std::wstring dir = root + L"\\Mods\\" + Wide(name) + L"\\";
        MakeDirs(dir);
        return PutFile(dir + L"manifest.ini", "[Mod]\nName=" + std::string(name) + "\nDll=" + name + ".dll\n" + keys) && CopyFileW(dll.c_str(), (dir + Wide(name) + L".dll").c_str(), FALSE);
    };
    const std::wstring choice = root + L"\\Mods\\ModCombos\\Nioh3ModCombos.ini";
    if (!mod("PairA", stub, "DisplayName=Pair A\nIni=PairA.ini\nCombo=PairB|a made-up bonus\nCombo=PairGone|never\n"
                          "[Row]\nType=toggle\nLabel=Gone\nSection=G\nKey=On\nDefault=0\nForCombo=PairGone\n[Row]\nType=slider\nLabel=Points\nSection=G\nKey=P\nDefault=40\nMin=0\nMax=200\nStep=5\nForCombo=PairB\nHelp=Points for it.\n") || !mod("PairB", stub, "LiveToggle=1\n") ||
        (!modCombos.empty() && (!mod("ModCombos", modCombos, "LiveToggle=1\n") || !PutFile(choice, "[Combos]\nPairA+PairB=0\n")))) { puts("FAIL combos staging"); return 1; }
    const std::string s = RunLoader(root, log);
    HMODULE core = GetModuleHandleW(L"Core.dll"), a = GetModuleHandleW(L"PairA.dll");
    auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* api = get ? get(4) : nullptr;
    const auto* c = (const N3CombosApi*)N3SvcGet(api, N3_COMBOS_SVC, 1);
    const auto bonus = a ? (int (*)())GetProcAddress(a, "PairBonus") : nullptr;
    int bad = 0;
#define WANT(x) do { if (!(x)) { printf("FAIL combos line %d: %s\n", __LINE__, #x); ++bad; } } while (0)
    WANT(c && bonus);
    if (!c || !bonus) { printf("--- log ---\n%s", s.c_str()); return 1; }
    N3ComboInfo pair{}, gone{};
    int rows = 0;
    for (int i = 0; i < c->count(); ++i) {
        N3ComboInfo x{};
        x.size = sizeof x;
        WANT(c->get(i, &x));
        if (!strcmp(x.mod, "PairA") && !strcmp(x.partner, "PairB")) pair = x, ++rows;
        if (!strcmp(x.partner, "PairGone")) gone = x;
    }
    WANT(rows == 1 && pair.mod_state == N3COMBO_ON && pair.partner_state == N3COMBO_ON && !strcmp(pair.mod_shown, "Pair A") && !strcmp(pair.partner_shown, "PairB") && !strcmp(pair.text, "a made-up bonus"));
    WANT(gone.size && gone.partner_state == N3COMBO_MISSING && !strcmp(gone.partner_shown, "Pair Gone"));
    // the ForCombo= rows of PairA: in PairA's ini
    const std::wstring ini = root + L"\\Mods\\PairA\\PairA.ini";
    N3ComboSetting set[2] = {};
    set[0].size = set[1].size = sizeof set[0];
    WANT(c->hdr.version == 2 && c->setting_count() == 2 && c->setting(0, &set[0]) && c->setting(1, &set[1]) && !c->setting(2, &set[0]));
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    for (const auto& x : set) WANT(!strcmp(x.mod, "PairA") && !strcmp(x.section, "G") && !_wcsicmp(x.ini, ini.c_str()));
    WANT(set[0].kind == N3COMBO_SET_SLIDER && !strcmp(set[0].partner, "PairB") && set[0].def == 40 && set[0].hi == 200 && set[0].step == 5 && !strcmp(set[0].help, "Points for it."));
    WANT(set[1].kind == N3COMBO_SET_SWITCH && !strcmp(set[1].partner, "PairGone") && !set[1].def);
    N3ComboInfo small{};
    small.size = 8;
    WANT(!c->get(0, &small) && !c->get(-1, &pair) && !c->get(c->count(), &pair));
    auto until = [&](int want) { for (int i = 0; i < 300 && bonus() != want; ++i) Sleep(10); return bonus() == want; };
    if (modCombos.empty()) {
        WANT(pair.on == 1 && bonus() == 42);  // nobody set anything: on
        WANT(s.find("combo: PairA + PairB: a made-up bonus\r\n") != std::string::npos);
        WANT(c->set("pairb", "PairA", 0) && bonus() == 0 && c->set("PairA", "PairB", 1) && bonus() == 42);  // live
        volatile long* f = api->mod_flag("PairB");
        *f = 0;
        for (int i = 0; i < c->count(); ++i) { N3ComboInfo x{}; x.size = sizeof x; if (c->get(i, &x) && !strcmp(x.partner, "PairB")) WANT(x.partner_state == N3COMBO_OFF); }
        *f = 1;
    } else {
        WANT(pair.on == 0 && bonus() == 0 && s.find("a made-up bonus (switched off)") != std::string::npos);  // the saved choice
        const auto* page = (const N3PageProvider*)N3SvcGet(api, "page.ModCombos", 1);
        uint64_t ses = 0;
        N3PageSnapshot shot{};
        shot.size = sizeof shot;
        shot.version = N3PAGES_SNAPSHOT_VERSION;
        WANT(page && page->attach(1, &ses) == N3PG_OK && page->copy_snapshot(ses, &shot, sizeof shot) == N3PG_OK && page->post(ses, shot.generation, N3PG_OPEN) == N3PG_OK &&
             page->copy_snapshot(ses, &shot, sizeof shot) == N3PG_OK);
        bool listed = false, points = false, other = false;
        for (uint32_t i = 0; i < shot.row_count; ++i) listed |= !strcmp(shot.rows[i].text, "Pair A + PairB\ta made-up bonus  [OFF]"), points |= !strcmp(shot.rows[i].text, "  Points\t< 40 >"), other |= !strcmp(shot.rows[i].text, "Pair A + Pair Gone\tPair Gone is not installed  [OFF]");
        WANT(listed && points && other);
        WritePrivateProfileStringW(L"Combos", L"PairA+PairB", L"1", choice.c_str());
        WANT(until(42));
        WritePrivateProfileStringW(L"Combos", L"All", L"0", choice.c_str());
        WANT(until(0));
        const auto on = (void (*)(int))GetProcAddress(GetModuleHandleW(L"ModCombos.dll"), "Nioh3Mod_SetEnabled");
        if (on) on(0);
        WANT(on && bonus() == 42);  // Mod Combos switched off: as if it were not there
    }
#undef WANT
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    printf("loader_smoke combos%s OK\n", modCombos.empty() ? "" : " with Mod Combos");
    return 0;
}

// "busy": another program holds Nioh3Engine.log. No line may be lost (that none holds its caller up: edge_smoke "slowlog"), and the last one must come
// out without a next one ("Loader: done:" is the last line of a start). how 0: the file does not open; 1: it opens but the write fails.
static int RunBusy(const std::wstring& root, const std::wstring& log) {
    HMODULE core = LoadLibraryW((root + L"\\Common\\Core.dll").c_str());
    auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* a = get ? get(4) : nullptr;
    if (!a) { puts("FAIL busy: no Core"); return 1; }
    int bad = 0;
    for (int how = 0; how < 2; ++how) {
        a->log("Busy", N3_LOG_INFO, "%d before", how);
        HANDLE h = CreateFileW(log.c_str(), GENERIC_READ | GENERIC_WRITE, how ? FILE_SHARE_READ | FILE_SHARE_WRITE : 0, nullptr, OPEN_EXISTING, 0, nullptr);
        OVERLAPPED o{};
        if (h == INVALID_HANDLE_VALUE || (how && !LockFileEx(h, LOCKFILE_EXCLUSIVE_LOCK, 0, MAXDWORD, 0, &o))) { puts("FAIL busy: cannot hold the log"); return 1; }
        for (int i = 0; i < 20; ++i) a->log("Busy", N3_LOG_INFO, "%d held %d", how, i);
        CloseHandle(h);
        std::string s;
        const std::string last = std::to_string(how) + " held 19";
        for (int i = 0; i < 100 && s.find(last) == std::string::npos; ++i) { Sleep(50); s = ReadAll(log.c_str()); }
        size_t at = s.find(std::to_string(how) + " before");
        for (int i = 0; i < 20 && at != std::string::npos; ++i) at = s.find("Busy: " + std::to_string(how) + " held " + std::to_string(i) + "\r\n", at);
        if (at == std::string::npos) { printf("FAIL busy %d: lines lost or out of order\n--- log ---\n%s", how, s.c_str()); ++bad; }
    }
    // held for far too long: the memory stays bounded and the log says how many lines are missing
    HANDLE h = CreateFileW(log.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    const std::string fat(900, 'x');
    for (int i = 0; i < 400; ++i) a->log("Busy", N3_LOG_INFO, "fat %d %s", i, fat.c_str());
    CloseHandle(h);
    std::string s;
    for (int i = 0; i < 600 && s.find(" lines lost here") == std::string::npos; ++i) { Sleep(50); s = ReadAll(log.c_str()); }
    a->log("Busy", N3_LOG_INFO, "after");
    for (int i = 0; i < 600 && s.find("Busy: after") == std::string::npos; ++i) { Sleep(50); s = ReadAll(log.c_str()); }
    int kept = 0, lost = 0;
    for (size_t p = 0; (p = s.find("Busy: fat ", p)) != std::string::npos; ++p) ++kept;
    const size_t p = s.find("Core: ", s.rfind("Busy: fat ")), end = s.find("Busy: after");
    if (p != std::string::npos) lost = atoi(s.c_str() + p + 6);
    if (kept < 200 || kept > 300 || kept + lost != 400 || end == std::string::npos || end < p) { printf("FAIL busy: %d kept + %d named as lost of 400\n", kept, lost); ++bad; }
    if (!bad) puts("loader_smoke busy OK");
    return bad ? 1 : 0;
}

int main(int argc, char** argv) {
    // "dbl" (#163962): a leftover root Nioh3Training.asi is in the folder; the loader must skip Training with a WRN.
    bool dbl = argc > 1 && strcmp(argv[1], "dbl") == 0;
    // "mf" (TASK #197309): manifest mods next to the 20 built-ins. The stub dll is copied into each test folder first.
    bool mf = argc > 1 && strcmp(argv[1], "mf") == 0;
    // "req" (report #304): Requires= from a manifest and from n3requires.h; a mod that loads without what it needs gets one WRN.
    const bool req = argc > 1 && strcmp(argv[1], "req") == 0;
    wchar_t dir[MAX_PATH];
    GetModuleFileNameW(nullptr, dir, MAX_PATH);
    *wcsrchr(dir, L'\\') = 0;
    std::wstring root = dir, log = root + L"\\Nioh3Engine.log";
    DeleteFileW(log.c_str());
    if (argc > 1 && strcmp(argv[1], "tools") == 0) return RunTools(root, log);
    if (argc > 1 && strcmp(argv[1], "pwait") == 0) return RunPluginsWait();
    if (argc > 3 && strcmp(argv[1], "gate") == 0) return RunGate(root, log, Wide(argv[2]), argv[3]);
    if (argc > 3 && strcmp(argv[1], "faults") == 0) return RunFaults(root, log, Wide(argv[2]), strcmp(argv[3], "reports") == 0);
    if (argc > 3 && strcmp(argv[1], "tell") == 0) return RunTell(root, log, Wide(argv[2]), argv[3]);
    if (argc > 1 && strcmp(argv[1], "busy") == 0) return RunBusy(root, log);
    if (argc > 2 && strcmp(argv[1], "stage") == 0) return Stage(root, Wide(argv[2]));
    if (argc > 1 && strcmp(argv[1], "order") == 0) return RunOrder(root, log, argc > 2 ? Wide(argv[2]) : L"");
    if (argc > 2 && strcmp(argv[1], "combos") == 0) return RunCombos(root, log, Wide(argv[2]), argc > 3 ? Wide(argv[3]) : L"");
    if (argc > 1 && strcmp(argv[1], "drop") == 0) return RunDrop(root, log, argc > 2 ? Wide(argv[2]) : L"");
    // "off <n>" (rule 13: turning a mod off never affects another): module n of kMods is off, every other staged one still loads.
    const int offN = argc > 2 && strcmp(argv[1], "off") == 0 ? atoi(argv[2]) : -1;
    if (offN >= (int)(sizeof kMods / sizeof *kMods)) { printf("loader_smoke off %d: no such module, all done\n", offN); return 0; }
    if (offN >= 0) WritePrivateProfileStringW(L"Mods", kMods[offN].name, L"0", (root + L"\\Nioh3Engine.ini").c_str());
    if (mf) {
        auto put = [&](const std::wstring& path, const char* text) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"wb") || !f) return false;
            fputs(text, f);
            fclose(f);
            return true;
        };
        // folder, manifest text, dll file to copy the stub to ("" = none)
        struct { const wchar_t* dir; const char* text; const wchar_t* dll; } t[] = {
            {L"Zeta", "[Mod]\nName=Zeta\nDll=Zeta.dll\n[Row]\nType=toggle\nLabel=On\nSection=Z\nKey=On\nDefault=1\n", L"Zeta.dll"},
            {L"Alpha", "[Mod]\nName=Alpha\nDll=..\\evil.dll\n", L""},
            {L"Beta", "[Mod]\nName=Twin\nDll=Twin.dll\n", L"Twin.dll"},
            {L"Gamma", "[Mod]\nName=Twin\nDll=Twin.dll\n", L"Twin.dll"},
            {L"Delta", "[Mod]\nName=Delta\nDll=Delta.dll\n", L""},
            {L"Eps", "[Mod]\nName=Eps\nDll=Eps.dll\n", L"Eps.dll"},
            {L"FaultMod", "[Mod]\nName=FaultMod\nDll=FaultMod.dll\n", L"FaultMod.dll"},
            {L"StyleMeter", "[Mod]\nName=StyleMeter\nDll=Nioh3StyleMeter.dll\n", L""},
        };
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        for (auto& x : t) {
            const std::wstring d = root + L"\\Mods\\" + x.dir;
            CreateDirectoryW(d.c_str(), nullptr);
            if (!put(d + L"\\manifest.ini", x.text)) { puts("FAIL write manifest"); return 1; }
            if (*x.dll && !CopyFileW(stub.c_str(), (d + L"\\" + x.dll).c_str(), FALSE)) { puts("FAIL copy stub"); return 1; }
        }
        WritePrivateProfileStringW(L"Mods", L"Eps", L"0", (root + L"\\Nioh3Engine.ini").c_str());
    }
    if (req) {
        auto put = [&](const std::wstring& path, const char* text) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"wb") || !f) return false;
            fputs(text, f);
            fclose(f);
            return true;
        };
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        CreateDirectoryW((root + L"\\Mods\\Needy").c_str(), nullptr);
        if (!put(root + L"\\Mods\\StyleMeter\\manifest.ini", "[Mod]\nName=StyleMeter\nDll=Nioh3StyleMeter.dll\nRequires=Training\n") ||
            !put(root + L"\\Mods\\Needy\\manifest.ini", "[Mod]\nName=Needy\nDll=Needy.dll\nRequires=Ghost, CamKi\nCombo=CamKi|both on\nCombo=Training|partner off\nFutureKey=1\n") ||
            !CopyFileW(stub.c_str(), (root + L"\\Mods\\Needy\\Needy.dll").c_str(), FALSE)) { puts("FAIL req staging"); return 1; }
        WritePrivateProfileStringW(L"Mods", L"Training", L"0", (root + L"\\Nioh3Engine.ini").c_str());
    }
    // "pl"/"plhost" (TASK #197602): NIOH3-Plugin-Loader plugins in plugins\ (build.bat stages them). The game's
    // "Nioh3_Mutex" is what the host waits for, so this exe creates it. plhost also loads a fake loader as dinput8.dll.
    // "plasi": the same fake loader renamed dinput8Proxy.asi (Mod Forge moved it aside for the ASI loader): still a host.
    bool pl = argc > 1 && strcmp(argv[1], "pl") == 0, plasi = argc > 1 && strcmp(argv[1], "plasi") == 0;
    bool plhost = plasi || (argc > 1 && strcmp(argv[1], "plhost") == 0);
    HANDLE gm = (pl || plhost) ? CreateMutexA(nullptr, TRUE, "Nioh3_Mutex") : nullptr;
    if ((pl || plhost) && !gm) { puts("FAIL mutex"); return 1; }
    if (plhost && !LoadLibraryW((root + (plasi ? L"\\dinput8Proxy.asi" : L"\\dinput8.dll")).c_str())) { puts("FAIL load fake host"); return 1; }
    // "sub" (v2.0.4, report #274): old layout-1 copies in update\ (already loaded, as the ASI loader does) and scripts\
    // (not loaded). The loader must move both to Nioh3-old-asi-backup\ and skip those modules this launch.
    // "sub2": the next launch, both modules load and nothing is left to move.
    bool sub = argc > 1 && strcmp(argv[1], "sub") == 0, sub2 = argc > 1 && strcmp(argv[1], "sub2") == 0;
    const std::wstring upd = root + L"\\update\\Nioh3EngineFix.asi", scr = root + L"\\scripts\\Nioh3Training.asi";
    if (sub) {
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        CreateDirectoryW((root + L"\\update").c_str(), nullptr);
        CreateDirectoryW((root + L"\\scripts").c_str(), nullptr);
        if (!CopyFileW(stub.c_str(), upd.c_str(), FALSE) || !CopyFileW(stub.c_str(), scr.c_str(), FALSE)) { puts("FAIL stage sub"); return 1; }
        if (!LoadLibraryW(upd.c_str())) { puts("FAIL preload update copy"); return 1; }
        // root copies: BossInsert's is older than its module (an old Mod Forge unpacked layout 2 over it: moved);
        // Weather's is newer than its module (an old schema-1 updater wrote it: kept, module skipped as before)
        auto stamp = [](const std::wstring& p, WORD year) {
            SYSTEMTIME st{}; st.wYear = year; st.wMonth = 1; st.wDay = 1; FILETIME ft; SystemTimeToFileTime(&st, &ft);
            HANDLE f = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            bool ok = f != INVALID_HANDLE_VALUE && SetFileTime(f, nullptr, nullptr, &ft);
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            return ok;
        };
        if (!CopyFileW(stub.c_str(), (root + L"\\Nioh3BossInsert.asi").c_str(), FALSE) || !stamp(root + L"\\Nioh3BossInsert.asi", 2020)
            || !CopyFileW(stub.c_str(), (root + L"\\Nioh3Weather.asi").c_str(), FALSE) || !stamp(root + L"\\Nioh3Weather.asi", 2099)) {
            puts("FAIL stage root copies"); return 1;
        }
    }
    // "stamp" (report #326): root .asi copies written AFTER their modules (newer file time) but older builds. EngineFix's copy
    // has an older MSVC link stamp than its module: proven old, moved. Training's copy has a zig hash stamp (not a time): moved
    // too, because a leftover layout-1 set is installed together. File times alone kept both and ran the old Training.
    const bool stampm = argc > 1 && strcmp(argv[1], "stamp") == 0;
    if (stampm) {
        const std::wstring stub = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
        auto setStamp = [](const std::wstring& p, DWORD v, bool older, DWORD* was) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, p.c_str(), L"r+b") || !f) return false;
            IMAGE_DOS_HEADER d{};
            DWORD s = 0;
            bool ok = fread(&d, sizeof d, 1, f) == 1 && fseek(f, d.e_lfanew + 8, SEEK_SET) == 0 && fread(&s, 4, 1, f) == 1;
            if (ok) { if (was) *was = s; if (older) v = s - 86400; ok = fseek(f, d.e_lfanew + 8, SEEK_SET) == 0 && fwrite(&v, 4, 1, f) == 1; }
            fclose(f);
            return ok;
        };
        auto newTime = [](const std::wstring& p) {
            SYSTEMTIME st{}; st.wYear = 2099; st.wMonth = 1; st.wDay = 1; FILETIME ft; SystemTimeToFileTime(&st, &ft);
            HANDLE f = CreateFileW(p.c_str(), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            bool ok = f != INVALID_HANDLE_VALUE && SetFileTime(f, nullptr, nullptr, &ft);
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
            return ok;
        };
        const std::wstring ef = root + L"\\Nioh3EngineFix.asi", tr = root + L"\\Nioh3Training.asi";
        DWORD was = 0;
        if (!CopyFileW(stub.c_str(), ef.c_str(), FALSE) || !CopyFileW(stub.c_str(), tr.c_str(), FALSE) || !setStamp(ef, 0, true, &was) ||
            !setStamp(tr, 0x12345678u, false, nullptr) || !newTime(ef) || !newTime(tr) || was < 0x67000000u) {
            puts("FAIL stage stamp copies"); return 1;
        }
    }
    // "dormant" (v3 live on/off): [Mods] StyleMeter=0 loads it dormant (its manifest says LiveToggle=1), Weather=0 stays off (it has none here).
    // Then [Mods] StyleMeter=1 on disk: Core's watcher flips the flag and calls the stub's Nioh3Mod_SetEnabled(1).
    const bool dormant = argc > 1 && strcmp(argv[1], "dormant") == 0;
    const std::wstring eini = root + L"\\Nioh3Engine.ini";
    if (dormant) {
        if (!PutFile(root + L"\\Mods\\StyleMeter\\manifest.ini", "[Mod]\nName=StyleMeter\nDll=Nioh3StyleMeter.dll\nLiveToggle=1\n")) { puts("FAIL dormant staging"); return 1; }
        WritePrivateProfileStringW(L"Mods", L"StyleMeter", L"0", eini.c_str());
        WritePrivateProfileStringW(L"Mods", L"Weather", L"0", eini.c_str());
    }
    // "dupe" / "dupe_rev" (report #303): copies of Nioh3Engine.asi in scripts\ and update\ (scripts\ even has its own
    // Common\Core.dll). The ASI loader maps all three, game folder first ("dupe") or last ("dupe_rev"). Exactly one copy runs
    // (the game-folder one), the other two log one "inert duplicate" line each and load nothing; both are moved to the backup.
    const bool dupe = argc > 1 && strcmp(argv[1], "dupe") == 0, duperev = argc > 1 && strcmp(argv[1], "dupe_rev") == 0;
    const std::wstring dscr = root + L"\\scripts\\Nioh3Engine.asi", dupd = root + L"\\update\\Nioh3Engine.asi";
    const std::wstring dcore = root + L"\\scripts\\Common\\Core.dll";
    if (dupe || duperev) {
        for (auto d : {L"\\scripts", L"\\update", L"\\scripts\\Common"}) CreateDirectoryW((root + d).c_str(), nullptr);
        const std::wstring asi = root + L"\\Nioh3Engine.asi";
        if (!CopyFileW(asi.c_str(), dscr.c_str(), FALSE) || !CopyFileW(asi.c_str(), dupd.c_str(), FALSE) ||
            !CopyFileW((root + L"\\Common\\Core.dll").c_str(), dcore.c_str(), FALSE)) { puts("FAIL stage dupe copies"); return 1; }
    }
    if (duperev && (!LoadLibraryW(dupd.c_str()) || !LoadLibraryW(dscr.c_str()))) { printf("FAIL load dupe copies first %lu\n", GetLastError()); return 1; }
    HMODULE h = LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str());
    if (!h) { printf("FAIL load asi %lu\n", GetLastError()); return 1; }
    if (dupe && (!LoadLibraryW(dscr.c_str()) || !LoadLibraryW(dupd.c_str()))) { printf("FAIL load dupe copies after %lu\n", GetLastError()); return 1; }
    std::string s;
    // The loader works on its own thread and logs 'done' after the last module. Wait for that line, not a fixed
    // time: the first LoadLibrary of freshly built dlls can take seconds (AV scan of new files).
    const char* last = "Loader: done:";  // TASK #197728: plugins now init first, so 'done' is the last line in every mode
    for (int i = 0; i < 1200 && s.find(last) == std::string::npos; ++i) {
        Sleep(50);
        s = ReadAll(log.c_str());
    }
    const char* want[] = {"Core API v4", "ColorFilters loaded + init (7)", "Weather loaded + init (7)", "Diagnostics loaded + init (7)",
                          "FramePacing loaded + init (7)", "Streaming loaded + init (7)", "FpsShaders loaded + init (7)",
                          "EngineFix loaded + init (7)", "Stub: init ok, hook_register=0",
                          "CombatFlow missing", "BossInsert loaded + init (7)",
                          "SoulCores loaded + init (7)", "EnemyAI loaded + init (7)", "StyleMeter loaded + init (7)",
                          "FrameMeter loaded + init (7)", "DpsMeter loaded + init (7)",
                          "ArtsProficiency loaded + init (7)",
                          "Training loaded + init (7)", "CamKi loaded + init (7)", "Jumpscare loaded + init (7)", "BossRush loaded + init (7)", "Carnage loaded + init (7)", "Outfits loaded + init (7)"};
    const char* want_dbl[] = {"Core API v4", "EngineFix loaded + init (7)", "CombatFlow missing",
                              "BossInsert loaded + init (7)",
                              "SoulCores loaded + init (7)", "EnemyAI loaded + init (7)",
                              "ColorFilters skipped: old Nioh3ColorFilters.asi in the game folder; delete it",
                              "Diagnostics skipped: old Nioh3Diagnostics.asi in the game folder; delete it",
                              "FramePacing skipped: old Nioh3FramePacing.asi in the game folder; delete it",
                              "Streaming skipped: old Nioh3Streaming.asi in the game folder; delete it",
                              "FpsShaders skipped: old Nioh3FpsShaders.asi in the game folder; delete it",
                              "StyleMeter skipped: old Nioh3StyleMeter.asi in the game folder; delete it",
                              "FrameMeter skipped: old Nioh3FrameMeter.asi in the game folder; delete it",
                              "Training skipped: old Nioh3Training.asi in the game folder; delete it",
                              "CamKi skipped: old Nioh3CamKiProbe.asi in the game folder; delete it",
                              "Weather loaded + init (7)",
                              "DpsMeter loaded + init (7)", "ArtsProficiency loaded + init (7)",
                              "Jumpscare loaded + init (7)", "BossRush loaded + init (7)", "Carnage loaded + init (7)", "Outfits loaded + init (7)"};
    // what this run did not load: CombatFlow (never staged) + the old copies of "dbl" / the switched-off Weather of "dormant"
    const std::string done = Done(kN - 1, kN), doneDbl = Done(kN - 10, kN), doneDormant = Done(kN - 2, kN), doneMf = Done(kN + 1, kN + 5) + " (3 from manifests)";
    int bad = 0;
    if (offN >= 0) {
        for (int i = 0; i < (int)(sizeof kMods / sizeof *kMods); ++i) {
            char n[64], w[128];
            snprintf(n, sizeof n, "%ls", kMods[i].name);
            snprintf(w, sizeof w, "] Loader: %s loaded + init (7)", n);
            const bool on = s.find(w) != std::string::npos, shall = i != offN && strcmp(n, "CombatFlow") != 0;  // CombatFlow is never staged
            if (on != shall) { printf("FAIL off %ls: %s %s\n", kMods[offN].name, n, on ? "is still on" : "did not load"); ++bad; }
        }
        WritePrivateProfileStringW(L"Mods", kMods[offN].name, nullptr, (root + L"\\Nioh3Engine.ini").c_str());
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        printf("loader_smoke off %ls OK: every other mod loaded\n", kMods[offN].name);
        return 0;
    }
    if (dormant) {
        for (const char* w : {"Core API v4", "StyleMeter loaded dormant ([Mods] StyleMeter=0, live toggle) + init (7)", "Weather off ([Mods] Weather=0)",
                              "FrameMeter loaded + init (7)", doneDormant.c_str()})
            if (s.find(w) == std::string::npos) { printf("FAIL dormant: missing '%s'\n", w); ++bad; }
        // version compat: a v2 caller gets a v2 table (version 2, v2 size), v3 a v3 table, v4 the full one, a future v5 none
        HMODULE core = GetModuleHandleW(L"Core.dll");
        auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
        const Nioh3CoreApi* a1 = get ? get(1) : nullptr; const Nioh3CoreApi* a2 = get ? get(2) : nullptr;
        const Nioh3CoreApi* a3 = get ? get(3) : nullptr; const Nioh3CoreApi* a4 = get ? get(5) : nullptr;
        const Nioh3CoreApi* a44 = get ? get(4) : nullptr;
        if (!a44 || a44->version != 4 || a44->size != sizeof(Nioh3CoreApi) || !NIOH3_CORE_HAS_V4(a44) || NIOH3_CORE_HAS_V4(a3)) { puts("FAIL dormant: v4 table"); ++bad; }
        else if (a44->ctx_get("loader.done", 0) != 1) { puts("FAIL dormant: loader.done not set (shared/loader_ctx.h)"); ++bad; }
        if (!a2 || a2->version != 2 || a2->size != (uint32_t)NIOH3_CORE_API_V2_SIZE || !a1 || a1->version != 2) { puts("FAIL dormant: v2 table"); ++bad; }
        if (!a3 || a3->version != 3 || a3->size != (uint32_t)NIOH3_CORE_API_V3_SIZE || !NIOH3_CORE_HAS_V3(a3) || NIOH3_CORE_HAS_V3(a2)) { puts("FAIL dormant: v3 table"); ++bad; }
        if (a4 || (get && get(0))) { puts("FAIL dormant: v5 / v0 must be refused"); ++bad; }
        if (a3 && NIOH3_CORE_HAS_V3(a3)) {
            volatile long* f = a3->mod_flag("StyleMeter");
            volatile long* f2 = a3->mod_flag("stylemeter");
            volatile long* fx = a3->mod_flag("NoSuchModXyz");  // absent key = on
            const uint32_t g0 = a3->generation();
            if (!f || *f != 0 || f != f2 || !fx || *fx != 1) { printf("FAIL dormant: flags (%ld)\n", f ? *f : -9); ++bad; }
            WritePrivateProfileStringW(L"Mods", L"StyleMeter", L"1", eini.c_str());  // Mod Forge style: on disk, no signal (mtime poll)
            for (int i = 0; i < 100 && (*f != 1 || s.find("Stub: SetEnabled(1)") == std::string::npos); ++i) { Sleep(50); s = ReadAll(log.c_str()); }
            if (*f != 1 || a3->generation() == g0) { puts("FAIL dormant: flag did not turn on from the ini"); ++bad; }
            if (s.find("live: [Mods] StyleMeter=1") == std::string::npos || s.find("Stub: SetEnabled(1)") == std::string::npos) { puts("FAIL dormant: no SetEnabled(1)"); ++bad; }
            WritePrivateProfileStringW(L"Mods", L"StyleMeter", L"0", eini.c_str());
            a3->mods_changed();  // Mods page style: signal
            for (int i = 0; i < 100 && *f != 0; ++i) Sleep(20);
            if (*f != 0) { puts("FAIL dormant: mods_changed did not turn it off"); ++bad; }
        }
        WritePrivateProfileStringW(L"Mods", L"StyleMeter", nullptr, eini.c_str());
        WritePrivateProfileStringW(L"Mods", L"Weather", nullptr, eini.c_str());
        DeleteFileW((root + L"\\Mods\\StyleMeter\\manifest.ini").c_str());
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke dormant OK");
        return 0;
    }
    if (dupe || duperev) {
        auto count = [&](const char* w) { int c = 0; for (size_t k = s.find(w); k != std::string::npos; k = s.find(w, k + 1)) ++c; return c; };
        char rootA[MAX_PATH * 2];
        snprintf(rootA, sizeof rootA, "single instance: active copy %ls\\Nioh3Engine.asi (pid", root.c_str());
        if (count("single instance: active copy") != 1 || count(rootA) != 1) { puts("FAIL dupe: not exactly one active line (the game-folder copy)"); ++bad; }
        if (count("] Loader: inert duplicate ") != 2) { printf("FAIL dupe: %d inert lines, want 2\n", count("] Loader: inert duplicate ")); ++bad; }
        for (auto* d : {L"scripts", L"update"}) {
            char w[MAX_PATH * 3];
            snprintf(w, sizeof w, "inert duplicate %ls\\%ls\\Nioh3Engine.asi: Nioh3Engine.asi already runs from %ls\\Nioh3Engine.asi", root.c_str(), d, root.c_str());
            if (count(w) != 1) { printf("FAIL dupe: missing '%s'\n", w); ++bad; }
            snprintf(w, sizeof w, "duplicate %ls\\Nioh3Engine.asi moved to Nioh3-old-asi-backup\\", d);
            if (count(w) != 1) { printf("FAIL dupe: missing '%s'\n", w); ++bad; }
        }
        if (count("Core API v4") != 1 || count(done.c_str()) != 1 || count("ColorFilters loaded + init (7)") != 1) {
            puts("FAIL dupe: a second loader ran (Core / modules twice)"); ++bad;
        }
        if (GetModuleHandleW(dcore.c_str())) { puts("FAIL dupe: an inert copy loaded its Core.dll"); ++bad; }
        if (GetFileAttributesW(dscr.c_str()) != INVALID_FILE_ATTRIBUTES || GetFileAttributesW(dupd.c_str()) != INVALID_FILE_ATTRIBUTES) { puts("FAIL dupe: copies not moved"); ++bad; }
        if (GetFileAttributesW((root + L"\\Nioh3Engine.asi").c_str()) == INVALID_FILE_ATTRIBUTES) { puts("FAIL dupe: the game-folder copy was moved"); ++bad; }
        WIN32_FIND_DATAW fd;
        HANDLE fh = FindFirstFileW((root + L"\\Nioh3-old-asi-backup\\*").c_str(), &fd);
        bool backed = false;
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                if (fd.cFileName[0] == L'.') continue;
                const std::wstring b = root + L"\\Nioh3-old-asi-backup\\" + fd.cFileName;
                backed = GetFileAttributesW((b + L"\\scripts\\Nioh3Engine.asi").c_str()) != INVALID_FILE_ATTRIBUTES
                      && GetFileAttributesW((b + L"\\update\\Nioh3Engine.asi").c_str()) != INVALID_FILE_ATTRIBUTES;
            } while (!backed && FindNextFileW(fh, &fd));
            FindClose(fh);
        }
        if (!backed) { puts("FAIL dupe: copies not in Nioh3-old-asi-backup\\<time>\\"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts(dupe ? "loader_smoke dupe OK" : "loader_smoke dupe_rev OK");
        return 0;
    }
    if (plhost) {
        const char* skip = plasi ? "plugins: dinput8Proxy.asi is NIOH3-Plugin-Loader; it loads the 5 plugin(s), not us"
                                 : "plugins: dinput8.dll is NIOH3-Plugin-Loader; it loads the 5 plugin(s), not us";
        if (s.find(skip) == std::string::npos) { puts("FAIL plhost skip line"); ++bad; }
        if (s.find("nioh3_plugin_initialize true") != std::string::npos) { puts("FAIL plhost: a plugin was initialised next to the real loader"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts(plasi ? "loader_smoke plasi OK" : "loader_smoke plhost OK");
        return 0;
    }
    if (pl) {
        const char* want_pl[] = {"plugins\\APlug.dll: nioh3_plugin_initialize true (game 0.0.0.0)",
                                 "plugins\\BCrash.dll: nioh3_plugin_initialize faulted, left loaded (0xC0000005",
                                 "plugins\\CRefuse.dll: nioh3_plugin_initialize false, unloaded",
                                 "plugins\\DOff.dll off ([Plugins] DOff=0)",
                                 "plugins\\ENoExport.dll loaded (no nioh3_plugin_initialize export)",
                                 "Kplug: nioh3_plugin_initialize true", "Kplug loaded from manifest + plugin init",
                                 "plugins: 4 found, init before our modules", "plugins: 2 of 4 loaded"};
        for (auto w : want_pl)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("FOld") != std::string::npos) { puts("FAIL a parked .dll.shrine-off plugin was loaded"); ++bad; }
        // TASK #197728: foreign plugins init BEFORE our modules (their start-up checks must see stock game code)
        if (s.find("APlug.dll: nioh3_plugin_initialize") > s.find("EngineFix loaded")) { puts("FAIL plugins must init before our modules"); ++bad; }
        if (s.find("plugins: 2 of 4 loaded") > s.find("ColorFilters loaded")) { puts("FAIL plugin pass not finished before our first module"); ++bad; }
        const WantRow rows[] = {{"plugins\\APlug.dll", N3MOD_LOADED, 0}, {"plugins\\BCrash.dll", N3MOD_FAULTED, 0xC0000005u}, {"plugins\\CRefuse.dll", N3MOD_FAILED, 0},
                                {"plugins\\DOff.dll", N3MOD_OFF, 0}, {"plugins\\ENoExport.dll", N3MOD_LOADED, 0}, {"Mods\\Kplug\\Kplug.dll", N3MOD_LOADED, 0}};
        WantRows(root, rows, 6, bad);
        const std::string a = ReadAll((root + L"\\plugins\\APlug.dll.txt").c_str());
        const std::string k = ReadAll((root + L"\\Mods\\Kplug\\Kplug.dll.txt").c_str());
        if (a.find("api=1 ver=0.0.0.0 root=") != 0 || a.find("\\plugins\n") == std::string::npos) { printf("FAIL APlug param '%s'\n", a.c_str()); ++bad; }
        if (k.find("\\Mods\\Kplug\n") == std::string::npos) { printf("FAIL Kplug plugins_dir '%s'\n", k.c_str()); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke pl OK");
        return 0;
    }
    if (mf) {
        const char* want_mf[] = {"manifest Mods\\Alpha\\manifest.ini skipped: Dll must be",
                                 "StyleMeter loaded + init (7)",
                                 "Twin loaded + init (7)", "manifest Twin in Mods\\Gamma skipped: another folder already has that name",
                                 "Delta missing (Mods\\Delta\\Delta.dll), skipped", "Eps off ([Mods] Eps=0)",
                                 "FaultMod Nioh3Mod_Init faulted (0xC0000005), left loaded",
                                 "Zeta loaded + init (7)", "CamKi loaded + init (7)",
                                 doneMf.c_str()};
        for (auto w : want_mf)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        const WantRow rows[] = {{"Mods\\FaultMod\\FaultMod.dll", N3MOD_FAULTED, 0xC0000005u}, {"Mods\\Eps\\Eps.dll", N3MOD_OFF, 0}, {"Mods\\Delta\\Delta.dll", N3MOD_MISSING, 0},
                                {"Mods\\Zeta\\Zeta.dll", N3MOD_LOADED, 0}, {"Mods\\CamKi\\Nioh3CamKiProbe.dll", N3MOD_LOADED, 0}};
        WantRows(root, rows, 5, bad);
        if (s.find("CamKi loaded") > s.find("Twin loaded")) { puts("FAIL manifest mods must load after the built-ins"); ++bad; }
        if (s.find("Twin loaded") > s.find("Zeta loaded")) { puts("FAIL manifest folders must load in name order"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke mf OK");
        return 0;
    }
    if (req) {
        const char* want_req[] = {
            "StyleMeter needs Training, which is off ([Mods] Training=0): StyleMeter does nothing this launch. Turn on Training in Mod Forge and restart",
            "Needy needs Ghost, which is not installed",
            "Needy loaded + init (7)"};
        for (auto w : want_req)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("Needy needs CamKi") != std::string::npos) { puts("FAIL a loaded requirement was reported"); ++bad; }
        // 2.0.28 (rule 13): Enemy AI and Boss Insert work with Training off; no built-in requirement is reported for them
        if (s.find("EnemyAI needs") != std::string::npos || s.find("BossInsert needs") != std::string::npos) { puts("FAIL Enemy AI / Boss Insert reported as needing Training"); ++bad; }
        // mod combos: one INFO line per combo whose two mods both loaded, none when the partner is off
        if (s.find("combo: Needy + CamKi: both on") == std::string::npos) { puts("FAIL missing the live combo line"); ++bad; }
        if (s.find("combo: Needy + Training") != std::string::npos) { puts("FAIL a combo with a mod that is off was logged"); ++bad; }
        // forward compatible: a key this loader does not know is logged and skipped; Needy still loads (checked above)
        if (s.find("Needy\\manifest.ini: line 7: unknown [Mod] key futurekey (ignored)") == std::string::npos) { puts("FAIL missing the ignored-key line"); ++bad; }
        if (s.find("FrameMeter needs") != std::string::npos && s.find("FrameMeter loaded") == std::string::npos) { puts("FAIL warned for a mod that is off"); ++bad; }
        if (s.find("needs Training") > s.find("done: ")) { puts("FAIL the Requires lines must come before the done line"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke req OK");
        return 0;
    }
    if (stampm) {
        const char* w[] = {"old Nioh3EngineFix.asi in the game folder moved to Nioh3-old-asi-backup\\",
                           "old Nioh3Training.asi in the game folder moved to Nioh3-old-asi-backup\\",
                           "EngineFix skipped this launch: its old Nioh3EngineFix.asi was just moved out",
                           "Training skipped this launch: its old Nioh3Training.asi was just moved out",
                           "CamKi loaded + init (7)"};
        for (auto x : w)
            if (s.find(x) == std::string::npos) { printf("FAIL missing '%s'\n", x); ++bad; }
        if (GetFileAttributesW((root + L"\\Nioh3EngineFix.asi").c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW((root + L"\\Nioh3Training.asi").c_str()) != INVALID_FILE_ATTRIBUTES) { puts("FAIL old root copies still there"); ++bad; }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts("loader_smoke stamp OK");
        return 0;
    }
    if (sub || sub2) {
        const bool gone = GetFileAttributesW(upd.c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(scr.c_str()) == INVALID_FILE_ATTRIBUTES;
        if (!gone) { puts("FAIL old copies still in update\\ / scripts\\"); ++bad; }
        if (sub && GetFileAttributesW((root + L"\\Nioh3BossInsert.asi").c_str()) != INVALID_FILE_ATTRIBUTES) { puts("FAIL older root copy not moved"); ++bad; }
        if (sub && GetFileAttributesW((root + L"\\Nioh3Weather.asi").c_str()) == INVALID_FILE_ATTRIBUTES) { puts("FAIL newer root copy was moved"); ++bad; }
        if (sub) DeleteFileW((root + L"\\Nioh3Weather.asi").c_str());
        if (sub) {
            const char* w[] = {"old Nioh3EngineFix.asi in update\\ moved to Nioh3-old-asi-backup\\",
                               "old Nioh3Training.asi in scripts\\ moved to Nioh3-old-asi-backup\\",
                               "EngineFix skipped: old Nioh3EngineFix.asi in the game folder; delete it",
                               "Training skipped this launch: its old Nioh3Training.asi was just moved out (the next launch loads the module)",
                               "old Nioh3BossInsert.asi in the game folder moved to Nioh3-old-asi-backup\\",
                               "BossInsert skipped this launch: its old Nioh3BossInsert.asi was just moved out",
                               "Weather skipped: old Nioh3Weather.asi in the game folder; delete it",
                               "CamKi loaded + init (7)"};
            for (auto x : w)
                if (s.find(x) == std::string::npos) { printf("FAIL missing '%s'\n", x); ++bad; }
            if (s.find("EngineFix loaded") != std::string::npos || s.find("Training loaded") != std::string::npos) {
                puts("FAIL a module loaded next to its old copy"); ++bad;
            }
            WIN32_FIND_DATAW fd;
            HANDLE fh = FindFirstFileW((root + L"\\Nioh3-old-asi-backup\\*").c_str(), &fd);
            bool backed = false;
            if (fh != INVALID_HANDLE_VALUE) {
                do {
                    if (fd.cFileName[0] == L'.') continue;
                    const std::wstring b = root + L"\\Nioh3-old-asi-backup\\" + fd.cFileName;
                    backed = GetFileAttributesW((b + L"\\update\\Nioh3EngineFix.asi").c_str()) != INVALID_FILE_ATTRIBUTES
                          && GetFileAttributesW((b + L"\\scripts\\Nioh3Training.asi").c_str()) != INVALID_FILE_ATTRIBUTES;
                } while (!backed && FindNextFileW(fh, &fd));
                FindClose(fh);
            }
            if (!backed) { puts("FAIL old copies not in Nioh3-old-asi-backup\\<time>\\"); ++bad; }
        } else {
            for (auto x : {"EngineFix loaded + init (7)", "Training loaded + init (7)", "BossInsert loaded + init (7)", "Weather loaded + init (7)"})
                if (s.find(x) == std::string::npos) { printf("FAIL missing '%s'\n", x); ++bad; }
            if (s.find("moved to Nioh3-old-asi-backup") != std::string::npos || s.find("skipped:") != std::string::npos || s.find("skipped this launch") != std::string::npos) {
                puts("FAIL second launch still found old copies"); ++bad;
            }
        }
        if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
        puts(sub ? "loader_smoke sub OK" : "loader_smoke sub2 OK");
        return 0;
    }
    if (dbl) {
        // the old root copy is what runs then: it has a row of its own, and the module's row says it was skipped
        const WantRow rows[] = {{"Nioh3Training.asi", N3MOD_WAITING, 0}, {"Mods\\Training\\Nioh3Training.dll", N3MOD_SKIPPED, 0}, {"Mods\\Weather\\Nioh3Weather.dll", N3MOD_LOADED, 0}};
        WantRows(root, rows, 3, bad);
        if (s.find(doneDbl) == std::string::npos) { printf("FAIL missing '%s'\n", doneDbl.c_str()); ++bad; }
        for (auto w : want_dbl)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        if (s.find("ColorFilters loaded") != std::string::npos) { puts("FAIL ColorFilters loaded next to its old .asi"); ++bad; }
        if (s.find("Diagnostics loaded") != std::string::npos) { puts("FAIL Diagnostics loaded next to its old .asi"); ++bad; }
        if (s.find("FramePacing loaded") != std::string::npos) { puts("FAIL FramePacing loaded next to its old .asi"); ++bad; }
        if (s.find("Streaming loaded") != std::string::npos) { puts("FAIL Streaming loaded next to its old .asi"); ++bad; }
        if (s.find("FpsShaders loaded") != std::string::npos) { puts("FAIL FpsShaders loaded next to its old .asi"); ++bad; }
        if (s.find("StyleMeter loaded") != std::string::npos) { puts("FAIL StyleMeter loaded next to its old .asi"); ++bad; }
        if (s.find("FrameMeter loaded") != std::string::npos) { puts("FAIL FrameMeter loaded next to its old .asi"); ++bad; }
        if (s.find("Training loaded") != std::string::npos) { puts("FAIL Training loaded next to its old .asi"); ++bad; }
        if (s.find("CamKi loaded") != std::string::npos) { puts("FAIL CamKi loaded next to its old .asi"); ++bad; }
    } else {
        if (s.find(done) == std::string::npos) { printf("FAIL missing '%s'\n", done.c_str()); ++bad; }
        for (auto w : want)
            if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
        // fixed order: EngineFix, then BossInsert, then Training, then CamKi
        if (s.find("ColorFilters loaded") > s.find("Diagnostics loaded")) { puts("FAIL ColorFilters order"); ++bad; }
        if (s.find("Diagnostics loaded") > s.find("FramePacing loaded")) { puts("FAIL Diagnostics order"); ++bad; }
        if (s.find("FramePacing loaded") > s.find("Streaming loaded")) { puts("FAIL FramePacing order"); ++bad; }
        if (s.find("Streaming loaded") > s.find("FpsShaders loaded")) { puts("FAIL Streaming order"); ++bad; }
        if (s.find("FpsShaders loaded") > s.find("EngineFix loaded")) { puts("FAIL FpsShaders order"); ++bad; }
        if (s.find("EngineFix loaded") > s.find("Training loaded")) { puts("FAIL order"); ++bad; }
        if (s.find("BossInsert loaded") > s.find("Training loaded")) { puts("FAIL BossInsert order"); ++bad; }
        if (s.find("SoulCores loaded") > s.find("Training loaded")) { puts("FAIL SoulCores order"); ++bad; }
        if (s.find("EnemyAI loaded") > s.find("StyleMeter loaded")) { puts("FAIL StyleMeter order"); ++bad; }
        if (s.find("StyleMeter loaded") > s.find("FrameMeter loaded")) { puts("FAIL FrameMeter order"); ++bad; }
        if (s.find("FrameMeter loaded") > s.find("Training loaded")) { puts("FAIL FrameMeter before Training"); ++bad; }
        if (s.find("FrameMeter loaded") > s.find("DpsMeter loaded")) { puts("FAIL DpsMeter order"); ++bad; }
        if (s.find("DpsMeter loaded") > s.find("Training loaded")) { puts("FAIL DpsMeter before Training"); ++bad; }
        // TASK #197465: the four mods split out of Training load after DpsMeter and before Training, in list order
        if (s.find("FrameMeter loaded") > s.find("ArtsProficiency loaded")) { puts("FAIL ArtsProficiency order"); ++bad; }
        if (s.find("ArtsProficiency loaded") > s.find("Training loaded")) { puts("FAIL ArtsProficiency before Training"); ++bad; }
        // 2.0.28: TokoyamiWatch and PlayerLog are tools (Mods\Tools), not modules of the fixed list
        if (s.find("TokoyamiWatch") != std::string::npos) { puts("FAIL TokoyamiWatch is not in the module list any more"); ++bad; }
        if (s.find("PlayerLog") != std::string::npos) { puts("FAIL PlayerLog is not in the module list any more"); ++bad; }
        if (s.find("Training loaded") > s.find("CamKi loaded")) { puts("FAIL CamKi order"); ++bad; }
    }
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    puts(dbl ? "loader_smoke dbl OK" : "loader_smoke OK");
    return 0;
}

// ---- "tools" (Core v4, tools/README-tools.md) ----
// Mods\Tools\Stubsvc (Tool=1) publishes "stubsvc" before any mod loads; Mods\Tools\NoFlag (no Tool=1) is refused; a manifest mod
// with Uses= loads; then this process plays a mod and the game: get / acquire / release (the tool's watcher logs refs), the ledger,
// the tick on the fake pump call (order, gate, fault), fight context.
typedef struct StubSvcT { uint32_t size, version; int (*twice)(int); } StubSvcT;
static int RunTools(const std::wstring& root, const std::wstring& log) {
    const std::wstring tools = root + L"\\Mods\\Tools", stubTool = root + L"\\stub_tool.dll", stubMod = root + L"\\Mods\\CamKi\\Nioh3CamKiProbe.dll";
    CreateDirectoryW(tools.c_str(), nullptr);
    CreateDirectoryW((tools + L"\\Stubsvc").c_str(), nullptr);
    CreateDirectoryW((tools + L"\\NoFlag").c_str(), nullptr);
    CreateDirectoryW((root + L"\\Mods\\Usery").c_str(), nullptr);
    CreateDirectoryW((root + L"\\Mods\\Stubsvc").c_str(), nullptr);  // 2.0.28: an older layout's Mods\<tool name> folder (Mods\TokoyamiWatch)
    if (!PutFile(tools + L"\\Stubsvc\\manifest.ini", "[Mod]\nName=Stubsvc\nDll=Nioh3Stubsvc.dll\nTool=1\n") ||
        !PutFile(tools + L"\\NoFlag\\manifest.ini", "[Mod]\nName=NoFlag\nDll=Nioh3Stubsvc.dll\n") ||
        !PutFile(root + L"\\Mods\\Usery\\manifest.ini", "[Mod]\nName=Usery\nVersion=3.1\nDll=Usery.dll\nUses=Stubsvc, Combat\nLog=elsewhere.log\nLogIn=root\n") ||
        !PutFile(root + L"\\Mods\\Stubsvc\\manifest.ini", "[Mod]\nName=Stubsvc\nInternal=1\nDll=Usery.dll\n") ||
        !CopyFileW(stubTool.c_str(), (tools + L"\\Stubsvc\\Nioh3Stubsvc.dll").c_str(), FALSE) ||
        !CopyFileW(stubTool.c_str(), (tools + L"\\NoFlag\\Nioh3Stubsvc.dll").c_str(), FALSE) ||
        !CopyFileW(stubMod.c_str(), (root + L"\\Mods\\Stubsvc\\Usery.dll").c_str(), FALSE) || !CopyFileW(stubMod.c_str(), (root + L"\\Mods\\Usery\\Usery.dll").c_str(), FALSE)) { puts("FAIL tools staging"); return 1; }
    HMODULE h = LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str());
    if (!h) { printf("FAIL load asi %lu\n", GetLastError()); return 1; }
    std::string s;
    for (int i = 0; i < 1200 && s.find("Loader: done:") == std::string::npos; ++i) { Sleep(50); s = ReadAll(log.c_str()); }
    int bad = 0;
    auto need = [&](const char* w) { if (s.find(w) == std::string::npos) { printf("FAIL tools: missing '%s'\n", w); ++bad; } };
    need("Core API v4");
    need("Core v4: services ready");
    need("service 'stubsvc' v1 (16 bytes) published by Stubsvc");
    need("StubTool: refs 0");
    need("StubTool: publish 1 watch 1");
    need("tool Stubsvc loaded + init (5)");
    need("StubTool: all modules listed: Usery 1");  // the whole list is there when the first tool starts
    need("Mods\\Tools\\NoFlag skipped: its manifest has no Tool=1");
    need("Usery loaded + init (7)");
    need("manifest Stubsvc in Mods\\Stubsvc skipped: Stubsvc is a tool now (Mods\\Tools); delete the old folder");
    const size_t tl = s.find("tool Stubsvc loaded"), cf = s.find("ColorFilters loaded");
    if (tl == std::string::npos || cf == std::string::npos || tl > cf) { puts("FAIL tools: the tool must load before the mods"); ++bad; }
    if (s.find("Stubsvc off") != std::string::npos || s.find("Loader: Stubsvc loaded") != std::string::npos) { puts("FAIL tools: tool treated as a mod"); ++bad; }
    HMODULE core = GetModuleHandleW(L"Core.dll");
    auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* a = get ? get(4) : nullptr;
    if (!NIOH3_CORE_HAS_V4(a)) { puts("FAIL tools: no v4 table"); printf("--- log ---\n%s", s.c_str()); return 1; }
    // every module of this install (Core's own service "modules"): state, files and texts are the real ones
    {
        uint32_t ms = 0;
        const N3ModulesApi* m = (const N3ModulesApi*)a->svc_get(N3_MODULES_SVC, 1, &ms);
        if (!m || ms != sizeof(N3ModulesApi)) { puts("FAIL tools: no modules service"); return 1; }
        CheckModules(m, root, bad);
        const N3ModuleInfo* const u = ModRow(m, "Usery");
        const N3ModuleInfo* const st = ModRow(m, "Stubsvc");
        const N3ModuleInfo* const own = ModRow(m, "ColorFilters");
        const N3ModuleInfo* const br = ModRow(m, "CombatFlow");
        const N3ModuleInfo* const nf = ModRow(m, "NoFlag");
        const N3ModuleInfo* const co = m->get(0, sizeof(N3ModuleInfo));
        auto want = [&](bool ok, const char* what) { if (!ok) { printf("FAIL tools: modules: %s\n", what); ++bad; } };
        want(co && co->kind == N3MOD_KIND_CORE && co->state == N3MOD_LOADED && co->image == (void*)GetModuleHandleW(L"Core.dll") && N3ModMayRead(co) &&
             !_wcsicmp(co->log, (root + L"\\Nioh3Engine.log").c_str()), "Core is row 0");
        // a stranger with a manifest: listed and loaded, but not ours, whatever it says
        want(u && u->state == N3MOD_LOADED && u->image && u->flags == N3MOD_F_MANIFEST && !strcmp(u->version, "3.1") && !strcmp(u->file, "Mods\\Usery\\Usery.dll") &&
             !_wcsicmp(u->log, (root + L"\\elsewhere.log").c_str()) && !N3ModMayRead(u), "a mod that is not ours");
        want(st && st->kind == N3MOD_KIND_TOOL && st->state == N3MOD_LOADED && !*st->ini, "a tool");
        want(nf && nf->state == N3MOD_SKIPPED && !nf->image, "a tool that was skipped");
        // no manifest in this fake install: our module still has its files, by the usual names
        want(own && N3ModMayRead(own) && own->state == N3MOD_LOADED && !(own->flags & N3MOD_F_MANIFEST) && !_wcsicmp(own->ini, (root + L"\\Mods\\ColorFilters\\Nioh3ColorFilters.ini").c_str()), "one of ours");
        want(br && br->state == N3MOD_MISSING && !br->file_size && !br->file_time && !br->image, "one that is not installed");
        int again = 0;
        for (int i = 0; i < m->count(); ++i) { const N3ModuleInfo* r = m->get(i, sizeof *r); again += r && !strcmp(r->name, "Stubsvc") && r->state == N3MOD_SKIPPED; }
        want(again == 1, "the old folder of a tool is there, skipped");
    }
    // registry
    uint32_t sz = 0;
    const N3StartApi* st = (const N3StartApi*)a->svc_get(N3_START_SVC, 1, nullptr);  // one owner; the keys are Core's
    if (!st || a->ctx_get(N3CTX_START_STAGE, N3START_NONE) != N3START_NONE || st->stage("", 1) || st->stage(nullptr, 1) || !st->stage("A", N3START_STARTING) ||
        st->stage("B", N3START_DONE) || st->worker_cap("B", 3) || !st->worker_cap("A", 6) || !st->loader_cap("A", 16) ||
        a->ctx_get(N3CTX_START_STAGE, 0) != N3START_STARTING || a->ctx_get(N3CTX_START_WORKER_CAP, 0) != 6 || a->ctx_get(N3CTX_START_LOADER_CAP, 0) != 16 ||
        !st->stage("A", N3START_DONE) || a->ctx_get(N3CTX_START_STAGE, 0) != N3START_DONE) { puts("FAIL tools: service start"); ++bad; }
    const StubSvcT* t = (const StubSvcT*)a->svc_get("stubsvc", 1, &sz);
    if (!t || sz != sizeof(StubSvcT) || t->version != 1 || t->twice(21) != 42) { puts("FAIL tools: svc_get"); ++bad; }
    if (a->svc_get("STUBSVC", 2, nullptr) || a->svc_get("combat", 1, nullptr)) { puts("FAIL tools: too new / absent must be NULL"); ++bad; }
    if (a->svc_publish("stubsvc", 1, t, sz, "Impostor") != 0) { puts("FAIL tools: second owner must be refused"); ++bad; }
    if (a->svc_get("stubsvc", 1, nullptr) != t) { puts("FAIL tools: first owner must keep the name"); ++bad; }
    if (a->svc_acquire("stubsvc", "Usery") != 1 || a->svc_acquire("stubsvc", "Usery") != 1 || a->svc_acquire("stubsvc", "BossRush") != 2 ||
        a->svc_refs("stubsvc") != 2 || a->svc_release("stubsvc", "Usery") != 1 || a->svc_release("stubsvc", "Usery") != 1 ||
        a->svc_release("stubsvc", "BossRush") != 0) { puts("FAIL tools: refs"); ++bad; }
    if (a->svc_acquire("combat", "BossRush") != 1 || a->svc_release("combat", "BossRush") != 0) { puts("FAIL tools: refs before publish"); ++bad; }
    // a release that comes while the watcher still handles the acquire: the watcher must end on the real total, not on the old 1
    {
        static struct { HANDLE in, go; volatile long last; const Nioh3CoreApi* a; } o;
        o.in = CreateEventW(nullptr, TRUE, FALSE, nullptr), o.go = CreateEventW(nullptr, TRUE, FALSE, nullptr), o.last = -1, o.a = a;
        a->svc_watch("ordersvc", [](void*, int refs) {
            if (refs == 1) { SetEvent(o.in); WaitForSingleObject(o.go, 5000); }
            InterlockedExchange(&o.last, refs);
        }, nullptr, "Smoke");
        HANDLE th = CreateThread(nullptr, 0, [](void*) -> DWORD { o.a->svc_acquire("ordersvc", "BossRush"); return 0; }, nullptr, 0, nullptr);
        WaitForSingleObject(o.in, 5000);
        a->svc_release("ordersvc", "BossRush");
        SetEvent(o.go);
        WaitForSingleObject(th, 10000);
        CloseHandle(th), CloseHandle(o.in), CloseHandle(o.go);
        if (o.last != 0 || a->svc_refs("ordersvc") != 0) { printf("FAIL tools: the refs watcher ended on %ld, the total is %d\n", o.last, a->svc_refs("ordersvc")); ++bad; }
    }
    // ledger
    static unsigned char site[32];
    const uintptr_t sa = (uintptr_t)site;
    if (a->hook_claim(sa, 5, "Combat") != 1 || a->hook_claim(sa, 5, "combat") != 1 || a->hook_claim(sa + 4, 2, "Training") != 0 ||
        a->hook_claim(sa + 5, 5, "Training") != 1 || !a->hook_owner(sa + 4) || strcmp(a->hook_owner(sa + 4), "Combat") ||
        strcmp(a->hook_owner(sa + 5), "Training") || a->hook_owner(sa + 10)) { puts("FAIL tools: hook ledger"); ++bad; }
    // tick on the fake pump call: point its E8 at FakeNativePump first (the "game")
    {
        DWORD old = 0;
        VirtualProtect(g_fake_pump, sizeof g_fake_pump, PAGE_EXECUTE_READWRITE, &old);
        *(int32_t*)(g_fake_pump + 1) = (int32_t)((intptr_t)&FakeNativePump - (intptr_t)(g_fake_pump + 5));
        VirtualProtect(g_fake_pump, sizeof g_fake_pump, old, &old);
        FlushInstructionCache(GetCurrentProcess(), g_fake_pump, sizeof g_fake_pump);
    }
    static volatile long gateOn = 1, gateOff = 0;
    static const char cA = 'a', cB = 'b', cC = 'c', cD = 'd';
    if (a->tick_state() != 0) { puts("FAIL tools: tick state before the first add"); ++bad; }
    const int hB = a->tick_add(10, TickA, (void*)&cB, &gateOn, "Zed");
    const int hA = a->tick_add(-5, TickA, (void*)&cA, nullptr, "Mid");
    const int hC = a->tick_add(10, TickA, (void*)&cC, nullptr, "Alpha");   // same order as B: owner name first
    const int hD = a->tick_add(0, TickA, (void*)&cD, &gateOff, "Gated");   // gate 0: skipped
    const int hF = a->tick_add(1, TickFault, nullptr, nullptr, "Faulty");
    if (!hA || !hB || !hC || !hD || !hF || a->tick_add(3, TickA, (void*)&cA, nullptr, "Mid") != hA) { puts("FAIL tools: tick_add handles"); ++bad; }
    for (int i = 0; i < 200 && a->tick_state() == 0; ++i) Sleep(25);
    if (a->tick_state() != 1) { printf("FAIL tools: tick state %d\n", a->tick_state()); ++bad; }
    const char* own = a->hook_owner((uintptr_t)g_fake_pump);
    if (!own || strcmp(own, "Core.Tick")) { puts("FAIL tools: the pump call must be owned by Core.Tick"); ++bad; }
    typedef uint64_t (*PumpT)(uint64_t, uint64_t, uint64_t, uint64_t);
    // read the site through volatile: Core rewrote it behind the compiler's back
    volatile const unsigned char* vs = g_fake_pump;
    auto dest = [&]() {
        int32_t rel;
        unsigned char b[4];
        for (int i = 0; i < 4; ++i) b[i] = vs[1 + i];
        memcpy(&rel, b, 4);
        return (PumpT)(g_fake_pump + 5 + rel);
    };
    if (vs[0] != 0xE8 || dest() == (PumpT)&FakeNativePump) { puts("FAIL tools: pump call not chained"); ++bad; }
    else {
        g_tick_trace[0] = 0;
        const uint64_t r = dest()(1, 2, 3, 4);
        if (r != 10 || g_pump_native_calls != 1 || strcmp(g_tick_trace, "acb")) { printf("FAIL tools: frame 1 r=%llu native=%ld trace '%s'\n", (unsigned long long)r, g_pump_native_calls, g_tick_trace); ++bad; }
        gateOff = 1; a->tick_remove(hC); g_tick_trace[0] = 0;
        dest()(0, 0, 0, 0);
        if (strcmp(g_tick_trace, "adb") || g_pump_native_calls != 2) { printf("FAIL tools: frame 2 trace '%s'\n", g_tick_trace); ++bad; }
        s = ReadAll(log.c_str());
        need("tick: first game-thread tick");
        need("tick: Faulty (handle 5) faulted");
        if (s.find("tick: Faulty (handle 5) faulted") != s.rfind("tick: Faulty (handle 5) faulted")) { puts("FAIL tools: the fault must be logged once"); ++bad; }
    }
    // fight context
    a->ctx_set("fight.token", 77);
    a->ctx_set("Session.Mode", 2);
    if (a->ctx_get("fight.token", -1) != 77 || a->ctx_get("session.mode", -1) != 2 || a->ctx_get("nope", -3) != -3) { puts("FAIL tools: ctx"); ++bad; }
    s = ReadAll(log.c_str());
    need("StubTool: refs 1");
    need("StubTool: refs 2");
    need("service 'stubsvc' from Impostor refused: Stubsvc already publishes it");
    need("refused, Combat already owns it");
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    puts("loader_smoke tools OK");
    return 0;
}

// ---- "faults <stub_fault.dll> reports|none" ---- modules that fault while they load. The Reports tool (LoadFirst=1) is there before the
// plugins and hears of each real fault once; without it the same modules fail with the same rows, and everything else still loads.
static int RunFaults(const std::wstring& root, const std::wstring& log, const std::wstring& stub, bool reports) {
    auto mod = [&](const std::wstring& dir, const std::string& name, const char* keys) {
        MakeDirs(root + L"\\" + dir);
        return PutFile(root + L"\\" + dir + L"manifest.ini", "[Mod]\nName=" + name + "\nDll=" + name + ".dll\n" + keys) &&
               CopyFileW(stub.c_str(), (root + L"\\" + dir + Wide(name) + L".dll").c_str(), FALSE);
    };
    bool ok = mod(L"Mods\\Tools\\Atool\\", "Atool", "Tool=1\n") && (!reports || mod(L"Mods\\Tools\\Reports\\", "Reports", "Tool=1\nLoadFirst=1\n"));
    for (const char* n : {"DllFault", "DllProbe", "DllRefuse", "InitFault", "InitOver", "ZLast"}) ok = ok && mod(L"Mods\\" + Wide(n) + L"\\", n, "");
    MakeDirs(root + L"\\plugins\\");
    ok = ok && CopyFileW(stub.c_str(), (root + L"\\plugins\\DllFault.dll").c_str(), FALSE);
    HANDLE gm = CreateMutexA(nullptr, TRUE, "Nioh3_Mutex");
    if (!ok || !gm) { puts("FAIL faults staging"); return 1; }
    const std::string s = RunLoader(root, log);
    int bad = 0;
    auto count = [&](const std::string& w) { int n = 0; for (size_t k = 0; (k = s.find(w, k)) != std::string::npos; k += w.size()) ++n; return n; };
    auto want = [&](const char* w, int n) { if (count(w) != n) { printf("FAIL faults: %d times '%s', not %d\n", count(w), w, n); ++bad; } };
    want("StubReports: fault", reports ? 5 : 0);
    want("StubReports: fault plugins\\DllFault.dll phase 1 code C0000005 place known", reports);
    want("StubReports: fault DllFault phase 1 code C0000005 place known", reports);
    want("StubReports: fault DllRefuse phase 1 code C0000005 place known", reports);
    want("StubReports: fault InitFault phase 2 code C0000005 place known", reports);
    want("StubReports: fault InitOver phase 2 code C00000FD place unknown", reports);
    want("DllFault load faulted (0xC0000005)", 1);
    want("DllProbe loaded + init (7)", 1);
    want("InitFault Nioh3Mod_Init faulted (0xC0000005), left loaded", 1);
    want("InitOver Nioh3Mod_Init faulted (0xC00000FD), left loaded", 1);
    want("ZLast loaded + init (7)", 1);
    want("CamKi loaded + init (7)", 1);
    const size_t first = s.find("tool Reports loaded + init (1)"), plug = s.find("plugins: 1 found"), tool = s.find("tool Atool loaded");
    if (plug == std::string::npos || tool == std::string::npos || tool < plug || (reports && first > plug)) { puts("FAIL faults: Reports, then the plugins, then the other tools"); ++bad; }
    const WantRow rows[] = {{"Mods\\DllFault\\DllFault.dll", N3MOD_FAULTED, 0xC0000005}, {"plugins\\DllFault.dll", N3MOD_FAULTED, 0xC0000005},
                            {"Mods\\InitOver\\InitOver.dll", N3MOD_FAULTED, 0xC00000FD}, {"Mods\\DllProbe\\DllProbe.dll", N3MOD_LOADED, 0}};
    WantRows(root, rows, sizeof rows / sizeof *rows, bad);
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    printf("loader_smoke faults OK (%s)\n", reports ? "Reports there" : "no Reports");
    return 0;
}

// ---- "tell <stub_fault.dll> <case>" ---- a tool with Tell= in its manifest that cannot run: one message box, unless the player has
// switched off everything it does. user32's MessageBoxW is patched in this process, so no box is ever on the screen.
static volatile long g_boxes;
static std::wstring g_boxText, g_boxTitle;
static void (*g_boxOpen)();  // what goes on while the box is open
static int WINAPI FakeBox(HWND, const wchar_t* text, const wchar_t* title, UINT) {
    if (InterlockedIncrement(&g_boxes) == 1) { g_boxText = text; g_boxTitle = title; }
    if (g_boxOpen) g_boxOpen();
    return IDOK;
}
static bool PatchBox() {
    const HMODULE u = LoadLibraryW(L"user32.dll");
    auto* const p = u ? (unsigned char*)GetProcAddress(u, "MessageBoxW") : nullptr;
    DWORD old = 0;
    if (!p || !VirtualProtect(p, 12, PAGE_EXECUTE_READWRITE, &old)) return false;
    const auto to = (uint64_t)&FakeBox;
    p[0] = 0x48; p[1] = 0xB8; memcpy(p + 2, &to, 8); p[10] = 0xFF; p[11] = 0xE0;  // mov rax, to; jmp rax
    VirtualProtect(p, 12, old, &old);
    return FlushInstructionCache(GetCurrentProcess(), p, 12) != 0;
}
static int RunTell(const std::wstring& root, const std::wstring& log, const std::wstring& stub, const std::string& how) {
    struct Case { const char* how; const char* dll; int file; const char* ini; int boxes; const wchar_t* says; };  // file: 0 none, 1 the stub, 2 no DLL at all
    static const Case kCases[] = {
        {"missing", "Teller", 0, nullptr, 1, L"This file is missing or could not be loaded:\nMods\\Tools\\Teller\\Teller.dll"},
        {"broken", "Teller", 2, "[Menu]\nEnabled=1\n", 1, L"This file is missing or could not be loaded:\nMods\\Tools\\Teller\\Teller.dll"},
        {"dllfault", "DllFault", 1, "[Menu]\nEnabled=0\n", 1, L"This file is missing or could not be loaded:\n"},  // Hud.Counter is absent = on
        {"initfault", "InitFault", 1, "[Menu]\nEnabled=0\n[Hud]\nCounter=2\n", 1, L"This file could not start:\nMods\\Tools\\Teller\\InitFault.dll"},
        {"refuse", "InitRefuse", 1, nullptr, 1, L"This file could not start:\n"},
        {"off", "Teller", 0, "[Menu]\nEnabled=0\n[Hud]\nCounter=0\n", 0, L""},
        {"fine", "Teller", 1, nullptr, 0, L""},
        {"silent", "Teller", 0, nullptr, 0, L""}};  // no Tell= in the manifest: the log line only
    const Case* c = nullptr;
    for (const Case& k : kCases) if (how == k.how) c = &k;
    const std::wstring dir = root + L"\\Mods\\Tools\\Teller\\", dll = dir + Wide(c ? c->dll : "") + L".dll";
    MakeDirs(dir);
    const std::string tell = how == "silent" ? "" : "Tell=The thing is gone.\nTellWhen=Menu.Enabled, Hud.Counter\n";
    // a second broken tool: still one box
    MakeDirs(root + L"\\Mods\\Tools\\Zeller\\");
    if (!c || !PatchBox() || !PutFile(dir + L"manifest.ini", std::string("[Mod]\nName=Teller\nTool=1\nIni=t.ini\nDll=") + c->dll + ".dll\n" + tell) ||
        (c->file == 1 && !CopyFileW(stub.c_str(), dll.c_str(), FALSE)) || (c->file == 2 && !PutFile(dll, "not a DLL")) ||
        (c->ini && !PutFile(dir + L"t.ini", c->ini)) ||
        (how == "missing" && !PutFile(root + L"\\Mods\\Tools\\Zeller\\manifest.ini", "[Mod]\nName=Zeller\nTool=1\nDll=z.dll\nTell=Second.\n"))) { puts("FAIL tell staging"); return 1; }
    const std::string s = RunLoader(root, log);
    for (int i = 0; i < 100 && g_boxes < c->boxes; ++i) Sleep(50);
    Sleep(200);  // one box too many would be there by now
    int bad = 0;
    if (g_boxes != c->boxes) { printf("FAIL tell %s: %ld boxes, not %d\n", c->how, g_boxes, c->boxes); ++bad; }
    else if (c->boxes && (g_boxTitle != L"Nioh 3 mods" || g_boxText.rfind(L"The thing is gone.\n\n", 0) || g_boxText.find(c->says) == std::wstring::npos ||
                          g_boxText.find(L"Nioh3-Setup.exe or Mod Forge") == std::wstring::npos)) { printf("FAIL tell %s: the box says '%ls'\n", c->how, g_boxText.c_str()); ++bad; }
    if ((s.find("no message to the player") != std::string::npos) != (how == "off") || s.find("CamKi loaded + init (7)") == std::string::npos) { printf("FAIL tell %s: log\n", c->how); ++bad; }
    if (bad) { printf("--- log ---\n%s", s.c_str()); return 1; }
    printf("loader_smoke tell %s OK\n", c->how);
    return 0;
}
// ---- "pwait" ---- the wait of a mod that loads before the plugins (shared/plugins_wait.h), against a made-up Core
static int64_t g_pwKey;
static bool g_pwHas;
static std::string g_pwLog;
static int RunPluginsWait() {
    Nioh3CoreApi a = {};
    a.version = 4;
    a.size = sizeof a;
    a.ctx_get = [](const char* k, int64_t def) -> int64_t { return g_pwHas && !strcmp(k, "loader.plugins.through") ? g_pwKey : def; };
    a.log = [](const char* tag, int level, const char* fmt, ...) {
        char b[256];
        va_list v;
        va_start(v, fmt);
        vsnprintf(b, sizeof b, fmt, v);
        va_end(v);
        g_pwLog += std::to_string(level) + " " + tag + ": " + b + "\n";
    };
    int bad = 0;
    auto run = [&](const char* name, bool has, int64_t key, const Nioh3CoreApi* api, ULONGLONG limit, DWORD least, DWORD most, const char* line) {
        g_pwHas = has, g_pwKey = key, g_pwLog.clear();
        N3PluginsWait w(api, "Me", limit);
        const ULONGLONG t0 = GetTickCount64();
        while (w.Pending()) { Sleep(5); if (GetTickCount64() - t0 > 300) g_pwKey = 1; }
        const DWORD ms = (DWORD)(GetTickCount64() - t0);
        for (int i = 0; i < 3; ++i) if (w.Pending()) { printf("FAIL pwait %s: pending again\n", name); ++bad; }
        const bool one = *line ? g_pwLog.find(line) == 0 && g_pwLog.find('\n') == g_pwLog.size() - 1 : g_pwLog.empty();
        if (ms < least || ms > most || !one) { printf("FAIL pwait %s: %lu ms, log '%s'\n", name, ms, g_pwLog.c_str()); ++bad; }
    };
    const std::string warn = std::to_string(N3_LOG_WARN) + " Me: the plugins in plugins\\ are not through", info = std::to_string(N3_LOG_INFO) + " Me: the rest of its start waited";
    run("no such key (an older loader)", false, 0, &a, 5000, 0, 100, "");
    run("through already", true, 1, &a, 5000, 0, 100, "");
    run("through after a while", true, 0, &a, 5000, 250, 2000, info.c_str());
    run("time limit", true, 0, &a, 100, 90, 290, warn.c_str());
    run("no Core", true, 0, nullptr, 5000, 0, 100, "");
    Nioh3CoreApi v3 = a;
    v3.version = 3;
    run("a Core without keys", true, 0, &v3, 5000, 0, 100, "");
    const struct { const wchar_t* text; DWORD ms; } delays[] = {{L"", 0}, {L"0", 0}, {L"-5", 0}, {L"x", 0}, {L"30x", 0}, {L"3000", 3000}, {L"60001", 60000}, {L"99999999999999", 60000}};
    for (const auto& d : delays) if (startgate::DelayFrom(d.text) != d.ms) { printf("FAIL pwait: a test delay of '%ls' is %lu ms\n", d.text, startgate::DelayFrom(d.text)); ++bad; }
    if (bad) return 1;
    puts("loader_smoke pwait OK");
    return 0;
}

// ---- "gate <stub_gate.dll> <case>" ---- this program is the game: it calls InitializeASI on its main thread, as the ASI loader does, and what
// it finds when that returns is what the real game would find (n3engine/src/startgate.h). One case per run.
// The box of a broken tool, in the cases "box": it stays open until the game's main began (5 s at most), and the loader's thread, which opens
// it on a thread of its own, is kept back for as long. So whatever the loader still has to do for the game after the box shows here.
static volatile long g_mainBegan, g_boxShut, g_boxSawMain, g_boxPluginsThrough;
static void BoxOpen() {
    if (g_boxes > 1) return;
    const ULONGLONG t0 = GetTickCount64();
    const auto get = (Nioh3Core_GetApi_t)GetProcAddress(GetModuleHandleW(L"Core.dll"), "Nioh3Core_GetApi");
    g_boxPluginsThrough = (long)get(4)->ctx_get("loader.plugins.through", 0);
    while (!g_mainBegan && GetTickCount64() - t0 < 5000) Sleep(5);
    g_boxSawMain = g_mainBegan;
    InterlockedExchange(&g_boxShut, 1);
}
static HANDLE WINAPI ThreadAndItsBox(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, LPDWORD id) {
    const long before = g_boxes;
    const HANDLE h = CreateThread(sa, stack, fn, arg, flags, id);
    for (int i = 0; i < 100 && g_boxes == before; ++i) Sleep(5);
    while (g_boxes != before && !g_boxShut) Sleep(5);
    return h;
}
static bool PatchImport(HMODULE m, const char* name, void* mine) {  // in the import table of m, a function of kernel32
    auto* const b = (unsigned char*)m;
    const auto* const nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    void* const real = (void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), name);
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(b + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress); d->Name; ++d)
        for (auto** at = (void**)(b + d->FirstThunk); *at; ++at) {
            DWORD old = 0;
            if (*at != real || !VirtualProtect(at, sizeof *at, PAGE_READWRITE, &old)) continue;
            *at = mine;
            return VirtualProtect(at, sizeof *at, old, &old) != 0;
        }
    return false;
}
// The gate cases have a mutex of their own: the real game may run on this PC, and its mutex would tell the loader that the game is there.
static std::string GateMutex() { return "Nioh3_Mutex_smoke_" + std::to_string(GetCurrentProcessId()); }
static HANDLE WINAPI OpenGateMutex(DWORD access, BOOL inherit, LPCSTR name) {
    return OpenMutexA(access, inherit, name && !strcmp(name, "Nioh3_Mutex") ? GateMutex().c_str() : name);
}
extern "C" __declspec(dllexport) volatile LONG g_laterPlace = 0;  // the game code that a "*Later*" mod patches and a "*Slow*" plugin looks at
static int RunGate(const std::wstring& root, const std::wstring& log, const std::wstring& stub, const std::string& what) {
    // mods: "+" = BeforeGame=1, "!" = a drop-in plugin, "X:Y" = X has Uses=Y, "?" = "+", but there only after the loader looked. least / most: ms until the game's main. ready: every "+" mod named
    // *Ready was ready by then. order: parts of log lines, each there once and in this order. saw: what the plugin found at g_laterPlace.
    struct Case { const char *name, *mods; DWORD limit, least, most; bool ready; const char *line, *never, *order = nullptr, *saw = nullptr, *delay = nullptr; };
    const Case cases[] = {
        {"slow", "GateASlow +GateReady", 10000, 3000, 9000, true, "ms for our mods; ready: GateReady", nullptr},
        {"never", "+GateNever +GateReady", 2000, 2000, 6000, true, "ms without GateNever (loaded, but has not said it is ready); ready: GateReady (time limit)", nullptr},
        {"loading", "GateASlow +GateReady", 1000, 1000, 2900, false, "ms without GateReady (not loaded yet) (time limit)", nullptr},
        {"off", "+GateOffReady GateASlow +GateReady", 10000, 3000, 9000, true, "ms for our mods; ready: GateReady", "did not start"},
        {"missing", "+GateGone GateASlow +GateReady", 10000, 3000, 9000, true, "ms for our mods; ready: GateReady", "did not start"},
        {"crash", "+GateCrash +GateRefuse GateASlow +GateReady", 10000, 3000, 9000, true, "did not start: GateCrash, GateRefuse", nullptr},
        {"tool", "+GateToolReady GateASlow", 10000, 200, 2900, false, "ms for our mods; ready: GateToolReady", nullptr},
        {"none", "GateASlow GateReady", 10000, 0, 2500, false, "no mod asks for time before the game", nullptr},
        // Until the early part went before the plugins, this case wanted the opposite: the game not held at all, because every mod waited for the
        // plugins, the plugins for the game's mutex and the mutex for the game's main. Now the mod is ready before the main, and the plugin still loads.
        {"plugins", "!APlug +GateReady", 10000, 200, 2900, true, "ms for our mods; ready: GateReady", nullptr, "GateReady loaded + init (7)|plugins: 1 found, init before our other modules|plugins: 1 of 1 loaded"},
        {"plugslow", "!APlug +GateSlowReady", 10000, 3000, 9000, true, "ms for our mods; ready: GateSlowReady", nullptr, "GateSlowReady loaded + init (7)|plugins: 1 found|plugins: 1 of 1 loaded"},
        {"plugrefuse", "!ARefuse +GateSlowReady", 10000, 3000, 9000, true, "ms for our mods; ready: GateSlowReady", nullptr, "GateSlowReady loaded + init (7)|plugins: 1 found|plugins: 0 of 1 loaded|CamKi loaded"},
        {"plugcrash", "!ACrash +GateSlowReady", 10000, 3000, 9000, true, "ms for our mods; ready: GateSlowReady", nullptr, "GateSlowReady loaded + init (7)|plugins: 1 found|plugins: 0 of 1 loaded|CamKi loaded"},
        {"order", "!APlug GateToolA GateToolB:GateToolA GateToolC GateAFirst:GateToolC +GateBReady:GateToolB +GateCReady GateZLast", 10000, 200, 2900, true, "ready: GateBReady, GateCReady", nullptr,
         "tool GateToolA loaded|tool GateToolB loaded|GateBReady loaded|GateCReady loaded|plugins: 1 found|plugins: 1 of 1 loaded|tool GateToolC loaded|GateAFirst loaded|GateZLast loaded|Loader: done:"},
        // the switch goes off while a mod before it starts: the main has counted on it, the loader runs it only to put things back (LoadWhenOff=1)
        {"flip", "+GateASlowReady +GateFlip", 10000, 3000, 6000, true, "did not start: GateFlip", "has not said it is ready", "only to put back what it changed"},
        // what a mod patches later waits for the plugins, however they end; without one on, or with their own loader there, it waits for nothing
        {"later", "!ASlow +GateLaterReady", 10000, 200, 2900, true, "ms for our mods", nullptr, "GateLaterReady loaded|plugins: 1 found|plugins: 1 of 1 loaded|the rest of its start waited", "stock"},
        {"laternone", "+GateLaterReady", 10000, 200, 2900, true, "ms for our mods", "the rest of its start waited"},
        {"lateroff", "!AOff +GateLaterReady", 10000, 200, 2900, true, "ms for our mods", "the rest of its start waited", "AOff.dll off"},
        {"laterhost", "!ASlow +GateLaterReady", 10000, 200, 2900, true, "ms for our mods", "the rest of its start waited", "dinput8.dll is NIOH3-Plugin-Loader"},
        {"laterrefuse", "!ASlowRefuse +GateLaterReady", 10000, 200, 2900, true, "ms for our mods", nullptr, "plugins: 0 of 1 loaded|the rest of its start waited", "stock"},
        {"latercrash", "!ASlowCrash +GateLaterReady", 10000, 200, 2900, true, "ms for our mods", nullptr, "plugins: 0 of 1 loaded|the rest of its start waited", "stock"},
        {"latermutex", "!ASlow +GateLaterReady", 10000, 200, 2900, true, "ms for our mods", nullptr, "game mutex not seen|the rest of its start waited"},
        {"laterlimit", "!ASlow +GateLaterReady", 10000, 200, 2900, true, "ms for our mods", "the rest of its start waited", "going on without waiting for them|plugins: 1 of 1 loaded", "changed"},
        // NIOH3_TEST_GATE_DELAY_MS: a slow start made on purpose; with the time limit at 1 ms besides, what the game did before it waited for us
        {"delay", "GateAFirst +GateReady", 10000, 3000, 6000, true, "ms for our mods; ready: GateReady", nullptr, "a test delay of 3000 ms is active (NIOH3_TEST_GATE_DELAY_MS), before GateReady|GateAFirst loaded|GateReady loaded", nullptr, "3000"},
        {"delayplug", "!APlug GateToolA GateAFirst +GateReady:GateToolA", 10000, 3000, 6000, true, "ms for our mods; ready: GateReady", nullptr,
         "a test delay of 3000 ms is active|tool GateToolA loaded|GateReady loaded|plugins: 1 found|plugins: 1 of 1 loaded|GateAFirst loaded", nullptr, "3000"},
        {"delaylimit", "+GateReady", 1000, 1000, 2500, false, "ms without GateReady (not loaded yet) (time limit)", nullptr, "a test delay of 3000 ms is active|GateReady loaded", nullptr, "3000"},
        {"delaynowait", "+GateReady", 1, 0, 500, false, "ms without GateReady (not loaded yet) (time limit)", nullptr, "a test delay of 3000 ms is active|GateReady loaded", nullptr, "3000"},
        {"delaynone", "GateReady", 10000, 0, 1500, false, "no mod asks for time before the game", nullptr, "a test delay of 2000 ms is active", nullptr, "2000"},
        {"delayjunk", "+GateReady", 10000, 200, 2500, true, "ms for our mods; ready: GateReady", nullptr, nullptr, nullptr, "3000x"},
        // the Menu tool is gone, so the loader opens a message box: by then nothing of the game may still wait for the loader, the main or a plugin.
        // The main counts on GateLate, which the loader does not know: only the word that no more mods come lets it go.
        {"box", "GateToolGone GateASlow ?GateLate", 10000, 500, 4000, false, "ms for our mods; did not start: GateLate", nullptr, "tool GateToolGone cannot run: the player is told|GateASlow loaded"},
        {"boxplug", "!ASlow GateToolGone +GateReady:GateToolGone GateZLast", 10000, 200, 4500, true, "ms for our mods; ready: GateReady", nullptr,
         "tool GateToolGone cannot run: the player is told|GateReady loaded|plugins: 1 of 1 loaded|GateZLast loaded"},
        {"lock", "+GateReady", 10000, 0, 5000, false, "under the loader lock", nullptr},
        {"nocall", "+GateReady", 10000, 0, 0, false, "did not call InitializeASI, so the game did not wait", nullptr},
    };
    const Case* c = nullptr;
    for (const Case& x : cases) if (what == x.name) c = &x;
    if (!c) { printf("FAIL gate: no case %s\n", what.c_str()); return 1; }
    const std::wstring ini = root + L"\\Nioh3Engine.ini";
    std::vector<std::wstring> dirs;
    std::vector<std::string> readies;
    HMODULE asi = nullptr;
    if (what.rfind("box", 0) == 0 && !PatchBox()) { puts("FAIL gate: MessageBoxW not patched"); return 1; }  // no box may ever be on the screen
    bool ok = true;
    int order = 0;
    for (const char* p = c->mods; *p;) {
        const char* e = strchr(p, ' ');
        std::string n(p, e ? (size_t)(e - p) : strlen(p));
        p += n.size() + (e ? 1 : 0);
        const bool late = n[0] == '?', wait = late || n[0] == '+';
        if (late) {
            asi = LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str());
            Sleep(1500);  // GateASlow takes 3 s: the loader has its list
        }
        if (n[0] == '!') {
            MakeDirs(root + L"\\plugins\\");
            const std::wstring plug = stub.substr(0, stub.find_last_of(L"\\/") + 1) + L"stub_plugin.dll";
            ok = ok && CopyFileW(plug.c_str(), (root + L"\\plugins\\" + Wide(n.substr(1)) + L".dll").c_str(), FALSE);
            if (n.find("Off") != std::string::npos) WritePrivateProfileStringW(L"Plugins", Wide(n.substr(1)).c_str(), L"0", ini.c_str());
            if (what == "laterhost") ok = ok && CopyFileW(plug.c_str(), (root + L"\\dinput8.dll").c_str(), FALSE) && LoadLibraryW((root + L"\\dinput8.dll").c_str());
            continue;
        }
        if (wait) n.erase(0, 1);
        std::string keys = wait ? "BeforeGame=1\n" : "";
        if (const size_t at = n.find(':'); at != std::string::npos) keys += "Uses=" + n.substr(at + 1) + "\n", n.erase(at);
        if (n == "GateToolGone") keys += "Tell=The thing is gone.\n";
        if (n == "GateFlip") keys += "LoadWhenOff=1\n";
        if (wait && c->ready && n.find("Ready") != std::string::npos && n.find("Off") == std::string::npos) readies.push_back("loader.ready." + n);
        const bool tool = n.find("Tool") != std::string::npos;
        const std::wstring dir = root + (tool ? L"\\Mods\\Tools\\" : L"\\Mods\\") + Wide(n) + L"\\";
        MakeDirs(dir);
        dirs.push_back(dir);
        ok = ok && PutFile(dir + L"manifest.ini", "[Mod]\nName=" + n + "\nDll=" + n + ".dll\n" + (tool ? "Tool=1\n" : "Order=" + std::to_string(++order) + "\n") + keys);
        if (n != "GateGone" && n != "GateToolGone") ok = ok && CopyFileW(stub.c_str(), (dir + Wide(n) + L".dll").c_str(), FALSE);
        if (n.find("Off") != std::string::npos) WritePrivateProfileStringW(L"Mods", Wide(n).c_str(), L"0", ini.c_str());
    }
    SetEnvironmentVariableA("NIOH3_TEST_GATE_LIMIT_MS", std::to_string(c->limit).c_str());
    if (what.rfind("box", 0) == 0) g_boxOpen = &BoxOpen;
    if (ok && !asi) asi = LoadLibraryW((root + L"\\Nioh3Engine.asi").c_str());
    if (g_boxOpen && (!asi || !PatchImport(asi, "CreateThread", (void*)&ThreadAndItsBox))) { puts("FAIL gate: CreateThread not patched"); return 1; }
    const auto init = asi ? (void (*)())GetProcAddress(asi, "InitializeASI") : nullptr;
    if (!init) { puts("FAIL gate staging"); return 1; }
    if (!PatchImport(asi, "OpenMutexA", (void*)&OpenGateMutex)) { puts("FAIL gate: OpenMutexA not patched"); return 1; }
    using LockFn = LONG(NTAPI*)(ULONG, ULONG*, ULONG_PTR*);
    using UnlockFn = LONG(NTAPI*)(ULONG, ULONG_PTR);
    ULONG_PTR cookie = 0;
    if (what == "lock") ((LockFn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrLockLoaderLock"))(0, nullptr, &cookie);
    if (c->delay) SetEnvironmentVariableA("NIOH3_TEST_GATE_DELAY_MS", c->delay);
    if (what == "latermutex") SetEnvironmentVariableA("NIOH3_TEST_MUTEX_LIMIT_MS", "2000");
    if (what == "laterlimit") SetEnvironmentVariableA("NIOH3_TEST_LATER_LIMIT_MS", "1000");
    std::thread flip;
    if (what == "flip") flip = std::thread([&] { Sleep(1500); WritePrivateProfileStringW(L"Mods", L"GateFlip", L"0", ini.c_str()); });
    const ULONGLONG t0 = GetTickCount64();
    if (what != "nocall") init();
    const DWORD ms = (DWORD)(GetTickCount64() - t0);
    InterlockedExchange(&g_mainBegan, 1);
    // ---- the game's main starts here
    const HMODULE core = what == "lock" ? nullptr : GetModuleHandleW(L"Core.dll");
    const auto get = core ? (Nioh3Core_GetApi_t)GetProcAddress(core, "Nioh3Core_GetApi") : nullptr;
    const Nioh3CoreApi* a = get ? get(4) : nullptr;
    bool ready = a != nullptr;
    for (const auto& k : readies) ready = ready && a->ctx_get(k.c_str(), 0) == 1;
    if (what == "lock") ((UnlockFn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrUnlockLoaderLock"))(0, cookie);
    HANDLE gm = what == "latermutex" ? nullptr : CreateMutexA(nullptr, TRUE, GateMutex().c_str());
    std::string s;
    if (what == "delaynone" || what == "delaynowait") {  // nobody waits, so the slow start shows only here
        Sleep(1000);
        if (ReadAll(log.c_str()).find(" loaded + init") != std::string::npos) { puts("FAIL gate: the loader did not sleep"); return 1; }
    }
    for (int i = 0; i < 1200 && s.find("Loader: done:") == std::string::npos; ++i) { Sleep(50); s = ReadAll(log.c_str()); }
    int bad = 0;
    if (strstr(c->mods, "Later")) {
        for (int i = 0; i < 100 && !g_laterPlace; ++i) Sleep(20);
        if (!g_laterPlace) { printf("FAIL gate %s: the later patch never came\n", c->name); ++bad; }
        Sleep(50);
        s = ReadAll(log.c_str());
        const std::string saw = c->saw ? ReadAll((root + L"\\plugins\\" + Wide(std::string(c->mods + 1, strchr(c->mods, ' '))) + L".dll-saw.txt").c_str()) : "";
        if (c->saw && saw != c->saw) { printf("FAIL gate %s: the plugin saw '%s', not '%s'\n", c->name, saw.c_str(), c->saw); ++bad; }
    }
    auto count = [&](const char* w) { int n = 0; for (size_t k = 0; (k = s.find(w, k)) != std::string::npos; k += strlen(w)) ++n; return n; };
    if (ms < c->least || ms > c->most) { printf("FAIL gate %s: the game's main began after %lu ms, not %lu .. %lu\n", c->name, ms, c->least, c->most); ++bad; }
    if (c->ready && !ready) { printf("FAIL gate %s: the game's main began before its mods were ready\n", c->name); ++bad; }
    if (count("] Loader: start: ") != 1) { printf("FAIL gate %s: %d start lines, not one\n", c->name, count("] Loader: start: ")); ++bad; }
    if (!strstr(s.c_str(), c->line)) { printf("FAIL gate %s: missing '%s'\n", c->name, c->line); ++bad; }
    if (c->never && strstr(s.c_str(), c->never)) { printf("FAIL gate %s: '%s'\n", c->name, c->never); ++bad; }
    size_t at = 0;
    for (const char* p = c->order; p && *p;) {
        const char* e = strchr(p, '|');
        const std::string part = e ? std::string(p, e) : p;
        p = e ? e + 1 : p + strlen(p);
        const size_t here = s.find(part);
        if (count(part.c_str()) != 1 || here < at) { printf("FAIL gate %s: '%s' is there %d times, or too early\n", c->name, part.c_str(), count(part.c_str())); ++bad; }
        if (here != std::string::npos) at = here;
    }
    if (flip.joinable()) flip.join();
    if (g_boxOpen && (g_boxes != 1 || !g_boxSawMain || g_boxPluginsThrough != 1)) {
        printf("FAIL gate %s: %ld boxes; the game's main began while it was open: %ld; plugins through: %ld\n", c->name, g_boxes, g_boxSawMain, g_boxPluginsThrough);
        ++bad;
    }
    const bool slow = c->delay && what != "delayjunk";
    if (count("test delay") != (slow ? 1 : 0)) { printf("FAIL gate %s: a line about a test delay is there %d times\n", c->name, count("test delay")); ++bad; }
    if (!count("Loader: done:") || !count("CamKi loaded + init (7)")) { printf("FAIL gate %s: the other mods did not load\n", c->name); ++bad; }
    if (bad) printf("--- log ---\n%s", s.c_str());
    else printf("loader_smoke gate %s OK (main after %lu ms)\n", c->name, ms);
    if (gm) CloseHandle(gm);
    return bad != 0;
}
