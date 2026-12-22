// logprev.h with real files: the previous session's log is never lost, also when a reader holds a file. Run in an empty folder.
#include "../logprev.h"

static int g_bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

static std::string Get(const std::wstring& p) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "<none>";
    char b[2000];
    DWORD n = 0;
    ReadFile(f, b, sizeof b, &n, nullptr);
    CloseHandle(f);
    return std::string(b, n);
}
static HANDLE Hold(const wchar_t* p, DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE) { return CreateFileW(p, GENERIC_READ, share, nullptr, OPEN_EXISTING, 0, nullptr); }  // no delete sharing
static std::string Dated() {  // the text of every "x.log.<date>.old"
    std::string all;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(L"x.log.*.old", &fd);
    if (f == INVALID_HANDLE_VALUE) return all;
    do all += Get(fd.cFileName) + "|"; while (FindNextFileW(f, &fd));
    FindClose(f);
    return all;
}
static bool Has(const char* t) { return Get(L"x.log").find(t) != std::string::npos; }
static void Session(const char* text) {
    HANDLE h = logprev::Open(L"x.log");
    DWORD n;
    CHECK(h != INVALID_HANDLE_VALUE);
    WriteFile(h, text, (DWORD)strlen(text), &n, nullptr);
    CloseHandle(h);
}

int main() {
    Session("one");
    CHECK(Get(L"x.log") == "one" && Get(L"x-prev.log") == "<none>");
    Session("two");
    CHECK(Get(L"x.log") == "two" && Get(L"x-prev.log") == "one");
    Session("three");
    CHECK(Get(L"x.log") == "three" && Get(L"x-prev.log") == "two");

    HANDLE h = Hold(L"x.log");  // someone reads the log itself: copied to -prev
    CHECK(h != INVALID_HANDLE_VALUE);
    Session("four");
    CloseHandle(h);
    CHECK(Get(L"x-prev.log") == "three" && Has("copied to -prev") && Has("four") && !Has("three") && Dated().empty());

    h = Hold(L"x-prev.log");  // a reader of -prev that allows writing: copied over it
    Session("4b");
    CloseHandle(h);
    CHECK(Get(L"x-prev.log").find("four") != std::string::npos && Has("4b") && Dated().empty());

    h = Hold(L"x-prev.log", FILE_SHARE_READ);  // one that does not: "4b" gets a dated name
    Session("five");
    CloseHandle(h);
    CHECK(Get(L"x-prev.log").find("four") != std::string::npos && Has("kept as") && Has("five") && !Has("4b") && Dated().find("4b") != std::string::npos);

    Sleep(1100);  // the dated name counts seconds
    h = Hold(L"x-prev.log", FILE_SHARE_READ);
    HANDLE h2 = Hold(L"x.log");  // both
    Session("six");
    CloseHandle(h);
    CloseHandle(h2);
    CHECK(Has("six") && !Has("five") && Dated().find("five") != std::string::npos);
    printf(g_bad ? "logprev_open_test: %d FAILED\n" : "logprev_open_test: OK\n", g_bad);
    return g_bad != 0;
}
