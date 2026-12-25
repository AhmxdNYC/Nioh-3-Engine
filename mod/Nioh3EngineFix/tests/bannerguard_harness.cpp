// bannerguard_harness.cpp - BannerGuard offline test (src/bannerguard.cpp, GitHub #213). Not a game test.
// Finds the banner call (v2.02 3A291E) by pattern in a copy of a whole game dump, follows it to the text builder and its
// area lookup, checks the install / refuse paths, then drives the guard with a fake area table:
// id 0 (the #213 key), an unknown id, missing game data and a faulting lookup are skipped; a known id runs the build.
// bannerguard_harness.exe <Nioh3.dump.exe> prints ALL OK, exit 0.
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "../../crash_guards/bannerguard.h"
#include "../../shared/tests/dump_image.h"

namespace {

int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        if (!(c)) {                                    \
            ++g_fail;                                  \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while (0)

char g_logBuf[16384];
size_t g_logLen = 0;
void Log(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    printf("  log: %s\n", line);
    const size_t n = strlen(line);
    if (g_logLen + n + 2 < sizeof g_logBuf) {
        memcpy(g_logBuf + g_logLen, line, n);
        g_logLen += n;
        g_logBuf[g_logLen++] = '\n';
        g_logBuf[g_logLen] = 0;
    }
}
bool LogHas(const char* s) { return strstr(g_logBuf, s) != nullptr; }
void LogClear() {
    g_logLen = 0;
    g_logBuf[0] = 0;
}

uint8_t* g_img = nullptr;

std::wstring WriteIni(const wchar_t* name, const char* body) {
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    std::wstring p = std::wstring(dir) + name;
    FILE* fp = _wfopen(p.c_str(), L"wb");
    if (!fp) return L"";
    fputs(body, fp);
    fclose(fp);
    return p;
}

int32_t Rel(const uint8_t* call) {
    int32_t r = 0;
    memcpy(&r, call + 1, 4);
    return r;
}

// Fake game side.
int g_builds = 0;
void* g_buildWidget = nullptr;
const uint32_t* g_buildKey = nullptr;
void __fastcall FakeBuild(void* widget, const uint32_t* key) {
    ++g_builds;
    g_buildWidget = widget;
    g_buildKey = key;
}
uint8_t g_record[0xD8];
void* __fastcall FakeLookup(void* table, uint32_t id) {
    if (id == 13) return *static_cast<void* volatile*>(nullptr);  // a lookup that faults
    (void)table;
    return id == 7 ? g_record : nullptr;
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    g_img = dumpimg::Load(argc > 1 ? argv[1] : "re\\Nioh3.dump.exe");
    if (!g_img) return 2;
    const uint32_t at = Grva(bannerguard::kCall);
    CHECK(at != 0, "banner call not found");
    if (!at) return 1;

    uint8_t* call = g_img + at;
    const int32_t stock = Rel(call);
    CHECK(call[0] == 0xE8, "stock call opcode");
    const uint32_t build = dumpimg::RelTarget(g_img, at, 1, 5);             // the text builder
    const uint32_t dataDb = dumpimg::RelTarget(g_img, build + 0x2C, 3, 7);  // its mov rbx, [rip+DataDb]
    const uint32_t lookup = dumpimg::RelTarget(g_img, build + 0x42, 1, 5);  // its call of the area lookup

    bannerguard::StartInfo si{};
    si.log = &Log;
    si.base = reinterpret_cast<uintptr_t>(g_img);
    si.knownBuild = false;

    const std::wstring off = WriteIni(L"bg_off.ini", "[General]\r\nBannerGuard = 0\r\n");
    si.iniPath = off.c_str();
    bannerguard::Start(si);
    CHECK(!bannerguard::Installed(), "ini 0 installed");
    CHECK(Rel(call) == stock, "ini 0 changed the call");
    CHECK(LogHas("BANNERGUARD: off"), "missing off log");

    // Each byte check refuses on its own: the site, the text builder head, the lookup head.
    const std::wstring on = WriteIni(L"bg_on.ini", "[General]\r\nBannerGuard = 1\r\n");
    si.iniPath = on.c_str();
    uint8_t* probes[] = {call - 3, g_img + build + 0x3B, g_img + lookup + 0x1C};
    for (uint8_t* p : probes) {
        const uint8_t keep = *p;
        *p ^= 0xFF;
        LogClear();
        bannerguard::Start(si);
        CHECK(!bannerguard::Installed(), "installed over changed bytes at +%X", static_cast<unsigned>(p - g_img));
        CHECK(LogHas("bytes differ"), "missing refuse log at +%X", static_cast<unsigned>(p - g_img));
        CHECK(Rel(call) == stock, "refuse changed the call");
        *p = keep;
    }

    LogClear();
    bannerguard::Start(si);
    CHECK(bannerguard::Installed(), "default not installed");
    char want[64];
    snprintf(want, sizeof want, "BANNERGUARD: installed at +%X", at);
    CHECK(LogHas(want), "missing install log '%s'", want);
    CHECK(bannerguard::TextBuildRva() == build, "text build %X", bannerguard::TextBuildRva());
    CHECK(bannerguard::LookupRva() == lookup, "lookup %X", bannerguard::LookupRva());
    CHECK(bannerguard::DataDbPtrRva() == dataDb, "DataDb %X", bannerguard::DataDbPtrRva());
    CHECK(call[0] == 0xE8, "opcode changed");
    const int32_t neu = Rel(call);
    CHECK(neu != stock, "call not retargeted");
    const uint8_t* stub = call + 5 + neu;
    CHECK(stub[0] == 0xFF && stub[1] == 0x25 && stub[2] == 0 && stub[5] == 0, "stub is jmp [rip+0]");
    uint64_t dest = 0;
    memcpy(&dest, stub + 6, 8);
    CHECK(dest == reinterpret_cast<uint64_t>(&bannerguard::Guard), "stub jumps to the guard");

    bannerguard::Start(si);
    CHECK(Rel(call) == neu, "second start patched again");

    // Drive the patched call with a fake area table.
    uint8_t db[0x300] = {};
    uint8_t table[0x40] = {};
    void* tablePtr = table;
    memcpy(db + 0x278, &tablePtr, 8);
    void* dbPtr = db;
    bannerguard::SetTargetsForTest(&FakeBuild, &FakeLookup, &dbPtr);
    auto viaSite = reinterpret_cast<bannerguard::BuildFn>(const_cast<uint8_t*>(stub));
    int widget = 0;
    uint32_t key[8] = {0, 0, 1, 0, 0, 0, 0, 0};  // #213: the widget's default key {0, 1, 0, 0} (qwords)

    LogClear();
    viaSite(&widget, key);
    CHECK(g_builds == 0, "id 0 ran the text build");
    CHECK(bannerguard::Skipped() == 1, "skip count %llu", static_cast<unsigned long long>(bannerguard::Skipped()));
    CHECK(LogHas("area id 0"), "missing id 0 log");

    key[0] = 7;
    viaSite(&widget, key);
    CHECK(g_builds == 1 && g_buildWidget == &widget && g_buildKey == key, "known id did not run the build as stock");

    key[0] = 9;
    viaSite(&widget, key);
    CHECK(g_builds == 1, "unknown id ran the build");
    CHECK(LogHas("not in the area table"), "missing unknown-id log");

    key[0] = 13;
    viaSite(&widget, key);
    CHECK(g_builds == 1, "faulting lookup ran the build");
    CHECK(LogHas("area lookup faulted"), "missing fault log");

    key[0] = 7;
    memset(db + 0x278, 0, 8);
    viaSite(&widget, key);
    CHECK(g_builds == 1, "missing area table ran the build");
    CHECK(LogHas("no area table"), "missing no-table log");

    dbPtr = nullptr;
    viaSite(&widget, key);
    CHECK(g_builds == 1, "missing game data ran the build");
    CHECK(LogHas("no game data"), "missing no-data log");

    viaSite(&widget, nullptr);
    CHECK(g_builds == 1, "null key ran the build");
    CHECK(bannerguard::Skipped() == 6, "skip count %llu", static_cast<unsigned long long>(bannerguard::Skipped()));

    memcpy(db + 0x278, &tablePtr, 8);
    dbPtr = db;
    viaSite(&widget, key);
    CHECK(g_builds == 2, "known id after recovery did not run the build");

    if (g_fail) {
        printf("%d FAILED\n", g_fail);
        return 1;
    }
    printf("ALL OK\n");
    return 0;
}
