// livectl_harness.cpp - LiveCtl ([Debug] LiveCtl control file, ../livectl.cpp) with fake menu / tuning / ShaderHot callbacks.
// No game, no D3D12. Run: py -I tests/run_livectl_harness.py (must end "ALL LIVECTL CHECKS OK"). The ShaderHot twins themselves:
// mod/fpsshader/tests/fs_harness.cpp.
// Checks: a control file left from an earlier run is ignored until it changes; [Live] with Gen / Tag / Hot.t1 / Tuning.X / a menu
// key / two bad keys -> ack gen + ok / fail counts + read-backs; the ack's frame clock.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../livectl.h"

static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    printf("  log| ");
    vprintf(fmt, a);
    printf("\n");
    va_end(a);
}

static int g_fail = 0;
#define CHECK(c, ...)                         \
    do {                                      \
        if (c) {                              \
            printf("OK   ");                  \
        } else {                              \
            printf("FAIL ");                  \
            ++g_fail;                         \
        }                                     \
        printf(__VA_ARGS__);                  \
        printf("\n");                         \
    } while (0)

static void WriteFileBytes(const std::wstring& p, const void* d, size_t n) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"wb") || !f) return;
    fwrite(d, 1, n, f);
    fclose(f);
}
static std::string ReadText(const std::wstring& p) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"rb") || !f) return "";
    char b[2048] = {};
    const size_t n = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    return std::string(b, n);
}

// LiveCtl test doubles (the game passes menu::Remote / LiveTuning)
static int FakeRemote(const char* key, int set, int value, char* reply, size_t n, unsigned) {
    static int pp = 0;
    if (_stricmp(key, "PP")) {
        snprintf(reply, n, "no menu item '%s'", key);
        return -1;
    }
    if (set) pp = value ? 1 : 0;
    snprintf(reply, n, "Page-pool sweep (PP) = %s (value %d)", pp ? "ON" : "off", pp);
    return 0;
}
static bool FakeTuning(const char* key, const char* val, char* reply, size_t n) {
    if (_stricmp(key, "PP_Period")) return false;
    snprintf(reply, n, "PP_Period = %d", atoi(val));
    return true;
}
static std::string AckField(const std::string& ack, const char* k) {
    const std::string pat = std::string(" ") + k + "=";
    std::string a = " " + ack;
    const size_t p = a.find(pat);
    if (p == std::string::npos) return "";
    const size_t s = p + pat.size();
    size_t e = a.find_first_of(" \r\n", s);
    return a.substr(s, e == std::string::npos ? std::string::npos : e - s);
}
static std::string WaitAck(const std::wstring& ack, const char* gen, int ms) {
    for (int t = 0; t < ms; t += 50) {
        const std::string a = ReadText(ack);
        if (AckField(a, "gen") == gen) return a;
        Sleep(50);
    }
    return ReadText(ack);
}

static int g_t1 = 0;
static int FakeHotGet(const char* name) { return _stricmp(name, "t1") ? -1 : g_t1; }
static bool FakeHotSet(const char* name, int on, char* reply, size_t n) {
    if (_stricmp(name, "t1")) {
        snprintf(reply, n, "no hot set '%s'", name);
        return false;
    }
    g_t1 = on != 0;
    snprintf(reply, n, "Hot.t1 = %d", g_t1);
    return true;
}

int main() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring root = std::wstring(tmp) + L"livectl_harness_" + std::to_wstring(GetCurrentProcessId());
    const std::wstring ini = root + L"\\Nioh3EngineFix.ini", ctl = root + L"\\live.ini", ack = ctl + L".ack";
    CreateDirectoryW(root.c_str(), nullptr);
    WritePrivateProfileStringW(L"Debug", L"LiveCtl", L"1", ini.c_str());
    WritePrivateProfileStringW(L"Debug", L"LiveCtlFile", L"live.ini", ini.c_str());
    // a stale control file from an "earlier run": must not be applied at start
    WritePrivateProfileStringW(L"Live", L"Gen", L"99", ctl.c_str());
    WritePrivateProfileStringW(L"Live", L"Hot.t1", L"1", ctl.c_str());
    livectl::StartInfo li;
    li.log = &Log;
    li.iniPath = ini.c_str();
    li.remote = &FakeRemote;
    li.tuning = &FakeTuning;
    li.hotSet = &FakeHotSet;
    li.hotGet = &FakeHotGet;
    livectl::Start(li);
    CHECK(livectl::Enabled(), "LiveCtl on");
    Sleep(400);
    CHECK(g_t1 == 0, "stale control file (Gen 99) ignored at start");
    // LiveCtl frame clock: one frame, a 400 ms gap (one hitch > 50 ms), then 60 frames ~5 ms apart
    {
        livectl::OnFrame();
        Sleep(400);
        const std::string a0 = ReadText(ack);
        for (int i = 0; i < 60; ++i) {
            livectl::OnFrame();
            Sleep(5);
        }
        Sleep(600);
        const std::string a1 = ReadText(ack);
        auto d = [&](const char* k) { return atoll(AckField(a1, k).c_str()) - atoll(AckField(a0, k).c_str()); };
        printf("     clock: %lld frames in %lld us, h20 %lld h33 %lld h50 %lld\n", d("frames"), d("qpc_us"), d("h20"), d("h33"), d("h50"));
        // Sleep(5) may take a whole 15.6 ms timer tick, so only the 400 ms gap is a sure hitch
        CHECK(d("frames") == 60 && d("qpc_us") > 250000 && d("qpc_us") < 5000000 && d("h50") >= 1 && d("h33") >= d("h50") &&
                  d("h20") >= d("h33") && d("h20") < 60,
              "ack frame clock: frames / qpc_us / hitch counters");
    }
    // LiveCtl: one apply with good and bad keys
    {
        const char* txt = "[Live]\r\nGen = 7\r\nTag = t1 on q1\r\nHot.t1 = 1\r\nTuning.PP_Period = 8\r\nPP = 1\r\nHot.nope = 1\r\nTuning.Bogus = 3\r\n";
        WriteFileBytes(ctl, txt, strlen(txt));
        const std::string a = WaitAck(ack, "7", 4000);
        printf("     ack: %s", a.c_str());
        CHECK(AckField(a, "gen") == "7" && AckField(a, "tag") == "t1_on_q1", "ack echoes gen 7 and the tag");
        CHECK(AckField(a, "ok") == "3" && AckField(a, "fail") == "2", "ack ok=3 fail=2 (unknown set / tuning key fail)");
        CHECK(AckField(a, "Hot.t1") == "1" && AckField(a, "PP") == "1" && AckField(a, "Tuning.PP_Period") == "8" &&
                  AckField(a, "Hot.nope") == "err",
              "ack read-backs Hot.t1=1 PP=1 Tuning.PP_Period=8 Hot.nope=err");
        CHECK(!AckField(a, "t_apply_unix_ms").empty(), "ack carries the apply time");
        CHECK(g_t1 == 1, "LiveCtl switched the set on");
        const char* off = "[Live]\r\nGen = 8\r\nTag = off\r\nHot.t1 = 0\r\n";
        WriteFileBytes(ctl, off, strlen(off));
        const std::string b = WaitAck(ack, "8", 4000);
        CHECK(AckField(b, "gen") == "8" && AckField(b, "ok") == "1" && AckField(b, "Hot.t1") == "0", "second apply: gen 8, Hot.t1=0");
        CHECK(g_t1 == 0, "LiveCtl switched it off");
    }
    for (const auto& f : {ini, ctl, ack}) DeleteFileW(f.c_str());
    RemoveDirectoryW(root.c_str());
    printf(g_fail ? "%d CHECK(S) FAILED\n" : "ALL LIVECTL CHECKS OK\n", g_fail);
    fflush(stdout);
    ExitProcess(g_fail ? 1 : 0);  // the LiveCtl thread never ends
}
