// menu_parts_test.cpp - a host that is not Engine Fix: the update check, the controller filter and the input ring linked into one program
// with nothing else of ours, each started through its interface. The game is a made-up image. Run by run_menu_parts_test.py.
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "../../input/inputlog.h"
#include "../../input/sonypad.h"
#include "../../shared/gamerva.h"
#include "../../shared/pattern_skip.h"
#include "updatecheck.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static std::string g_text;
static void Log(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    g_text += std::string(b) + "\n";
}
static bool g_open = false;
static bool MenuOpen() { return g_open; }

constexpr uint32_t kSite = 0x435016, kCallee = 0xAE56F0, kSize = 0xB00000;
static const uint8_t kAround[] = {0x8B, 0x4B, 0xE0, 0x49, 0x8D, 0x57, 0x08, 0xE8, 0, 0, 0, 0, 0x85, 0xC0, 0x74};
// the game's pad read: its real first bytes, then buttons = F00F, left stick X = 11, L2 = FF, return 0
static const uint8_t kRead[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x3D, 0, 0, 0, 0, 0,
                                0xC7, 0x02, 0x0F, 0xF0, 0, 0, 0xC6, 0x42, 0x04, 0x11, 0xC6, 0x42, 0x08, 0xFF,
                                0x31, 0xC0, 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xC3};
static uint8_t* MakeGame() {
    auto* b = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!b) return nullptr;
    auto* dos = (IMAGE_DOS_HEADER*)b;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x100;
    ((IMAGE_NT_HEADERS64*)(b + 0x100))->OptionalHeader.SizeOfImage = kSize;
    memcpy(b + kSite - 7, kAround, sizeof kAround);
    const int32_t rel = (int32_t)kCallee - (int32_t)(kSite + 5);
    memcpy(b + kSite + 1, &rel, 4);
    memcpy(b + kCallee, kRead, sizeof kRead);
    return b;
}
static std::string ReadAll(const wchar_t* p) {
    std::string s;
    FILE* f = nullptr;
    if (_wfopen_s(&f, p, L"rb") || !f) return s;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
    fclose(f);
    return s;
}

static void SonyPad(const wchar_t* skipFile) {
    uint8_t* game = MakeGame();
    CHECK(game);
    if (!game) return;
    uint8_t before[sizeof kAround];
    memcpy(before, game + kSite - 7, sizeof before);
    const auto untouched = [&] { return !memcmp(before, game + kSite - 7, sizeof before); };
    sonypad::StartInfo full;
    full.log = &Log;
    full.base = (uintptr_t)game;
    full.menuOpen = &MenuOpen;
    full.owner = "SomeMenu";
    // each required part missing: refused, nothing written
    for (int i = 0; i < 4; ++i) {
        sonypad::StartInfo s = full;
        if (i == 0) s.log = nullptr;
        if (i == 1) s.base = 0;
        if (i == 2) s.menuOpen = nullptr;
        if (i == 3) s.owner = nullptr;
        CHECK(!sonypad::Start(s) && untouched());
    }
    // an unknown game version where the pattern is not found: off, and the report names the host it was given
    PSkip_SetPathForTest(skipFile);
    gamerva::g_known = false;
    gamerva::g_resolve = [](uint32_t) -> uint32_t { return 0; };
    CHECK(!sonypad::Start(full) && untouched());
    CHECK(g_text.find("not found on this game build") != std::string::npos);
    CHECK(ReadAll(skipFile).find("skipped, pattern not found: SomeMenu SonyPad (no ini key)") != std::string::npos);
    gamerva::g_known = true;
    gamerva::g_resolve = nullptr;
    // other bytes at the call: off
    game[kCallee] ^= 1;
    CHECK(!sonypad::Start(full) && untouched());
    game[kCallee] ^= 1;
    // installed: the game's call goes through the filter, which asks the host if the menu is open
    CHECK(sonypad::Start(full) && !untouched());
    CHECK(g_text.find("SonyPad: installed") != std::string::npos);
    CHECK(!memcmp(before, game + kSite - 7, 8) && !memcmp(before + 12, game + kSite + 5, 3));  // only the call's target changed
    int32_t rel;
    memcpy(&rel, game + kSite + 1, 4);
    const auto read = (int (*)(int, uint8_t*))(game + kSite + 5 + rel);
    uint8_t d[0x80] = {};
    CHECK(read(1, d) == 0 && d[0] == 0x0F && d[1] == 0xF0 && d[4] == 0x11 && d[8] == 0xFF && sonypad::BlankedReads() == 0);
    g_open = true;
    CHECK(read(1, d) == 0 && !d[0] && !d[1] && d[4] == 0x80 && !d[8] && sonypad::BlankedReads() == 1);
    g_open = false;  // still held when the menu closes: hidden until released
    CHECK(read(1, d) == 0 && !d[0] && !d[1] && sonypad::BlankedReads() == 2);
    CHECK(read(2, d) == 0 && d[0] == 0x0F);  // another pad was not held in the menu
    CHECK(!sonypad::Start(full));            // once per session
}

static bool FakeGet(const wchar_t*, char* body, size_t capacity, size_t* length) {
    strcpy_s(body, capacity, "{\"version\":\"2.0.0\"}");
    *length = strlen(body);
    return true;
}
static void Update(const wchar_t* ini) {
    char text[256];
    updatecheck::Configure(ini);
    updatecheck::Tick("1.0.0", &FakeGet);
    bool seen = false;
    for (int i = 0; i < 500 && !seen; ++i, Sleep(10)) seen = updatecheck::CopyNotice(text, sizeof text);
    CHECK(seen && !strncmp(text, "Update 2.0.0 available", 22));
}

static void Ring() {
    const inputlog::Reader& r = inputlog::kReader;
    CHECK(r.count() == 0 && !r.anyDown() && !r.lastRelease(nullptr, nullptr));
    inputlog::NoteMenu("open", "Menu", "", "", "");
    char tail[512];
    CHECK(r.count() == 1 && r.writeTail(tail, (int)sizeof tail, 5) > 0 && strstr(tail, "\"what\":\"open\""));
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2;
    DeleteFileW(argv[1]);
    SonyPad(argv[1]);
    Update(argv[2]);
    Ring();
    std::printf(g_fail ? "%d FAILED\n%s" : "ALL OK\n", g_fail, g_text.c_str());
    return g_fail ? 1 : 0;
}
