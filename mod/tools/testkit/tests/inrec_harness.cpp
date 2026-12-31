// inrec_harness.cpp - InputRecord ([Debug] InputRecord, #159294) offline harness for tests/run_inrec_test.py. Not a game test.
//   inrec_harness unit                         pure logic (inrec_core.h): tags, change-only recording, ring full, line format
//   inrec_harness scripted <out.jsonl> <0|2>   the real hook (src/vpad.cpp) on a fake IAT slot + the real recorder writer, a
//                                              scripted "real" pad and a fake 60 Hz game (5 reads per frame like PadMgrUpdate).
//                                              Mode 2 = VirtualPad merge with a virtual Y held 380..560 ms. Prints every slot-0
//                                              read:  R <us> <virt 0|1> <conn 0|1> <buttons hex> <lt> <rt> <lx> <ly> <rx> <ry>
//   inrec_harness start <ini>                  the real vpad::Start on this exe's own XInputGetState import (real XInput);
//                                              prints LOG lines, reads the pad 30 times, waits for one writer flush
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#include <xinput.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "../inrec_core.h"
#include "../vpad.h"

using namespace vpad;

static int g_fails = 0;
#define CHECK(c, ...)                         \
    do {                                      \
        if (!(c)) {                           \
            ++g_fails;                        \
            printf("FAIL line %d: ", __LINE__); \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
        }                                     \
    } while (0)

static void Log(const char* fmt, ...) {
    char b[1200];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    printf("LOG %s\n", b);
}

static long long NowUs() {
    static const long long f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return q.QuadPart; }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (long long)((double)c.QuadPart * 1e6 / (double)f);
}

// ---- unit ----
static int Unit() {
    CHECK(TagFrom(false, true, 0, false, 0) == kTagUnknown, "no GameMain = unknown");
    CHECK(TagFrom(true, true, 0, false, 0) == kTagField, "field");
    CHECK(TagFrom(true, true, 1, false, 0) == kTagLoading, "loading wins over player");
    CHECK(TagFrom(true, true, 0, false, 1) == kTagMenu, "menu pause");
    CHECK(TagFrom(true, false, 0, true, 0) == kTagPaused, "paused");
    CHECK(TagFrom(true, true, 0, false, -1) == kTagUnknown, "menu pause unknown and not field");
    CHECK(!strcmp(TagName(kTagField), "field") && !strcmp(TagName(kTagMenu), "menu") && !strcmp(TagName(99), "unknown"), "names");

    static Recorder r;  // 400 KB: not on the stack
    Pad a;
    a.buttons = 0x1000;
    CHECK(r.Offer(10, 1, true, Pad{}, kTagField), "first read recorded");
    CHECK(!r.Offer(11, 1, true, Pad{}, kTagField), "same read again not recorded");
    CHECK(r.Offer(12, 2, true, a, kTagField), "button change recorded");
    CHECK(r.Offer(13, 2, true, a, kTagMenu), "tag change recorded");
    CHECK(r.Offer(14, 3, false, a, kTagMenu), "disconnect recorded");
    CHECK(!r.Offer(15, 3, false, Pad{}, kTagMenu), "disconnected again (stale pad bytes) not recorded");
    CHECK(r.Offer(16, 4, true, Pad{}, kTagMenu), "reconnect neutral recorded");
    RecEvent ev[16];
    CHECK(r.Drain(ev, 16) == 5 && r.Pending() == 0, "drain 5");
    CHECK(ev[0].us == 10 && ev[1].pad == a && ev[2].tag == kTagMenu && !ev[3].connected && ev[3].pad == Pad{} && ev[4].connected,
          "event order / contents");
    CHECK(r.Reads() == 7, "reads %llu", (unsigned long long)r.Reads());

    // ring full: drops are counted, nothing is overwritten, the first change after a drain is recorded
    static Recorder f;
    Pad q;
    int pushed = 0;
    for (int i = 0; i < Recorder::kCap + 10; ++i) {
        q.lx = (int16_t)(i & 0x7FFF);
        q.ly = (int16_t)(i >> 15);
        pushed += f.Offer(i, 0, true, q, kTagField);
    }
    CHECK(pushed == Recorder::kCap && f.Dropped() == 10, "ring full: pushed %d dropped %llu", pushed, (unsigned long long)f.Dropped());
    static RecEvent big[Recorder::kCap];
    CHECK(f.Drain(big, Recorder::kCap) == Recorder::kCap && big[0].us == 0 && big[Recorder::kCap - 1].us == Recorder::kCap - 1,
          "oldest kept, in order");
    q.lx = 1234;
    CHECK(f.Offer(999999, 0, true, q, kTagField), "change after drain recorded");

    // #170464 game lines: vitals sanity, change gate, JSON + state formats
    {
        GameSnap g;
        SetVitals(&g, 500, 1000, 80.4f, 100.0f);
        CHECK(g.vitals && g.hp == 500 && g.hpMax == 1000, "vitals set");
        GameSnap bad;
        SetVitals(&bad, 1200, 1000, 50, 100);
        CHECK(!bad.vitals, "hp above max = no vitals");
        SetVitals(&bad, 10, 0, 50, 100);
        CHECK(!bad.vitals, "max 0 = no vitals");
        SetVitals(&bad, 10, 100, 50, 0);
        CHECK(!bad.vitals, "ki max 0 = no vitals");
        g.missionOk = true, g.mission = 0x1CBC;
        SnapGate gate;
        CHECK(gate.Changed(g, 0), "first snapshot written");
        CHECK(!gate.Changed(g, 50000), "same snapshot not written");
        GameSnap k = g;
        k.ki = 80.45f;
        CHECK(!gate.Changed(k, 100000), "Ki under 1 point not written");
        k.ki = 82.0f;
        CHECK(!gate.Changed(k, 100000), "Ki-only change within 250 ms not written");
        CHECK(gate.Changed(k, 300000), "Ki-only change after 250 ms written");
        GameSnap h = k;
        h.hp = 430;
        CHECK(gate.Changed(h, 310000), "HP change written at once (a hit)");
        GameSnap m = h;
        m.mission = 0x497;
        CHECK(gate.Changed(m, 320000), "mission change written at once");
        GameSnap gone = m;
        gone.vitals = false;
        CHECK(gate.Changed(gone, 330000), "player gone written");
        CHECK(!gate.Changed(gone, 900000), "still gone not written");
        char sb[300];
        CHECK(FormatSnap(sb, sizeof(sb), 1000000 + 2500, 99, h, 1000000) > 0 &&
                  !strcmp(sb, "{\"t\": 2.500, \"frame\": 99, \"game\": {\"mission\": 7356, \"hp\": [430, 1000], \"ki\": [82.0, 100.0]}}\n"),
              "game line: %s", sb);
        GameSnap none;
        CHECK(FormatSnap(sb, sizeof(sb), 5, 0, none, 0) > 0 &&
                  !strcmp(sb, "{\"t\": 0.005, \"frame\": 0, \"game\": {\"mission\": null, \"hp\": null, \"ki\": null}}\n"),
              "empty game line: %s", sb);
        CHECK(FormatSnap(sb, 30, 5, 0, h, 0) == 0, "game line short buffer -> 0");
        CHECK(FormatSnapState(sb, sizeof(sb), h) > 0 && !strcmp(sb, " hp=430/1000 ki=82.0/100.0 mission=0x1CBC"), "state: %s", sb);
        CHECK(FormatSnapState(sb, sizeof(sb), none) > 0 && !strcmp(sb, " hp=- ki=- mission=-"), "state none: %s", sb);
    }

    char b[300];
    RecEvent e;
    e.us = 1000000 + 12345;
    e.frame = 77;
    e.connected = true;
    e.pad.buttons = 0xF30F, e.pad.lt = 255, e.pad.rt = 1, e.pad.lx = -32768, e.pad.ly = 32767, e.pad.rx = -1, e.pad.ry = 0;
    e.tag = kTagLoading;
    FormatEvent(b, sizeof(b), e, 1000000);
    CHECK(!strcmp(b, "{\"t\": 12.345, \"frame\": 77, \"pad\": [62223, 255, 1, -32768, 32767, -1, 0], \"state\": \"loading\"}\n"), "line: %s", b);
    e.connected = false;
    e.us = 999000;  // before t0 (clamped)
    FormatEvent(b, sizeof(b), e, 1000000);
    CHECK(!strcmp(b, "{\"t\": 0.000, \"frame\": 77, \"pad\": null, \"state\": \"loading\"}\n"), "null line: %s", b);
    CHECK(FormatEvent(b, 20, e, 0) == 0, "short buffer -> 0");
    CHECK(FormatHeader(b, sizeof(b), "1.8.66", "2026-12-02T03:00:00") > 0 && strstr(b, "\"source\": \"testkit\"") &&
          strstr(b, "\"format\": \"nioh3-padrec\", \"version\": 1"), "header: %s", b);
    printf("UNIT %s\n", g_fails ? "FAILED" : "PASSED");
    return g_fails ? 1 : 0;
}

// ---- scripted ----
struct Seg {
    int ms;
    bool conn;
    Pad p;
};
static Seg g_script[96];
static int g_nScript = 0;
static long long g_t0 = 0;
static void Add(int ms, bool conn, uint16_t b, uint8_t lt = 0, uint8_t rt = 0, int16_t lx = 0, int16_t ly = 0, int16_t rx = 0, int16_t ry = 0) {
    Seg& s = g_script[g_nScript++];
    s.ms = ms, s.conn = conn;
    s.p.buttons = b, s.p.lt = lt, s.p.rt = rt, s.p.lx = lx, s.p.ly = ly, s.p.rx = rx, s.p.ry = ry;
}
static const Seg& ScriptAt(long long us) {
    const Seg* cur = &g_script[0];
    for (int i = 0; i < g_nScript; ++i)
        if ((long long)g_script[i].ms * 1000 <= us) cur = &g_script[i];
    return *cur;
}
static thread_local Seg t_last;  // what the fake returned on this thread's last slot-0 call
static DWORD WINAPI FakeXInput(DWORD idx, XINPUT_STATE* st) {
    if (idx != 0) return ERROR_DEVICE_NOT_CONNECTED;
    const Seg& s = ScriptAt(NowUs() - g_t0);
    t_last = s;
    memset(st, 0, sizeof(*st));
    if (!s.conn) {
        st->Gamepad.wButtons = 0x8000;  // stale bytes in a failed read must not be recorded
        return ERROR_DEVICE_NOT_CONNECTED;
    }
    st->dwPacketNumber = 1;
    XINPUT_GAMEPAD& g = st->Gamepad;
    g.wButtons = s.p.buttons, g.bLeftTrigger = s.p.lt, g.bRightTrigger = s.p.rt;
    g.sThumbLX = s.p.lx, g.sThumbLY = s.p.ly, g.sThumbRX = s.p.rx, g.sThumbRY = s.p.ry;
    return ERROR_SUCCESS;
}
using XI_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
static void* g_slot = (void*)&FakeXInput;

static int Scripted(const wchar_t* out, int mode) {
    Add(0, true, 0);
    Add(100, true, 0x1000);                // A
    Add(150, true, 0);
    Add(200, false, 0);                    // disconnected
    Add(260, true, 0);
    for (int i = 1; i <= 25; ++i) Add(300 + 8 * (i - 1), true, 0, 0, 0, (int16_t)(32767 * i / 25), (int16_t)(-32768 * i / 25));
    Add(520, true, 0x0100 | 0x0200 | 0x4000);  // LB+RB+X
    Add(600, true, 0);
    Add(650, true, 0x2000);                // B 40 ms (a 10 ms tap between two polls is not read by the game either)
    Add(690, true, 0);
    Add(695, true, 0x4000);                // X 3 ms: usually between polls (recorded only if the game read it)
    Add(698, true, 0);
    for (int i = 1; i <= 5; ++i) Add(700 + 20 * (i - 1), true, 0, (uint8_t)(50 * i), (uint8_t)(255 - 50 * i));
    Add(800, true, 0x0001, 0, 0, 0, 0, -32768, 32767);
    Add(860, true, 0);
    const int endMs = 950;
    setvbuf(stdout, nullptr, _IOFBF, 1 << 20);
    timeBeginPeriod(1);
    StartInfo si;
    si.log = &Log;
    si.version = "inrec-test";
    TestSetHost(si);
    if (!TestHookSlot(&g_slot, (uint8_t*)1, mode) || g_slot == (void*)&FakeXInput) {
        printf("FAIL hook not installed\n");
        return 1;
    }
    if (!TestStartRecord(out)) {
        printf("FAIL recorder not started\n");
        return 1;
    }
    g_t0 = NowUs();
    std::atomic<bool> stop{false};
    std::thread ctl;
    if (mode == 2) {
        ctl = std::thread([&] {
            char r[700];
            while (NowUs() - g_t0 < 380000) Sleep(1);
            TestExec("hold Y", r, sizeof(r));
            printf("CTL hold Y at %lld: %s\n", NowUs() - g_t0, r);
            while (NowUs() - g_t0 < 560000) Sleep(1);
            TestExec("release all", r, sizeof(r));
            printf("CTL release at %lld: %s\n", NowUs() - g_t0, r);
        });
    }
    unsigned frame = 0;
    while (NowUs() - g_t0 < (long long)endMs * 1000) {
        for (int k = 0; k < 5; ++k) {  // PadMgrUpdate: slot 0 several times per frame, with the other slots between
            XINPUT_STATE s{};
            const DWORD r = reinterpret_cast<XI_t>(g_slot)(0, &s);
            const long long us = NowUs();
            const Seg real = t_last;
            const XINPUT_GAMEPAD& g = s.Gamepad;
            Pad got;
            got.buttons = g.wButtons, got.lt = g.bLeftTrigger, got.rt = g.bRightTrigger;
            got.lx = g.sThumbLX, got.ly = g.sThumbLY, got.rx = g.sThumbRX, got.ry = g.sThumbRY;
            const Pad want = real.conn ? real.p : Pad{};
            const int virt = (r == ERROR_SUCCESS && got != want) ? 1 : 0;
            printf("R %lld %d %d %04X %u %u %d %d %d %d\n", us, virt, real.conn ? 1 : 0, want.buttons, want.lt, want.rt, want.lx, want.ly,
                   want.rx, want.ry);
            XINPUT_STATE o{};
            reinterpret_cast<XI_t>(g_slot)(1, &o);
        }
        ++frame;
        Sleep(16);
    }
    if (ctl.joinable()) ctl.join();
    Sleep(200);  // the writer flushes every 50 ms
    printf("RECORDING %d\nDONE\n", TestRecording() ? 1 : 0);
    fflush(stdout);
    ExitProcess(0);
}

// ---- start: the real Hook + Arm on this exe's own import ----
static int StartReal(const wchar_t* ini) {
    setvbuf(stdout, nullptr, _IOFBF, 1 << 16);
    wchar_t pipe[64];
    swprintf_s(pipe, L"\\\\.\\pipe\\nioh3vpad_inrec_%lu", GetCurrentProcessId());
    StartInfo si;
    si.log = &Log;
    si.iniPath = ini;
    si.base = (uint8_t*)GetModuleHandleW(nullptr);
    si.knownBuild = false;
    si.version = "inrec-test";
    si.pipeName = pipe;
    if (Hook(si) == 1) Arm(si);  // as testkit.cpp does
    int ok = 0;
    for (int i = 0; i < 30; ++i) {
        XINPUT_STATE s{};
        ok += XInputGetState(0, &s) == ERROR_SUCCESS;
        Sleep(5);
    }
    Sleep(200);
    printf("READS 30 connected %d\nRECORDING %d\nDONE\n", ok, TestRecording() ? 1 : 0);
    fflush(stdout);
    ExitProcess(0);
}

int wmain(int argc, wchar_t** argv) {
    if (argc >= 2 && !wcscmp(argv[1], L"unit")) return Unit();
    if (argc >= 4 && !wcscmp(argv[1], L"scripted")) return Scripted(argv[2], _wtoi(argv[3]));
    if (argc >= 3 && !wcscmp(argv[1], L"start")) return StartReal(argv[2]);
    printf("usage: inrec_harness unit | scripted <out.jsonl> <0|2> | start <ini>\n");
    return 2;
}
