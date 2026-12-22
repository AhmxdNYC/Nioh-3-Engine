// dg_log.cpp: lines from before it is clear where they go.
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../dg_feed.h"
#include "../dg_log.h"

static std::vector<std::string> g_fed, g_engine;
static N3ProbeFeed g_feed = {};
static Nioh3CoreApi g_core = {};
static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_bad; } } while (0)

namespace dg {
const N3ProbeFeed& Feed() { return g_feed; }
const Nioh3CoreApi* Core() { return &g_core; }
}  // namespace dg

static std::string ReadAll(const wchar_t* p) {
    std::string s;
    if (FILE* f = _wfopen(p, L"rb")) {
        char b[1024];
        s.assign(b, fread(b, 1, sizeof b, f));
        fclose(f);
    }
    return s;
}

int main() {
    const wchar_t* own = L"build\\t\\dg_log_test.log";
    DeleteFileW(own);
    dg::LogInit(own);
    g_core.log = [](const char* mod, int, const char* fmt, ...) {
        char b[256];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(b, sizeof b, fmt, ap);
        va_end(ap);
        g_engine.push_back(std::string(mod) + ": " + b);
    };

    dg::LogOwn("started, %s", "on");
    CHECK(ReadAll(own).find("] started, on\r\n") != std::string::npos);
    dg::Log("one %d", 1);
    dg::LogMissing("no 100% tool");
    CHECK(g_engine.size() == 1 && g_engine[0] == "Diagnostics: no 100% tool");  // the loader's log has it at once
    CHECK(ReadAll(own).find("] no 100% tool\r\n") != std::string::npos);  // and its own
    dg::LogFlush();  // nobody feeds yet: kept
    CHECK(g_fed.empty() && ReadAll(own).find("one 1") == std::string::npos);

    g_feed.log = [](const char* m) { g_fed.push_back(m); };
    CHECK(g_fed.empty());
    dg::LogFlush();  // the feed is there: written without another Log call
    CHECK(g_fed.size() == 2 && g_fed[0] == "one 1" && g_fed[1] == "no 100% tool");
    dg::LogFlush();
    CHECK(g_fed.size() == 2);  // once
    dg::Log("three");
    CHECK(g_fed.size() == 3 && g_fed[2] == "three");
    CHECK(ReadAll(own).find("three") == std::string::npos && ReadAll(own).find("Nioh3EngineFix.log") != std::string::npos);  // it says where they are

    g_feed.log = nullptr;  // nobody feeds: kept until LogAlone, then the own file
    dg::Log("four");
    dg::LogMissing("no other tool");
    dg::LogFlush();
    CHECK(ReadAll(own).find("four") == std::string::npos);
    dg::LogAlone();
    CHECK(ReadAll(own).find("] four\r\n") != std::string::npos && g_fed.size() == 3);
    const std::string all = ReadAll(own);
    CHECK(all.find("no other tool") != std::string::npos && all.find("no other tool") == all.rfind("no other tool"));  // once

    printf(g_bad ? "dg_log_test: %d FAILED\n" : "dg_log_test: ok\n", g_bad);
    return g_bad != 0;
}
