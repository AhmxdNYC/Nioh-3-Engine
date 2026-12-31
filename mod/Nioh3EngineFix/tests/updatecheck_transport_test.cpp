// updatecheck_transport_test.cpp - the whole update check, its own thread included, with a transport that is a function in this file.
// Linked without WinHTTP and without updatecheck_https.cpp: the real address is only a string here. One case per run.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include "updatecheck.h"
static std::atomic<int> g_calls{0};
static wchar_t g_asked[1024];
static size_t g_room;
static const char* g_answer;
static DWORD g_thread;
static bool FakeGet(const wchar_t* url, char* body, size_t capacity, size_t* length) {
    wcscpy_s(g_asked, url);
    g_room = capacity;
    g_thread = GetCurrentThreadId();
    const bool ok = g_answer != nullptr;
    if (ok) { strcpy_s(body, capacity, g_answer); *length = strlen(g_answer); }
    ++g_calls;
    return ok;
}
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s line %d: %s\n", mode.c_str(), __LINE__, #x); return 1; } } while (0)
int main(int argc, char** argv) {
    using namespace updatecheck;
    if (argc < 3) return 2;
    const std::string mode = argv[1];
    wchar_t ini[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, ini, MAX_PATH);
    DeleteFileW(ini);
    g_answer = "{\"version\":\"2.0.0\"}";
    if (mode == "same") g_answer = "{\"version\":\"1.9.0\"}";
    if (mode == "noanswer") g_answer = nullptr;
    if (mode == "off") WritePrivateProfileStringW(L"Update", L"Check", L"0", ini);
    if (mode == "ownurl") WritePrivateProfileStringW(L"Update", L"Url", L"https://example.com/v.json", ini);
    Configure(ini);
    char text[256];
    SetGameNote("game note");
    CHECK(CopyNotice(text, sizeof text) && !strcmp(text, "game note"));
    Tick("1.9.0", mode == "notransport" ? nullptr : FakeGet);
    const bool asks = mode != "off" && mode != "notransport";
    for (int i = 0; i < 500 && asks && !g_calls; ++i) Sleep(10);
    for (int i = 0; i < 20 && !(CopyNotice(text, sizeof text) && !strncmp(text, "Update ", 7)); ++i) Sleep(10);
    CHECK(g_calls == (asks ? 1 : 0));
    if (asks) {
        CHECK(!wcscmp(g_asked, mode == "ownurl" ? L"https://example.com/v.json" : kDefaultUrl));
        CHECK(g_room == kMaxBody + 1 && g_thread != GetCurrentThreadId());
        Tick("1.9.0", FakeGet);  // hourly: no second request now
        Sleep(50);
        CHECK(g_calls == 1);
    }
    CopyNotice(text, sizeof text);
    const bool news = mode == "newer" || mode == "ownurl";
    CHECK(!strcmp(text, news ? "Update 2.0.0 available: Mod Menu > Report > Update + Page" : "game note"));  // an update wins over the note
    SetGameNote(nullptr);
    CHECK(CopyNotice(text, sizeof text) == news);
    DeleteFileW(ini);
    std::printf("PASS transport case %s\n", mode.c_str());
    return 0;
}
