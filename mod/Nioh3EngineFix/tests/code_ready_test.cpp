// code_ready_test.cpp - Engine Fix looks its addresses up only once all of the game's code is unpacked. Built by run_code_ready.py from
// the real bootwait.cpp and patcher.cpp, on a made-up game image that is unpacked piece by piece. Time is virtual. Not a game test.
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static uint32_t g_now = 1000;  // virtual ms
static void Advance(uint32_t ms);
#define GetTickCount() ((DWORD)g_now)
#define Sleep(ms) Advance(ms)
#include "patcher.cpp"
#include "bootwait.cpp"

enum { kImg = 0x5700000, kText = 0x1000, kLen = 0x3F0000 };  // the code is small, the image as large as the game's
static uint8_t *g_img, *g_plain;
struct Piece {
    uint32_t at, from, to;  // unpacked at this ms of the case
};
static std::vector<Piece> g_plan;
static uint32_t g_t0 = 0;
static void Advance(uint32_t ms) {
    g_now += ms ? ms : 1;
    for (Piece& p : g_plan)
        if (p.to && g_now - g_t0 >= p.at) {
            memcpy(g_img + kText + p.from, g_plain + p.from, p.to - p.from);
            p.to = 0;
        }
}

// ---- what bootwait.cpp calls
static uint32_t g_poolUntil = 0;  // the pool patch finds its place at this ms of the case
static uint32_t g_verifyMs = 0;
static bool g_verifyWhole = false, g_verified = false;
void efrt::Log(const char*, ...) {}
std::wstring efrt::SelfPathWithExt(const wchar_t*) { return L"code_ready_test_no_such.ini"; }
void efctx::Set(const char*, int64_t) {}

bool gamerva::ResolveAs(uint32_t, const char*) { return true; }
int gamerva::Verify() {
    g_verified = true;
    g_verifyMs = g_now - g_t0;
    g_verifyWhole = !memcmp(g_img + kText, g_plain, kLen);
    return 0;
}
bool asyncslots::BootWanted(const wchar_t*, BootCfg&, void (*)(const char*, ...)) { return false; }
bool asyncslots::BootTry(uintptr_t, BootCfg&, void (*)(const char*, ...)) { return false; }
namespace efpatch { int BootSiteFind(const gen::Site*, uint8_t**) { return 0; } }
bool ptstart::BootWanted(const wchar_t*) { return false; }
bool ptstart::BootTry(uintptr_t, LogFn) { return false; }
bool ptstart::Applied() { return false; }
void mirrorhooks::Boot(uintptr_t, const wchar_t*, lever::LogFn) {}
bool poolopt::BootInit(uintptr_t, const wchar_t*, bool, LogFn) { return g_poolUntil != 0; }
bool poolopt::BootTry() { return g_now - g_t0 < g_poolUntil; }
void poolopt::BootGiveUp() {}
void gpu_uploadheap::Init(bool, int, LogFn) {}
void gpu_uploadheap::BootInit(uint8_t*, size_t) {}
void dxb::Init(const Config&, LogFn) {}
dxb::Config dxb::Config::FromIni(const wchar_t*) { return {}; }

static void Plant(uint32_t at, const char* pat) {
    patcher::Pattern p;
    patcher::ParsePattern(pat, p);
    for (size_t i = 0; i < p.bytes.size(); ++i) g_plain[at + i] = p.wild[i] ? 0 : p.bytes[i];
}

static int g_bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s: %s (line %d)\n", what, #c, __LINE__); ++g_bad; } } while (0)

// The start of Engine Fix. gone = this check spot is not in the game (-1: all are). whole = all code is there at the look-up.
static void Case(const char* what, bool known, std::vector<Piece> plan, int gone, uint32_t minMs, uint32_t maxMs, bool whole,
                 const char* wantWhy, uint32_t poolUntil = 0) {
    for (uint32_t i = 0; i < kLen; ++i) g_plain[i] = (i & 1) ? 0x05 : (uint8_t)(i >> 9);  // filler no pattern can be in
    static const char* const kSpot[] = {SPOTS};
    static const uint32_t kAt[] = {0x20123, 0x260123, 0x3C0123, 0x3D0123};
    for (int i = 0; i < (int)(sizeof kSpot / sizeof kSpot[0]); ++i)
        if (i != gone) Plant(kAt[i], kSpot[i]);
    memset(g_img + kText, 0xA7, kLen);
    auto* d = (IMAGE_DOS_HEADER*)g_img;
    auto* nt = (IMAGE_NT_HEADERS64*)(g_img + 0x80);
    d->e_magic = IMAGE_DOS_SIGNATURE;
    d->e_lfanew = 0x80;
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->OptionalHeader.SizeOfImage = kImg;
    auto* s = IMAGE_FIRST_SECTION(nt);
    s->VirtualAddress = kText;
    s->Misc.VirtualSize = kLen;
    s->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;

    gamerva::g_missWhy = nullptr;
    g_verified = false;
    g_poolUntil = poolUntil;
    g_now += 100000;
    g_t0 = g_now;
    g_plan = plan;
    Advance(0);
    bootwait::Settings set;
    set.waitSec = 6;
    bootwait::Run(set, g_img, known);
    std::printf("%s, %s: looked up after %u ms, code %s, reason: %s\n", known ? "known build" : "another build", what, g_verifyMs,
                g_verifyWhole ? "complete" : "NOT complete", gamerva::g_missWhy ? gamerva::g_missWhy : "-");
    CHECK(g_verified);
    CHECK(g_verifyMs >= minMs && g_verifyMs <= maxMs);
    CHECK(g_verifyWhole == whole);
    CHECK(wantWhy ? gamerva::g_missWhy && !strcmp(gamerva::g_missWhy, wantWhy) : !gamerva::g_missWhy);
}

namespace latency { void WantStamps() {} }  // Diagnostics' PadLatency: not asked for here

int main() {
    gamerva::g_isDlc2 = true;
    g_img = (uint8_t*)VirtualAlloc(nullptr, kImg, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_plain = (uint8_t*)VirtualAlloc(nullptr, kLen, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_img || !g_plain) return 2;
    const char* const some = "another game version, or code not unpacked yet";
    for (const bool known : {false, true}) {
        Case("unpacked before the mod starts", known, {{0, 0, kLen}}, -1, 200, 250, true, nullptr);
        Case("first part early, the rest 1.5 s later", known, {{500, 0, 0x200000}, {2000, 0x200000, kLen}}, -1, 2200, 2500, true, nullptr);
        Case("last part early, the rest 1.5 s later", known, {{500, 0x290000, kLen}, {2000, 0, 0x290000}}, -1, 2200, 2500, true, nullptr);
        Case("both ends early, the middle 1.5 s later", known, {{500, 0, 0x100000}, {500, 0x3B0000, kLen}, {2000, 0x100000, 0x3B0000}}, -1,
             2200, 2500, true, nullptr);
        Case("the pool patch finds its place late", known, {{0, 0, kLen}}, -1, 900, 1000, true, nullptr, 700);
        Case("the pool patch never finds its place", known, {{0, 0, kLen}}, -1, 2200, 2300, true, nullptr, 100000);
        Case("never unpacked", known, {}, -1, 6000, 6300, false, "code not unpacked yet");
    }
    for (int i = 0; i < 3; ++i) Case("one spot gone", false, {{0, 0, kLen}}, i, 3200, 3500, true, some);
    std::printf("%s\n", g_bad ? "FAILED" : "ALL PASSED");
    return g_bad != 0;
}
