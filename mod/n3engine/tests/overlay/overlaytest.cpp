// overlaytest.cpp - proves mod/n3engine/src/overlay.h with the real ASI loader, the real Nioh3Engine.asi + Core.dll and a stand-in
// game (standin.cpp). Runs on Windows and under Proton / Wine; console only, no internet, no game needed.
//   overlaytest.exe [--dialogs]     one PASS / FAIL line per case, also in results.txt. Exit code = number of failures.
// Beside it: standin.exe, otherloader.dll, stub_mod.dll, stub_gate.dll, Nioh3Engine.asi, Core.dll, ual10.dll (the loader we ship), and optionally
// more loaders as ual_*.dll for comparison (their results are INFO lines). Everything is made in .\work and removed at the end.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdio.h>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "../../../shared/overlay_list_calc.h"
namespace fs = std::filesystem;

static fs::path g_here, g_work, g_loader;
static FILE* g_out;
static int g_pass, g_fail;
static bool g_info;  // comparing another loader: nothing it does is a failure of ours
static std::string g_tag;
static void Say(const char* kind, const std::string& what) {
    for (FILE* f : {stdout, g_out}) if (f) { fprintf(f, "%s %s%s\n", kind, g_tag.c_str(), what.c_str()); fflush(f); }
}
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    if (g_info) { Say("INFO", what + (ok ? ": works" : ": DOES NOT WORK" + (detail.empty() ? "" : " (" + detail.substr(0, 160) + "...)"))); return; }
    ++(ok ? g_pass : g_fail);
    Say(ok ? "PASS" : "FAIL", what + (ok || detail.empty() ? "" : "\n     " + detail));
}
static std::string Read(const fs::path& p) {
    std::string s;
    FILE* f = _wfsopen(p.c_str(), L"rb", 0x40);
    if (!f) return s;
    fseek(f, 0, SEEK_END);
    s.resize((size_t)ftell(f));
    fseek(f, 0, SEEK_SET);
    s.resize(fread(&s[0], 1, s.size(), f));
    fclose(f);
    return s;
}
static void Put(const fs::path& p, const std::string& t) {
    fs::create_directories(p.parent_path());
    FILE* f = _wfopen(p.c_str(), L"wb");
    if (!f) { Say("FAIL", "cannot write " + p.u8string()); ++g_fail; return; }
    fwrite(t.data(), 1, t.size(), f);
    fclose(f);
}
static std::string Bytes(size_t n, unsigned seed) {
    std::string s(n, 0);
    unsigned long long x = seed * 0x9E3779B97F4A7C15ull + 1;
    for (size_t i = 0; i < n; i += 8) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; memcpy(&s[i], &x, (std::min)((size_t)8, n - i)); }
    return s;
}
static std::string Crc(const std::string& s) { char b[16]; sprintf(b, "%08x", n3ovl::Crc32(0, s.data(), s.size())); return b; }

static const char* const kNew = "package\\0x00fedcba.fdata";
static const char* const kBig = "package\\0x0badf00d.fdata";
static const char* const kLayer = "archive\\lfm_order_31.bin";

struct Entry { std::string rel, data; };
struct Game {
    fs::path root, eng, mods;
    bool tidy;
    std::map<std::string, std::string> real;  // the game's own files
    Game(const std::string& name, bool tidyLayout = true, fs::path modsAt = {}) : tidy(tidyLayout) {
        root = g_work / fs::u8path(name) / fs::u8path("Spiele \xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC") / "Nioh3";
        eng = tidy ? root / "Nioh3Engine" : root;
        mods = modsAt.empty() ? eng / "Mods" : modsAt;
        real = {{"package\\root.rdb", Bytes(2400013, 1)}, {"package\\root.rdx", Bytes(1264, 2)}, {"package\\0x00000001.fdata", Bytes(5000, 3)},
                {"archive\\archive_00.bin", Bytes(70001, 4)}, {"archive\\lfm_order_00.bin", Bytes(900, 5)}, {"archive\\load_inf_00.bin", Bytes(800, 6)}};
        for (auto& f : real) Put(root / f.first, f.second);
        fs::copy_file(g_here / "standin.exe", root / "standin.exe");
        fs::copy_file(g_loader, root / "dinput8.dll");
        fs::copy_file(g_here / "Nioh3Engine.asi", root / "Nioh3Engine.asi");
        fs::create_directories(eng / "Common");
        fs::copy_file(g_here / "Core.dll", eng / "Common" / "Core.dll");
        std::string ini = "[Mods]\r\n";
        if (!modsAt.empty()) {
            ini += "[Paths]\r\nModsFolder=";
            for (char c : modsAt.u8string()) { char b[8]; if ((unsigned char)c < 0x80 && c != '%') ini += c; else { sprintf(b, "%%%02X", (unsigned char)c); ini += b; } }
            ini += "\r\n";
        }
        Put(eng / "Nioh3Engine.ini", ini);
        Mod("Plain", 10, false);
    }
    void Mod(const std::string& name, int order, bool overlay) {
        Put(mods / name / "manifest.ini", "[Mod]\nName=" + name + "\nVersion=1\nDll=" + name + ".dll\nOrder=" + std::to_string(order) + (overlay ? "\nOverlay=1\n" : "\n"));
        fs::copy_file(g_here / "stub_mod.dll", mods / name / (name + ".dll"), fs::copy_options::overwrite_existing);
    }
    std::string BaseLine(const std::string& rel) {
        HANDLE f = CreateFileW((root / rel).c_str(), GENERIC_READ, 7, nullptr, OPEN_EXISTING, 0, nullptr);
        FILETIME t{};
        GetFileTime(f, nullptr, nullptr, &t);
        CloseHandle(f);
        const std::string d = Read(root / rel);
        return "base\t" + rel + "\t" + std::to_string(d.size()) + "\t" + std::to_string(((unsigned long long)t.dwHighDateTime << 32) | t.dwLowDateTime) + "\t" + Crc(d) + "\n";
    }
    void Overlay(const std::string& mod, const std::vector<std::pair<std::string, std::vector<Entry>>>& groups) {
        std::string l = "N3OVERLAY\t1\n";
        for (auto& g : groups) {
            l += "group\t" + g.first + "\n" + BaseLine("package\\root.rdb") + BaseLine("package\\root.rdx");
            if (g.first == "masks") l += "count\tarchive\\*.bin\t3\n";
            for (auto& e : g.second) { Put(mods / mod / "overlay" / e.rel, e.data); l += "file\t" + e.rel + "\t" + std::to_string(e.data.size()) + "\n"; }
        }
        Put(mods / mod / "overlay" / "overlay.txt", l + "end\n");
    }
    std::string Log() { return Read(eng / "Nioh3Engine.log"); }
    bool RealUntouched(std::string& why) {
        for (auto& f : real) if (Read(root / f.first) != f.second) { why = f.first + " was changed"; return false; }
        for (const char* d : {"package", "archive"})
            for (auto& e : fs::directory_iterator(root / d))
                if (!real.count(std::string(d) + "\\" + e.path().filename().string())) { why = e.path().filename().string() + " appeared"; return false; }
        return true;
    }
};

static bool RunExe(const fs::path& dir, std::wstring args, std::string& out, DWORD ms, bool hidden = false) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE r = nullptr, w = nullptr;
    CreatePipe(&r, &w, &sa, 1 << 20);
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = w;
    wchar_t desk[] = L"n3ovltest";
    HDESK d = hidden ? CreateDesktopW(desk, nullptr, nullptr, 0, GENERIC_ALL, nullptr) : nullptr;  // a dialog there is seen by nobody
    if (d) si.lpDesktop = desk;
    PROCESS_INFORMATION pi{};
    std::wstring exe = (dir / "standin.exe").wstring(), cmd = L"\"" + exe + L"\" " + args;
    const BOOL ok = CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi);
    CloseHandle(w);
    bool ended = false;
    if (ok) {
        ended = WaitForSingleObject(pi.hProcess, ms) == WAIT_OBJECT_0;
        if (!ended) { TerminateProcess(pi.hProcess, 99); WaitForSingleObject(pi.hProcess, 5000); }
        char b[4096];
        for (DWORD n = 0; ReadFile(r, b, sizeof b, &n, nullptr) && n;) out.append(b, n);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    CloseHandle(r);
    if (d) CloseDesktop(d);
    return ok && ended && out.find("end") != std::string::npos;
}
using Seen = std::map<std::string, std::vector<std::string>>;
static double g_mainMs;
static const wchar_t* g_wait = L"1500";
static bool RunGame(Game& g, const std::vector<std::string>& files, Seen& seen, bool log = true) {
    fs::remove(g.eng / "Nioh3Engine.log");
    SetEnvironmentVariableW(L"OVL_WAIT_LOG", log ? g_wait : nullptr);
    std::wstring a;
    for (auto& f : files) a += std::wstring(f.begin(), f.end()) + L" ";
    std::string out;
    const bool ok = RunExe(g.root, a, out, 120000);
    seen.clear();
    for (size_t p = 0; p < out.size();) {
        size_t e = out.find('\n', p);
        if (e == std::string::npos) e = out.size();
        std::string ln = out.substr(p, e - p);
        p = e + 1;
        while (!ln.empty() && ln.back() == '\r') ln.pop_back();
        std::vector<std::string> v;
        for (size_t q = 0;;) { const size_t t = ln.find('|', q); v.push_back(ln.substr(q, t == std::string::npos ? t : t - q)); if (t == std::string::npos) break; q = t + 1; }
        if (v[0] == "main") g_mainMs = atof(v[1].c_str());
        if (v.size() == 12) seen[v[0]] = v;
    }
    return ok && seen.size() == files.size();
}
// Every way of looking at the file must agree. data = nullptr: it must not be there at all.
static bool Is(const Seen& s, const std::string& rel, const std::string* data, std::string& why) {
    static const char* const kWay[] = {"", "FindFirstFile size", "GetFileAttributes", "GetFileSizeEx", "ReadFile", "ReadFileEx overlapped", "ReadFile overlapped", "unbuffered", "mapping", "GetFileAttributesEx size", "folder listing"};
    auto it = s.find(rel);
    if (it == s.end()) { why = "the stand-in did not finish"; return false; }
    const std::string n = data ? std::to_string(data->size()) : "-", c = data ? Crc(*data) : "-";
    const std::string want[] = {"", n, data ? "there" : "-", n, c, c, c, c, c, n, data ? "1" : "0"};
    for (int i = 1; i < 11; ++i)
        if (it->second[(size_t)i] != want[i]) { why += rel + ": " + kWay[i] + " gives " + it->second[(size_t)i] + ", expected " + want[i] + "; "; }
    return why.empty();
}
static bool Has(const std::string& s, const std::string& w, std::string& why) {
    if (s.find(w) != std::string::npos) return true;
    why += "log lacks '" + w + "'; ";
    if (why.size() < 500) for (size_t p = 0, e; (p = s.find("verlay", p)) != std::string::npos; p = e) { e = s.find('\n', p); if (e == std::string::npos) e = s.size(); why += "[" + s.substr(p, e - p) + "] "; }
    return false;
}
static const std::string kRdb = Bytes(2400500, 11), kRdx = Bytes(1312, 12), kFd = Bytes(777777, 13), kLfm = Bytes(4321, 14), kRdbB = Bytes(2400600, 21);
static std::vector<Entry> Pack() { return {{"package\\root.rdb", kRdb}, {"package\\root.rdx", kRdx}, {kNew, kFd}}; }
static const std::vector<std::string> kAll = {"package\\root.rdb", "package\\root.rdx", kNew, "package\\0x00000001.fdata", kLayer, "archive\\archive_00.bin"};

static bool AllOriginal(Game& g, const Seen& s, std::string& why) {
    for (auto& f : g.real) if (s.count(f.first)) Is(s, f.first, &f.second, why);
    Is(s, kNew, nullptr, why);
    Is(s, kLayer, nullptr, why);
    return why.empty();
}
static bool Active(Game& g, const Seen& s, std::string& why) {
    Is(s, "package\\root.rdb", &kRdb, why); Is(s, "package\\root.rdx", &kRdx, why); Is(s, kNew, &kFd, why);
    Is(s, "package\\0x00000001.fdata", &g.real["package\\0x00000001.fdata"], why);
    Is(s, kLayer, &kLfm, why);
    Is(s, "archive\\archive_00.bin", &g.real["archive\\archive_00.bin"], why);
    return why.empty();
}
static void Full(Game& g, const char* mod = "Skins") { g.Mod(mod, 100, true); g.Overlay(mod, {{"package", Pack()}, {"masks", {{kLayer, kLfm}}}}); }
static void Case(const std::string& name, const std::function<void(const std::string&)>& f) {
    try { f(name); } catch (const std::exception& e) { Check(false, name, std::string("test error: ") + e.what()); }
}
static fs::path OtherDrive() {  // a writable folder on another drive than ours (under Proton: C: of the prefix, or Z:)
    const std::wstring mine = g_here.root_name().wstring();
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    std::vector<fs::path> c = {t};
    for (wchar_t d = L'D'; d <= L'Z'; ++d) c.push_back(std::wstring(1, d) + L":\\");
    c.push_back(L"Z:\\tmp");
    for (auto& p : c) {
        if (_wcsicmp(p.root_name().c_str(), mine.c_str()) == 0) continue;
        const UINT k = GetDriveTypeW((p.root_name().wstring() + L"\\").c_str());
        if (k != DRIVE_FIXED && k != DRIVE_REMOTE && k != DRIVE_REMOVABLE) continue;
        const fs::path q = p / ("n3ovltest" + std::to_string(GetCurrentProcessId()));
        std::error_code ec;
        if (fs::create_directory(q, ec)) return q;
    }
    return {};
}

static void Suite() {
    Case("no overlay: the original files are seen in every way", [](const std::string& n) {
        Game g("none"); Seen s; std::string why;
        Check(RunGame(g, kAll, s) && AllOriginal(g, s, why), n, why);
    });
    Case("overlay: replaced index, a data file and a layer file that exist only in the overlay", [](const std::string& n) {
        Game g("basic"); Full(g); Seen s; std::string why;
        const bool ran = RunGame(g, kAll, s);
        Check(ran && Active(g, s, why) && Has(g.Log(), "overlay of Skins active: package, 3 files", why) && Has(g.Log(), "active: masks, 1 files", why), n, why);
        why.clear();
        Check(g.RealUntouched(why), "  the game's own folders were not written", why);
        why.clear();
        Check(Has(g.Log(), "Plain loaded + init (7)", why) && Has(g.Log(), "Loader: done:", why), "  the other mods load as usual", why);
    });
    if (g_info) return;
    Case("a 200 MB data file: overlapped, unbuffered, mapped reads all match", [](const std::string& n) {
        Game g("big"); const std::string big = Bytes(200u * 1024 * 1024 + 12345, 31); g.Mod("Skins", 100, true); g.Overlay("Skins", {{"package", {{kBig, big}}}});
        Seen s; std::string why; const bool ran = RunGame(g, {kBig}, s);
        Check(ran && Is(s, kBig, &big, why), n, why);
    });
    Case("classic layout (everything in the game folder)", [](const std::string& n) {
        Game g("classic", false); Full(g); Seen s; std::string why;
        const bool ran = RunGame(g, kAll, s);
        Check(ran && Active(g, s, why) && Has(g.Log(), "layout: classic", why), n, why);
    });
    Case("Mods folder on another drive", [](const std::string& n) {
        const fs::path other = OtherDrive();
        if (other.empty()) { Say("SKIP", n + ": no second writable drive"); return; }
        { Game g("drive", true, other / fs::u8path("M\xC3\xB6" "ds")); Full(g); Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
          Check(ran && Active(g, s, why), n + " (" + other.root_name().string() + ")", why); }
        std::error_code ec; fs::remove_all(other, ec);
    });
    Case("two mods replace the same file: the later one wins, the rest of both is served", [](const std::string& n) {
        Game g("two"); Full(g); g.Mod("Later", 200, true); g.Overlay("Later", {{"one", {{"package\\root.rdb", kRdbB}}}});
        Seen s; std::string why; bool ran = RunGame(g, kAll, s);
        Is(s, "package\\root.rdb", &kRdbB, why); Is(s, kNew, &kFd, why);
        Check(ran && why.empty(), n, why);
        fs::remove_all(g.mods / "Later"); why.clear();
        ran = RunGame(g, kAll, s);
        Check(ran && Active(g, s, why), "  that mod removed: the first one's file is back", why);
    });
    Case("the mod switched off in [Mods]: original files, nothing served", [](const std::string& n) {
        Game g("off"); Full(g); Put(g.eng / "Nioh3Engine.ini", "[Mods]\r\nSkins=0\r\n");
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Check(ran && AllOriginal(g, s, why) && g.Log().find("overlay of") == std::string::npos, n, why);
    });
    Case("the game was updated (index changed): the stale overlay is not served, the log says why", [](const std::string& n) {
        Game g("stale"); Full(g); g.real["package\\root.rdb"] = Bytes(2400013, 99); Put(g.root / "package" / "root.rdb", g.real["package\\root.rdb"]);
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Check(ran && AllOriginal(g, s, why) && Has(g.Log(), "off: package: the game's package\\root.rdb changed. Open Mod Forge once", why), n, why);
        why.clear();
        Check(Has(Read(g.mods / "Skins" / "overlay" / "overlay-status.txt"), "off\tpackage\tstale", why), "  and the status file for Mod Forge too", why);
    });
    Case("switched on, but nothing was built yet (new install): original files, the log says what to do", [](const std::string& n) {
        Game g("unbuilt"); Full(g); fs::remove_all(g.mods / "Skins" / "overlay");
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Check(ran && AllOriginal(g, s, why) && Has(g.Log(), "overlay of Skins: none, the game uses its own files", why) && !fs::exists(g.mods / "Skins" / "overlay"), n, why);
    });
    Case("same content with a new file time (Steam verify, a copied game): still served", [](const std::string& n) {
        Game g("touched"); Full(g); Put(g.root / "package" / "root.rdb", g.real["package\\root.rdb"]); Sleep(20); Put(g.root / "package" / "root.rdx", g.real["package\\root.rdx"]);
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Check(ran && Active(g, s, why), n, why);
    });
    Case("a new layer file from a game update: only that group stops", [](const std::string& n) {
        Game g("layer"); Full(g); g.real["archive\\archive_01.bin"] = "new"; Put(g.root / "archive" / "archive_01.bin", "new");
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Is(s, "package\\root.rdb", &kRdb, why); Is(s, kNew, &kFd, why); Is(s, kLayer, nullptr, why);
        Check(ran && why.empty() && Has(g.Log(), "off: masks: the game now has 4 files archive\\*.bin, not 3", why), n, why);
    });
    Case("a file of the overlay is missing or cut short: the whole group stays off", [](const std::string& n) {
        Game g("half"); Full(g); Put(g.mods / "Skins" / "overlay" / kNew, "short");
        Seen s; std::string why; bool ran = RunGame(g, {"package\\root.rdb", kNew}, s);
        Is(s, "package\\root.rdb", &g.real["package\\root.rdb"], why); Is(s, kNew, nullptr, why);
        fs::remove(g.mods / "Skins" / "overlay" / kNew);
        ran = RunGame(g, {"package\\root.rdb", kNew}, s) && ran;
        Is(s, "package\\root.rdb", &g.real["package\\root.rdb"], why); Is(s, kNew, nullptr, why);
        Check(ran && why.empty() && Has(g.Log(), "is missing", why), n, why);
    });
    Case("a cut-short list is not used", [](const std::string& n) {
        Game g("cut"); Full(g); std::string l = Read(g.mods / "Skins" / "overlay" / "overlay.txt"); Put(g.mods / "Skins" / "overlay" / "overlay.txt", l.substr(0, l.size() - 5));
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Check(ran && AllOriginal(g, s, why) && Has(g.Log(), "overlay.txt cannot be used", why), n, why);
    });
    Case("another mod's 'update' folder: its other files keep working, ours win where both have one, its files are not touched", [](const std::string& n) {
        Game g("update"); Full(g); const std::string theirs = Bytes(3333, 41), idx = Bytes(2400099, 42);
        Put(g.root / "update" / "package" / "0x00000001.fdata", theirs); Put(g.root / "update" / "package" / "root.rdb", idx);
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Is(s, "package\\root.rdb", &kRdb, why); Is(s, kNew, &kFd, why); Is(s, "package\\0x00000001.fdata", &theirs, why);
        Check(ran && why.empty() && Has(g.Log(), "was already replaced by", why) && Read(g.root / "update" / "package" / "root.rdb") == idx, n, why);
    });
    Case("the game's own main waits for a mod with BeforeGame=1, also when a slow mod loads before it", [](const std::string& n) {
        Game g("gate"); Full(g);
        for (const char* m : {"GateASlow", "GateReady"}) { g.Mod(m, m[4] == 'A' ? 20 : 21, false); fs::copy_file(g_here / "stub_gate.dll", g.mods / m / (std::string(m) + ".dll"), fs::copy_options::overwrite_existing); }
        Put(g.mods / "GateReady" / "manifest.ini", Read(g.mods / "GateReady" / "manifest.ini") + "BeforeGame=1\n");
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        if (g_mainMs < 3300) why += "the game's main began " + std::to_string((int)g_mainMs) + " ms after the process; ";
        Check(ran && Active(g, s, why) && Has(g.Log(), "ms for our mods; ready: GateReady", why), n, why);
    });
    Case("a dinput8.dll of another mod without the functions: original files, clear log line, the other mods run", [](const std::string& n) {
        Game g("other"); Full(g); Put(g.mods / "Skins" / "overlay" / "overlay-status.txt", "active\tpackage\t2\tan earlier start\n"); fs::copy_file(g_here / "otherloader.dll", g.root / "dinput8.dll", fs::copy_options::overwrite_existing);
        Seen s; std::string why; g_wait = L"4000"; const bool ran = RunGame(g, kAll, s); g_wait = L"1500";
        Check(ran && AllOriginal(g, s, why) && Has(g.Log(), "overlay of Skins off: the ASI loader in use did not call InitializeASI", why) && Has(g.Log(), "Plain loaded + init (7)", why), n, why);
        why.clear();
        const std::string st = Read(g.mods / "Skins" / "overlay" / "overlay-status.txt");
        Check(Has(st, "off\t*\tloader\t", why) && st.find("active") == std::string::npos, "  and the status file no longer says active from an earlier start", why);
    });
    Case("no dinput8.dll at all: original files", [](const std::string& n) {
        Game g("noloader"); Full(g); fs::remove(g.root / "dinput8.dll");
        Seen s; std::string why; Check(RunGame(g, kAll, s) && AllOriginal(g, s, why), n, why);
    });
    Case("deleting dinput8.dll, Nioh3Engine.asi and Nioh3Engine\\ gives back the clean original game", [](const std::string& n) {
        Game g("clean"); Full(g); Seen s; std::string why; bool ran = RunGame(g, kAll, s) && Active(g, s, why);
        fs::remove(g.root / "dinput8.dll"); fs::remove(g.root / "Nioh3Engine.asi"); fs::remove_all(g.root / "Nioh3Engine");
        size_t files = 0;
        for (auto& e : fs::recursive_directory_iterator(g.root)) if (e.is_regular_file()) { ++files; const std::string rel = fs::relative(e.path(), g.root).string();
            if (rel != "standin.exe" && (!g.real.count(rel) || Read(e.path()) != g.real[rel])) why += rel + " is left over or changed; "; }
        if (files != g.real.size() + 1) why += std::to_string(files) + " files left; ";
        SetEnvironmentVariableW(L"OVL_WAIT_LOG", nullptr);
        std::string out; Seen s2; Game* p = &g;
        ran = ran && RunGame(*p, kAll, s2, false) && AllOriginal(g, s2, why);
        Check(ran && why.empty(), n, why);
    });
    Case("a plugin that refuses to start or is no DLL: no dialog, the game starts, the overlay works", [](const std::string& n) {
        Game g("bad"); Full(g); Put(g.root / "aaa_notadll.asi", "this is not a DLL"); fs::copy_file(g_here / "refuse.dll", g.root / "aab_refuse.asi");
        Seen s; std::string why; const bool ran = RunGame(g, kAll, s);
        Check(ran && Active(g, s, why), n, why);
    });
}
static void Timing(const char* what, bool overlay, int nfiles) {
    std::vector<double> t, o;
    Game g(std::string("time") + what);
    if (overlay) { g.Mod("Skins", 100, true); std::vector<Entry> e = Pack(); char b[64];
        for (int i = 0; i < nfiles; ++i) { sprintf(b, "package\\0x%08x.fdata", 0x50000000 + i); e.push_back({b, Bytes(20000, (unsigned)i)}); } g.Overlay("Skins", {{"package", e}}); }
    else fs::remove(g.root / (std::string(what) == "bare" ? "dinput8.dll" : "none"));
    for (int i = 0; i < 15; ++i) { Seen s; if (!RunGame(g, {"package\\root.rdx"}, s, false)) return; t.push_back(g_mainMs); o.push_back(atof(s["package\\root.rdx"][11].c_str())); }
    std::sort(t.begin(), t.end()); std::sort(o.begin(), o.end());
    char b[200];
    sprintf(b, "time from process start to main, %s: median %.0f ms; opening one file: %.0f us", what, t[t.size() / 2], o[o.size() / 2]);
    Say("INFO", b);
    if (overlay) { Seen s; RunGame(g, {"package\\root.rdx"}, s); const std::string l = g.Log(); const size_t p = l.find("overlay of"); if (p != std::string::npos) Say("INFO", "  " + l.substr(p, l.find('\n', p) - p)); }
}
int wmain(int argc, wchar_t** argv) {
    wchar_t me[MAX_PATH];
    GetModuleFileNameW(nullptr, me, MAX_PATH);
    g_here = fs::path(me).parent_path();
    g_work = g_here / "work";
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    std::error_code ec;
    fs::remove_all(g_work, ec);
    g_out = _wfopen((g_here / "results.txt").c_str(), L"wb");
    auto wine = (const char*(*)())(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version");
    Say("INFO", wine ? std::string("running under Wine ") + wine() : "running on Windows");
    const char* px = getenv("OVL_PROTON");
    if (px) Say("INFO", std::string("Proton: ") + px);
    g_loader = g_here / "ual10.dll";
    Suite();
    for (auto& w : {std::make_pair("bare", 0), std::make_pair("loader", 0)}) Timing(w.first, false, 0);
    Timing("overlay of 3 files", true, 0);
    Timing("overlay of 303 files", true, 300);
    for (auto& e : fs::directory_iterator(g_here)) {
        const std::string n = e.path().filename().string();
        if (n.rfind("ual_", 0) != 0) continue;
        fs::remove_all(g_work, ec);
        g_loader = e.path(); g_info = true; g_tag = "[" + n + "] ";
        Suite();
        Timing("loader", false, 0);
        // whatever that loader can do, the game never sees half of an overlay
        g_info = false;
        Case("never half-working: all of the overlay or only original files", [](const std::string& c) {
            Game g("half2"); Full(g); Seen s; std::string a, b; const bool ran = RunGame(g, kAll, s);
            const bool act = Active(g, s, a), org = AllOriginal(g, s, b);
            Check(ran && (act || org), c + (act ? " (active)" : " (off)"), a + " / " + b);
            const std::string l = g.Log(); const size_t p = l.find("overlay of");
            if (p != std::string::npos) Say("INFO", l.substr(p, l.find('\n', p) - p));
        });
        g_tag.clear();
    }
    if (argc > 1 && !_wcsicmp(argv[1], L"--dialogs")) {  // on a hidden desktop: does a plugin with a missing DLL hold up the start?
        std::vector<fs::path> ls = {g_here / "ual10.dll"};
        for (auto& e : fs::directory_iterator(g_here)) if (e.path().filename().string().rfind("ual_", 0) == 0) ls.push_back(e.path());
        fs::remove_all(g_work, ec);
        for (auto& l : ls) { g_loader = l; Game g("dlg" + l.stem().string()); fs::copy_file(g_here / "needs_missing.dll", g.root / "aac_needs.asi"); std::string out;
            const bool ok = RunExe(g.root, L"package\\root.rdx", out, 8000, true);
            Say("INFO", l.filename().string() + ": a plugin whose DLL is missing " + (ok ? "does not hold up the start" : "holds up the start with a dialog")); }
    }
    fs::remove_all(g_work, ec);
    g_tag.clear();
    char b[100];
    sprintf(b, "%d passed, %d failed", g_pass, g_fail);
    Say("DONE", b);
    return g_fail;
}
