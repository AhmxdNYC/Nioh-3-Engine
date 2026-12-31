// Tests of one/amrita_keep_calc.h and of the real one/rm_amrita.cpp (build.bat takes its #include lines out; what it asks for is below).
//   amrita_keep_test                     whose death it is, and what the hook answers
//   amrita_keep_test DUMP RVA            the place and the hook in a decrypted game image (amrita_keep_dumps.py)
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../one/rematch_core.h"
#include "../one/amrita_keep_calc.h"
#include "../one/save_hook.h"

static int g_bad = 0;
#define CHECK(x) ((x) ? (void)0 : (void)(++g_bad, printf("FAILED line %d: %s\n", __LINE__, #x)))

// ---- what rm_amrita.cpp asks for ----
struct N3BossesApi { uint32_t caps; uint32_t (*counter)(int); };
enum { N3_BOSSES_CAP_PLAYERDIED = 1, N3_BEV_PLAYER_DIED = 7 };
#define N3_BOSSES_SVC "bosses"
#define N3_BOSSES_DLL "x"
static uint32_t t_deaths;
static N3BossesApi t_bosses = {1, [](int) { return t_deaths; }};
static const void* N3ToolGet(const char*, int, const char*) { return &t_bosses; }
static int t_off, t_logs;
static void PSkip_Off(const char*, const char*, void*) { ++t_off; }
namespace addon {
struct Image { uintptr_t base = 0, end = 0; } g_img;
static uint32_t t_rva;
uint32_t Grva(uint32_t k) { return k == 0xE4993C ? t_rva : 0; }
bool Copy(void* d, uint64_t s, size_t n) { memcpy(d, (const void*)s, n); return true; }
void Log(const char*, ...) { ++t_logs; }
static ULONGLONG t_now;
ULONGLONG Ms() { return t_now; }
static uint8_t* t_stub;
uint8_t* CallStub(void* fn) {
    const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
    memcpy(t_stub, j, 6); memcpy(t_stub + 6, &fn, 8);
    return t_stub;
}
void RunTick(bool on);
namespace rematch {
struct Snap {};
struct ResumeHoldState { std::atomic<uint32_t> armed{0}, trip{0}, source{0}, session{0}; } t_hold;
ResumeHoldState& ResumeHold() { return t_hold; }
static uint32_t t_live; static bool t_liveOk = true, t_held; static int t_reach = -1; static const char* t_online;
bool ReadLiveMission(uint32_t& m) { m = t_live; return t_liveOk; }
Snap ReadSnap() { return {}; }
const char* SessionGate(const Snap&) { return t_online; }
bool BrTripsHoldsSaves() { return t_held; }
int ReachRunRow() { return t_reach; }
}  // namespace rematch
}  // namespace addon
#pragma warning(disable : 4505)
#include "../build/rm_amrita_src.inc"

using namespace addon;
using namespace addon::rematch;
static int t_asked;
static uint8_t GameSays() { ++t_asked; return 5; }  // not 0 or 1: it must come through as it is
static void Run(uint32_t ms) { for (uint32_t i = 0; i < ms; i += 16) { t_now += 16; AmritaTick(t_now); } }
static bool Kept() { const int a = t_asked; const uint8_t r = HkQuestion(); CHECK(r == (t_asked == a ? 0 : 5)); return r == 0; }
static bool Dies(uint32_t later = 3000) { Run(100); ++t_deaths; Run(later); return Kept(); }

static void Rules() {
    enum { HOME = 0x0F7F, TRIP = 0xCC96 };
    g_question = &GameSays; t_now = 100000; t_live = HOME;
    CHECK(!Dies());  // no Boss Rush at all
    // One boss: armed at home, on the way, in the fight, three deaths, back home
    t_hold.trip = TRIP; t_hold.source = HOME; t_hold.armed = 1;
    CHECK(!Dies());  // still in his own mission
    t_live = TRIP;
    CHECK(Dies()); CHECK(Dies()); CHECK(Dies());
    t_online = "in a session"; CHECK(!Dies()); t_online = nullptr;
    ++t_deaths; Run(500); t_live = HOME; t_hold.armed = 0; Run(3000);
    CHECK(Kept());   // he died in the fight, the match was over before the game asked
    CHECK(!Kept());  // one death, one answer
    CHECK(!Dies());
    t_live = TRIP; CHECK(!Dies());  // the same mission without Boss Rush
    // a mission that cannot be read is the game's own
    t_hold.armed = 1; t_liveOk = false; Run(2000); CHECK(!Dies()); t_liveOk = true;
    // a match in the mission he is in
    t_hold.trip = HOME; t_live = HOME; t_hold.session = 1; CHECK(Dies());
    t_hold.session = 0; t_hold.armed = 0; Run(2000); CHECK(!Dies());
    // a death of ours that the game never asked about does not count for ever
    t_hold.trip = TRIP; t_hold.armed = 1; t_live = TRIP; Run(100); ++t_deaths; Run(100); t_live = HOME; t_hold.armed = 0; Run(61000); CHECK(!Kept());
    // a boss without a mission: only while the Trips tool holds the saves, until he is home
    t_reach = 3; CHECK(!Dies()); t_held = true; CHECK(Dies());
    t_reach = -1; CHECK(Dies());  // its end card, the way back
    t_held = false; Run(2000); CHECK(!Dies());
    t_held = true; CHECK(!Dies()); t_held = false;  // saves held for another mode (Roguelike, Training)
    // a run
    RunTick(true); CHECK(!Dies()); t_held = true; RunTick(true); CHECK(Dies());
    RunTick(false); CHECK(Dies()); t_held = false; RunTick(false); Run(2000); CHECK(!Dies());
    t_held = true; RunTick(false); CHECK(!Dies()); t_held = false; RunTick(false);
    // the mod is switched on after he has died before: no new death
    amritakeep::Death d; amritakeep::Watch(d, true, 9, 1000); amritakeep::Watch(d, false, 9, 5000); CHECK(!amritakeep::Ours(d, false, 5000));
}

static int Dump(const char* path, uint32_t rva) {
    FILE* f = fopen(path, "rb");
    if (!f) return printf("cannot open %s\n", path), 1;
    fseek(f, 0, SEEK_END); const size_t n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    auto* m = (uint8_t*)VirtualAlloc(nullptr, n + 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    auto* was = (uint8_t*)malloc(n);
    if (!m || !was || fread(m, 1, n, f) != n) return printf("cannot read %s\n", path), 1;
    fclose(f);
    g_img.base = (uintptr_t)m; g_img.end = g_img.base + n; t_stub = m + n; t_rva = rva;
    amritakeep::Place p;
    const char* why = amritakeep::Check(rva, [&](uint32_t a, uint8_t* o, uint32_t k) { return a && (size_t)a + k <= n && (memcpy(o, m + a, k), true); }, p);
    if (why) return printf("FAILED: %s\n", why), 1;
    auto refuses = [&](uint32_t at, uint8_t v, int line) {  // one byte of the game is different: nothing is written, one line says so
        const uint8_t old = m[at]; m[at] = v; memcpy(was, m, n);
        const int off = t_off; g_question = nullptr; PrepareAmritaKeep();
        if (memcmp(was, m, n) || t_off != off + 1 || g_question) { ++g_bad; printf("FAILED line %d: byte %X = %02X is taken\n", line, at, v); }
        m[at] = old;
    };
#define REFUSES(at, v) refuses(at, v, __LINE__)
    REFUSES(rva, 0x90); REFUSES(rva + 7, 0xE9); REFUSES(rva + 8, (uint8_t)(m[rva + 8] + 1 + 0x10)); REFUSES(rva + 10, (uint8_t)(m[rva + 10] ^ 0x20));
    REFUSES(rva + 15, 0x85); REFUSES(rva + 16, (uint8_t)(m[rva + 16] + 1)); REFUSES(p.past, 0x90); REFUSES(p.past + 9, 0xCD);
    uint32_t flag = p.question, set = 0;
    while (memcmp(m + flag, "\xF7\x40\x40\x00\x80", 5)) ++flag;
    REFUSES(flag + 4, 0x40); REFUSES(flag + 10, 0);
    for (uint32_t i = rva + 20; i < p.past && !set; ++i)
        if (m[i] == 0xE8) { const uint32_t to = amritakeep::Rel(m + i + 1, i + 5); if (to < n - 20 && amritakeep::IsSetAmrita(m + to)) set = i; }
    REFUSES(set, 0x90);
    t_rva = 0; memcpy(was, m, n); int off = t_off; PrepareAmritaKeep(); CHECK(!memcmp(was, m, n) && t_off == off + 1); t_rva = rva;
    // the real place: only the target of this one call changes, and what is not ours goes to the game's own question
    memcpy(was, m, n); off = t_off; PrepareAmritaKeep();
    CHECK(t_off == off && (uintptr_t)g_question == g_img.base + p.question && m[rva + 7] == 0xE8);
    CHECK(amritakeep::Rel(m + rva + 8, rva + 12) == (uint32_t)n);
    memcpy(was + rva + 8, m + rva + 8, 4);
    CHECK(!memcmp(was, m, n));
    printf("%X %X %X\n", rva + 7, p.question, p.past);
    return g_bad != 0;
}

int main(int c, char** v) {
    if (c == 3) return Dump(v[1], (uint32_t)strtoul(v[2], nullptr, 16));
    Rules();
    printf(g_bad ? "amrita_keep_test: %d FAILED\n" : "amrita_keep_test: OK\n", g_bad);
    return g_bad != 0;
}
