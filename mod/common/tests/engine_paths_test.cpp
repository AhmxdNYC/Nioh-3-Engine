// engine_paths_test: the install layout rules against release/tests/engine_layout_vectors.tsv (shared with Python and C#), and
// N3P_Resolve on real folders (classic, tidy, quarantined Core.dll, relocated Mods with a non-ASCII name, a missing Mods folder).
// Usage: engine_paths_test.exe <vectors.tsv>
#undef NDEBUG
#include <windows.h>
#include <stdio.h>
#include <string>
#include <vector>
#include "../engine_paths.h"

static int g_bad = 0, g_n = 0;
static void check(bool ok, const std::string& what) {
    ++g_n;
    if (!ok) { ++g_bad; printf("FAIL %s\n", what.c_str()); }
}
static std::wstring W(const std::string& s) {
    std::wstring w(s.size() + 1, 0);
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], (int)w.size());
    w.resize(n ? n - 1 : 0);
    return w;
}
static bool Touch(const std::wstring& p, const char* text = "x") {
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"wb") || !f) return false;
    fputs(text, f);
    fclose(f);
    return true;
}

int main(int argc, char** argv) {
    FILE* f = nullptr;
    if (argc < 2 || fopen_s(&f, argv[1], "rb") || !f) { puts("FAIL no vectors file"); return 1; }
    char line[2048];
    int kinds[4] = {};
    while (fgets(line, sizeof line, f)) {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        if (s.empty() || s[0] == '#') continue;
        std::vector<std::string> c;
        for (size_t i = 0;;) { const size_t t = s.find('\t', i); c.push_back(s.substr(i, t == std::string::npos ? t : t - i)); if (t == std::string::npos) break; i = t + 1; }
        wchar_t out[MAX_PATH * 2];
        if (c[0] == "detect" && c.size() == 5) {
            ++kinds[0];
            check(!!N3P_IsTidy(c[1] == "1", c[2] == "1", c[3] == "1") == (c[4] == "tidy"), s);
        } else if ((c[0] == "folder" || c[0] == "encode") && c.size() == 3) {
            ++kinds[c[0] == "encode" ? 3 : 1];
            const bool e = c[0] == "encode";
            const std::wstring raw = c[e ? 2 : 1] == "-" ? L"" : W(c[e ? 2 : 1]), want = c[e ? 1 : 2] == "-" ? L"" : W(c[e ? 1 : 2]) + L"\\";
            const size_t n = N3P_ModsFolder(raw.c_str(), out, MAX_PATH);
            check(n == want.size() && want == out, s);
        } else if (c[0] == "target" && c.size() == 4) {
            ++kinds[2];
            const wchar_t* eng = c[1] == "classic" ? L"C:\\G\\" : L"C:\\G\\Nioh3Engine\\";
            const wchar_t* mods = c[1] == "classic" ? L"C:\\G\\Mods\\" : c[1] == "tidy" ? L"C:\\G\\Nioh3Engine\\Mods\\" : L"D:\\M\\";
            check(N3P_Target(L"C:\\G\\", eng, mods, W(c[2]).c_str(), out, MAX_PATH * 2) && W(c[3]) == out, s);
        } else check(false, "unknown vector: " + s);
    }
    fclose(f);
    check(kinds[0] == 8 && kinds[1] && kinds[2] && kinds[3], "every kind of vector is present");

    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring g = std::wstring(tmp) + L"n3paths " + std::to_wstring(GetCurrentProcessId()) + L"\\", t = g + L"Nioh3Engine\\", away = g + L"\x041C\x043E\x0434\x044B\\";
    for (const std::wstring& d : {g, g + L"Common", t, t + L"Common", away}) CreateDirectoryW(d.c_str(), nullptr);
    static N3P_Roots r;
    check(N3P_Resolve(g.c_str(), &r) && !r.tidy && g == r.engine && g + L"Mods\\" == r.mods, "nothing installed = classic");
    check(Touch(t + L"Common\\Core.dll") && N3P_Resolve(g.c_str(), &r) && r.tidy && t == r.engine && t + L"Mods\\" == r.mods, "tidy");
    char u8[MAX_PATH * 3], enc[2048] = "[Paths]\nModsFolder=";
    WideCharToMultiByte(CP_UTF8, 0, away.c_str(), -1, u8, sizeof u8, nullptr, nullptr);
    for (const char* p = u8; *p; ++p) {
        const size_t n = strlen(enc);
        if ((unsigned char)*p < 0x80 && *p != '%') { enc[n] = *p; enc[n + 1] = 0; } else snprintf(enc + n, sizeof enc - n, "%%%02X", (unsigned char)*p);
    }
    check(Touch(t + L"Nioh3Engine.ini", enc) && N3P_Resolve(g.c_str(), &r) && r.tidy && away == r.mods, "relocated Mods with a non-ASCII name");
    RemoveDirectoryW(away.c_str());
    check(N3P_Resolve(g.c_str(), &r) && t + L"Mods\\" == r.mods, "a relocated folder that is gone falls back to Nioh3Engine\\Mods");
    DeleteFileW((t + L"Common\\Core.dll").c_str());
    check(N3P_Resolve(g.c_str(), &r) && r.tidy, "Core.dll quarantined: still tidy");
    check(Touch(g + L"Common\\Core.dll") && N3P_Resolve(g.c_str(), &r) && !r.tidy && g + L"Mods\\" == r.mods, "a classic install wins and ignores ModsFolder");
    for (const std::wstring& p : {g + L"Common\\Core.dll", t + L"Nioh3Engine.ini"}) DeleteFileW(p.c_str());
    for (const std::wstring& d : {t + L"Common", t, g + L"Common", g}) RemoveDirectoryW(d.c_str());

    // the drop-ins agree with GetModuleFileName here (this exe's folder has no install)
    wchar_t a[MAX_PATH], b[MAX_PATH];
    char aa[MAX_PATH], bb[MAX_PATH];
    check(GetModuleFileNameW(nullptr, a, MAX_PATH) == N3P_EngineExeW(b, MAX_PATH) && !wcscmp(a, b), "EngineExeW = the exe path in a classic folder");
    check(GetModuleFileNameA(nullptr, aa, MAX_PATH) == N3P_EngineExeA(bb, MAX_PATH) && !strcmp(aa, bb), "EngineExeA = the exe path in a classic folder");
    check(N3P_ModsDirW(b, 8) == 0 && !b[0], "too small a buffer gives an empty string");
    printf(g_bad ? "engine_paths_test: %d of %d FAILED\n" : "engine_paths_test: OK (%d%.0d checks)\n", g_bad ? g_bad : g_n, g_bad ? g_n : 0);
    return g_bad ? 1 : 0;
}
