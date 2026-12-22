// layout_smoke: the real loader + Core in a tidy install (docs: mod/common/engine_paths_calc.h), built from build\smoke:
//   <temp>\<non-ASCII game folder>\Nioh3.exe (this exe), Nioh3Engine.asi, Nioh3Engine\{Common,Mods,Performance,Nioh3Engine.ini}
// "layout_smoke.exe <smoke root>" runs both cases, each in its own process: tidy, and a Mods folder outside the game folder.
// Checks: modules and tools load from the right place, an old classic Mods\ next to the exe is ignored, [Mods] is read from
// Nioh3Engine\Nioh3Engine.ini, the log is written there and nothing of ours appears in the game folder.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <share.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <filesystem>
namespace fs = std::filesystem;

static std::string ReadAll(const fs::path& p) {
    std::string s;
    FILE* f = _wfsopen(p.c_str(), L"rb", _SH_DENYNO);
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}
static void Put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"wb") == 0 && f) { fwrite(text.data(), 1, text.size(), f); fclose(f); }
}
static std::string Encode(const fs::path& p) {
    std::string out;
    for (const char c : p.u8string()) {
        char b[8];
        if ((unsigned char)c < 0x80 && c != '%') out.push_back((char)c); else { snprintf(b, sizeof b, "%%%02X", (unsigned char)c); out += b; }
    }
    return out;
}

static int Child(const fs::path& mods) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const fs::path game = fs::path(exe).parent_path(), eng = game / L"Nioh3Engine";
    if (!LoadLibraryW((game / L"Nioh3Engine.asi").c_str())) { printf("FAIL load asi %lu\n", GetLastError()); return 1; }
    std::string s;
    for (int i = 0; i < 1200 && s.find("Loader: done:") == std::string::npos; ++i) { Sleep(50); s = ReadAll(eng / L"Nioh3Engine.log"); }
    int bad = 0;
    for (const char* w : {"layout: tidy", "Core API v4", "Training loaded + init (7)", "EngineFix loaded + init (7)", "Extra loaded + init (7)",
                          "tool Stubsvc loaded + init (5)", "Weather off ([Mods] Weather=0)", "Loader: done:"})
        if (s.find(w) == std::string::npos) { printf("FAIL missing '%s'\n", w); ++bad; }
    if (s.find("Ghost") != std::string::npos) { puts("FAIL a mod in the old classic Mods folder was read"); ++bad; }
    HMODULE t = GetModuleHandleW(L"Nioh3Training.dll");
    wchar_t tp[MAX_PATH] = L"";
    std::error_code ec;
    if (!t || !GetModuleFileNameW(t, tp, MAX_PATH) || !fs::equivalent(tp, mods / L"Training" / L"Nioh3Training.dll", ec)) { printf("FAIL Training loaded from %ls\n", tp); ++bad; }
    // the modules find their own folder with the ANSI API: through the short name when the code page cannot hold the real one
    char ta[MAX_PATH] = "";
    if (t) GetModuleFileNameA(t, ta, MAX_PATH);
    if (GetFileAttributesA(ta) == INVALID_FILE_ATTRIBUTES) {
        wchar_t sh[MAX_PATH];
        const DWORD n = GetShortPathNameW(mods.c_str(), sh, MAX_PATH);
        if (n && n < MAX_PATH && mods != sh) { printf("FAIL ANSI module path '%s' does not exist\n", ta); ++bad; }
        else puts("note: no short names on this drive, a Mods folder outside the ANSI code page stays unreadable for ANSI modules");
    }
    for (const auto& e : fs::directory_iterator(game)) {
        const std::wstring n = e.path().filename().wstring();
        if (n != L"Nioh3.exe" && n != L"Nioh3Engine.asi" && n != L"Nioh3Engine" && n != L"Mods") { printf("FAIL '%ls' written into the game folder\n", n.c_str()); ++bad; }
    }
    if (bad) printf("--- log ---\n%s", s.c_str());
    fflush(stdout);
    return bad ? 1 : 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc > 2 && !wcscmp(argv[1], L"child")) return Child(argv[2]);
    if (argc < 2) { puts("usage: layout_smoke <smoke root>"); return 2; }
    const fs::path src = fs::absolute(argv[1]);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    int bad = 0;
    for (const bool moved : {false, true}) {
        const fs::path top = fs::absolute(src.parent_path() / (moved ? L"layout moved" : L"layout tidy"));
        std::error_code ec;
        fs::remove_all(top, ec);
        const fs::path game = top / L"Nioh 3 \x0418\x0433\x0440\x0430", eng = game / L"Nioh3Engine", mods = moved ? top / L"\x041C\x043E\x0434\x044B %1" : eng / L"Mods";
        fs::create_directories(eng);
        fs::copy_file(self, game / L"Nioh3.exe");
        fs::copy_file(src / L"Nioh3Engine.asi", game / L"Nioh3Engine.asi");
        for (const wchar_t* d : {L"Common", L"Performance"}) fs::copy(src / d, eng / d, fs::copy_options::recursive);
        fs::copy(src / L"Mods", mods, fs::copy_options::recursive);
        const fs::path stub = src / L"Mods" / L"CamKi" / L"Nioh3CamKiProbe.dll";
        Put(mods / L"Extra" / L"manifest.ini", "[Mod]\nName=Extra\nDll=Extra.dll\n");
        fs::copy_file(stub, mods / L"Extra" / L"Extra.dll");
        Put(mods / L"Tools" / L"Stubsvc" / L"manifest.ini", "[Mod]\nName=Stubsvc\nDll=Nioh3Stubsvc.dll\nTool=1\n");
        fs::copy_file(src.parent_path() / L"stub_tool.dll", mods / L"Tools" / L"Stubsvc" / L"Nioh3Stubsvc.dll");
        Put(game / L"Mods" / L"Ghost" / L"manifest.ini", "[Mod]\nName=Ghost\nDll=Ghost.dll\n");  // left by a classic install
        Put(eng / L"Nioh3Engine.ini", "[Mods]\r\nWeather=0\r\n[Paths]\r\nModsFolder=" + (moved ? Encode(mods) : std::string()) + "\r\n");
        std::wstring cmd = L"\"" + (game / L"Nioh3.exe").wstring() + L"\" child \"" + mods.wstring() + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        DWORD rc = 99;
        if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, 0, nullptr, game.c_str(), &si, &pi)) {
            if (WaitForSingleObject(pi.hProcess, 120000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 98);
            WaitForSingleObject(pi.hProcess, 5000);
            GetExitCodeProcess(pi.hProcess, &rc);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
        printf("layout_smoke %s: %s\n", moved ? "relocated Mods" : "tidy", rc ? "FAIL" : "OK");
        fflush(stdout);
        if (rc) ++bad; else fs::remove_all(top, ec);
    }
    return bad ? 1 : 0;
}
