// padscan_harness.cpp - X1 (the game asks XInput only for slots with a pad), with the real perf/padslots.cpp and common/pad_search.h.
//   scan FILE    the game's own active-pad scan, stock and patched: the same result, pad state and active slot for every set of pads
//   plug ...     a stand-in XInput and a game that polls 120 times a second: pads plugged in, unplugged, swapped, asleep, awake, late (Steam
//                Input) and without a device report (Remote Play); how long each takes, and that the game never asks an empty slot
//   stuck / nowatch / foreign / boot    in doubt every call of the game goes through, as without X1
//   real         Windows itself takes the request for device reports on this PC
// Built and run by run_padscan_harness.py, which supplies the code bytes. Not a game test.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>

#include "../../shared/ef/padslots.h"

namespace {
constexpr size_t kCode = 0x122, kScan = 0x2B, kActive = 0xF8, kCookie = 0x0F, kCookieCheck = 0x10B;
constexpr size_t kMask[3] = {0x39, 0x46, 0x60};
constexpr size_t kConnected = 0x69850, kActiveSlot = 0x69B20, kMgr = 0x6A000;
struct Pad { uint32_t packet; uint16_t buttons; uint8_t lt, rt; int16_t stick[4]; };
static_assert(sizeof(Pad) == 16, "XINPUT_STATE");
using Scan = bool (*)(uint8_t* mgr, Pad* out);

Pad g_pad[4];
bool g_there[4];
int g_calls, g_emptyCalls;
DWORD WINAPI FakeGetState(DWORD slot, Pad* out) {
    ++g_calls;
    if (slot > 3 || !g_there[slot]) { ++g_emptyCalls; return ERROR_DEVICE_NOT_CONNECTED; }
    *out = g_pad[slot];
    return 0;
}
void* g_iat = (void*)&FakeGetState;

// The code with everything it points at behind it: [cookie][cookie check: ret][import][masks][thunk]
Scan Load(const std::vector<uint8_t>& blob, bool patched) {
    uint8_t* m = (uint8_t*)VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!m) exit(2);
    memcpy(m, blob.data(), kCode);
    auto rel = [&](size_t at, const uint8_t* to, size_t len) { const int32_t d = (int32_t)(to - (m + at + len)); memcpy(m + at + len - 4, &d, 4); };
    uint8_t* data = m + 0x1000;
    memset(data, 0x5A, 8);
    data[0x10] = 0xC3;
    memcpy(data + 0x20, &g_iat, 8);
    memcpy(data + 0x30, blob.data() + kCode, 48);
    rel(kCookie, data, 7);
    rel(kCookieCheck, data + 0x10, 5);
    for (int i = 0; i < 3; ++i) rel(kMask[i], data + 0x30 + 16 * i, 8);
    if (!patched) {
        rel(kScan, data + 0x20, 6);
        rel(kActive, data + 0x20, 6);
        return (Scan)m;
    }
    const void* cave = (const void*)&hookPadRead;
    memcpy(data + 0x80, "\xFF\x25\0\0\0\0", 6);
    memcpy(data + 0x86, &cave, 8);
    for (size_t at : {kScan, kActive}) {
        m[at] = 0x90; m[at + 1] = 0xE8;
        rel(at, data + 0x80, 6);
    }
    return (Scan)m;
}
// ---- pads that come and go ----
DWORD g_game;                             // the game's pad thread
std::atomic<bool> g_in[4];                // a pad is in this slot
bool g_seen[4];                           // ... and XInput has seen it: it searches at most once a second, when an empty slot is asked
ULONGLONG g_searched;
SRWLOCK g_xinput = SRWLOCK_INIT;
std::atomic<int> g_gameEmpty, g_searchCalls, g_hang;
DWORD WINAPI Plugged(DWORD slot, void* out) {
    if (GetCurrentThreadId() != g_game) {
        ++g_searchCalls;
        while (g_hang) Sleep(5);
    }
    AcquireSRWLockExclusive(&g_xinput);
    if (!g_in[slot]) g_seen[slot] = false;
    if (!g_seen[slot]) {
        if (GetCurrentThreadId() == g_game && !g_in[slot]) ++g_gameEmpty;
        if (GetTickCount64() - g_searched >= 1000) {
            Sleep(6);
            for (int i = 0; i < 4; ++i) g_seen[i] = g_in[i];
            g_searched = GetTickCount64();
        }
    }
    const bool there = g_seen[slot];
    ReleaseSRWLockExclusive(&g_xinput);
    if (!there) return ERROR_DEVICE_NOT_CONNECTED;
    memset(out, 0, 16);
    return 0;
}
void* g_plugIat = (void*)&Plugged;
bool NoReports(padsearch::Search*) { return true; }  // the test reports the devices itself
int g_bad;
void Check(bool ok, const char* what) { printf("%s %s\n", ok ? "  ok    " : "  FAILED", what); g_bad += !ok; }

struct Game {  // PadPollDevices and the active-pad scan, 120 times a second; its own search every 2 s
    std::vector<uint8_t> mem = std::vector<uint8_t>(kMgr);
    uint8_t* mgr = mem.data();
    uint8_t& Has(int i) { return mgr[kConnected + i * 0x14]; }
    ULONGLONG last = GetTickCount64();
    int frames = 0;
    void Frame() {
        float& timer = *(float*)(mgr + 0x698A0);
        uint8_t st[16];
        const ULONGLONG now = GetTickCount64();
        timer += (now - last) / 1000.0f;
        last = now;
        ++frames;
        if (timer >= 2.0f) {
            for (int i = 0; i < 4; ++i) if (!hookPadRead(i, st)) Has(i) = 1;
            timer = 0;
        }
        for (int i = 0; i < 4; ++i) if (Has(i) && Plugged(i, st)) Has(i) = 0;  // not one of our places
        for (int i = 0; i < 4; ++i) hookPadRead(i, st);
        hookPadRead(0, st);
        Sleep(8);
    }
    void Run(DWORD ms) { for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < ms;) Frame(); }
    int Until(int slot, bool there, DWORD max) {  // ms until the game has it so; -1 = not in time
        const ULONGLONG t = GetTickCount64();
        while ((Has(slot) != 0) != there) { if (GetTickCount64() - t > max) return -1; Frame(); }
        return (int)(GetTickCount64() - t);
    }
};
int Plug(const char* mode) {
    Game g;
    auto& s = padslots::SearchForTest();
    x1_pmgr = (uint64_t)&g.mgr;
    x1_iat = (uint64_t)&g_plugIat;
    x1_enable = 1;
    g_game = GetCurrentThreadId();
    if (!strcmp(mode, "real")) {
        Check(s.watch(&s), "Windows reports devices to us (CM_Register_Notification)");
        return g_bad;
    }
    s.watch = &NoReports;
    padslots::settleMs = 300;
    if (!strcmp(mode, "boot")) {  // a pad only the hook chain shows (a virtual one) must be found by the game itself
        padslots::settleMs = 3000;
        Check(padslots::Start(&Plugged), "search thread runs");
        g.Run(2300);
        Check(g_gameEmpty >= 5 * g.frames && !x1_skip, "start: every slot is asked by the game itself");
        g.Run(1200);
        Check(x1_skip > 0, "after the start: no longer");
        return g_bad;
    }
    if (!strcmp(mode, "nowatch") || !strcmp(mode, "foreign")) {
        void* page = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        const bool foreign = !strcmp(mode, "foreign");
        if (foreign) {  // jmp [rip]: the same function behind a hook that is in no module we know
            memcpy(page, "\xFF\x25\0\0\0\0", 6);
            memcpy((uint8_t*)page + 6, &g_plugIat, 8);
            g_plugIat = page;
        } else s.watch = [](padsearch::Search*) { return false; };
        Check(padslots::Start(&Plugged) == foreign, foreign ? "search thread runs" : "no device reports: no search thread");
        g.Run(700);
        Check(!x1_skip && g_gameEmpty >= 5 * g.frames, "every call of the game goes through");
        g_in[2] = true;
        const int ms = g.Until(2, true, 3300);
        printf("          a pad plugged in: %d ms\n", ms);
        Check(ms >= 0, "a pad plugged in is found by the game itself");
        return g_bad;
    }
    Check(padslots::Start(&Plugged), "search thread runs");
    g.Run(1500);
    if (!strcmp(mode, "stuck")) {
        Check(x1_skip > 0, "at first the empty slots are not asked");
        s.times.stale = 1000;
        g_hang = 1;
        g.Run(2300);
        g_gameEmpty = 0;
        const uint32_t skip = x1_skip;
        g.Run(400);
        Check(g_gameEmpty > 50 && x1_skip == skip, "the search hangs in Windows: the game asks itself again");
        g_hang = 0;
        g.Run(1500);
        g_gameEmpty = 0;
        g.Run(300);
        Check(!g_gameEmpty, "it answers again: the game no longer asks");
        return g_bad;
    }
    // the player's cases. event = Windows reports the device
    g_gameEmpty = 0;
    int worst = 0;
    auto in = [&](int slot, bool event, DWORD late, DWORD max, const char* what) {
        if (event) s.DeviceChanged();
        g.Run(late);
        g_in[slot] = true;
        const int ms = g.Until(slot, true, max);
        printf("          %5d ms  %s\n", ms, what);
        if (ms > worst) worst = ms;
        Check(ms >= 0, what);
    };
    auto out = [&](int slot, bool event, const char* what) {
        g_in[slot] = false;
        if (event) s.DeviceChanged();
        g_gameEmpty = 0;
        const int ms = g.Until(slot, false, 100);
        Check(ms >= 0 && ms < 50 && g_gameEmpty <= 1, what);  // the read that failed is the one that tells
        g_gameEmpty = 0;
    };
    g.Run(1000);
    Check(!g_gameEmpty, "started without a pad: the game asks for no empty slot");
    in(0, true, 0, 2000, "no pad, one is plugged in");
    g_gameEmpty = 0;
    g.Run(2500);
    Check(!g_gameEmpty && g.Has(0), "one pad in use: the game asks for no empty slot");
    out(0, true, "it is unplugged: gone at once");
    g.Run(1500);
    in(0, true, 0, 2000, "the same pad again");
    out(0, false, "the pad falls asleep, no report");
    g.Run(2500);
    in(0, false, 0, 2000, "it wakes up, no report");
    in(1, true, 0, 2000, "a second pad next to the first");
    out(0, true, "swapped: the first one goes");
    g.Run(300);
    in(3, true, 0, 2000, "swapped: another one comes in another slot");
    out(1, true, "both go (1)");
    out(3, true, "both go (2)");
    in(0, true, 4000, 2000, "Steam Input: the slot comes 4 s after the device");
    out(0, true, "it goes");
    in(2, false, 0, 2000, "Steam Remote Play: a pad without a device report");
    Check(!g_gameEmpty, "in all that the game asked for no empty slot");
    s.times.after = 100;
    g.Run(200);
    in(0, false, 0, 11500, "a second one without a report, while the first is in use (every 10 s)");
    const int calls = g_searchCalls;
    Sleep(5000);                               // loading: the game reads no pads
    const int asleep = g_searchCalls - calls;
    Check(asleep <= 20, "nobody reads pads: the search sleeps");
    g_in[1] = true;
    g.Run(100);
    in(1, true, 0, 2000, "the game reads again");
    g_gameEmpty = 0;
    for (int i = 0; i < 40; ++i) {            // a loose cable
        const int k = i % 3;
        g_in[k] = !g_in[k];
        s.DeviceChanged();
        g.Run(60 + i * 7);
    }
    g.Run(2500);
    bool same = true;
    for (int i = 0; i < 4; ++i) same = same && (g.Has(i) != 0) == g_in[i];
    Check(same, "a loose cable: at the end the game has exactly the pads that are there");
    x1_enable = 0;
    g_gameEmpty = 0;
    g.Run(200);
    Check(g_gameEmpty > 10, "switched off in the menu: every call goes through");
    return g_bad;
}
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    if (strcmp(argv[1], "scan")) { const int bad = Plug(argv[1]); puts(bad ? "FAILED" : "ALL PASSED"); return bad ? 1 : 0; }
    if (argc < 3) return 2;
    std::ifstream f(argv[2], std::ios::binary);
    std::vector<uint8_t> blob((std::istreambuf_iterator<char>(f)), {});
    if (blob.size() != kCode + 48) return 2;
    const Scan stock = Load(blob, false), patched = Load(blob, true);
    std::vector<uint8_t> a(kMgr), b(kMgr);
    uint8_t* mgrB = b.data();
    x1_pmgr = (uint64_t)&mgrB;
    x1_iat = (uint64_t)&g_iat;
    // the search thread finds nothing: this is about the slots the game knows
    padslots::SearchForTest().watch = &NoReports;
    padslots::settleMs = 0;
    uint8_t none[16];
    x1_enable = 1;
    if (!padslots::Start([](DWORD, void*) -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; })) return 2;
    for (int i = 0; i < 200 && !x1_skip; ++i) { hookPadRead(0, none); Sleep(5); }
    std::mt19937 r(1);
    int fail = 0;
    long long stockCalls = 0, newCalls = 0, active = 0;
    auto expect = [&](bool ok, const char* what, int n) { if (!ok && fail++ < 10) printf("FAILED case %d: %s\n", n, what); };
    for (int n = 0; n < 200000; ++n) {
        const uint32_t there = n % 16, last = r() % 4;
        for (uint32_t i = 0; i < 4; ++i) {
            g_there[i] = there >> i & 1;
            Pad& p = g_pad[i];
            p = Pad{};
            p.packet = r();
            switch (r() % 8) {                         // most pads lie still, some are just inside or outside a dead zone
                case 0: p.buttons = (uint16_t)(1u << r() % 16); break;
                case 1: (r() % 2 ? p.lt : p.rt) = (uint8_t)(r() % 3); break;
                case 2: { const int k = r() % 4, z = (k < 2 ? 0x1EA9 : 0x21F1) - 1 + (int)(r() % 3); p.stick[k] = (int16_t)(r() % 2 ? z : -z); } break;
                default: break;
            }
            // the game's own poll has just run: a slot it knows is connected is; a slot that came back since the last search is not known yet
            a[kConnected + i * 0x14] = b[kConnected + i * 0x14] = g_there[i];
        }
        memcpy(a.data() + kActiveSlot, &last, 4);
        memcpy(b.data() + kActiveSlot, &last, 4);
        Pad pa{}, pb{};
        x1_enable = 1;
        g_calls = g_emptyCalls = 0;
        const bool ra = stock(a.data(), &pa);
        stockCalls += g_calls;
        g_calls = g_emptyCalls = 0;
        const bool rb = patched(b.data(), &pb);
        newCalls += g_calls;
        active += rb;
        expect(ra == rb, "result", n);
        expect(!memcmp(&pa, &pb, sizeof pa), "pad state", n);
        expect(a == b || !memcmp(a.data() + kConnected, b.data() + kConnected, kMgr - kConnected), "active slot", n);
        expect(!g_emptyCalls, "XInput was asked for an empty slot", n);
        if (!there) expect(!g_calls, "no pad: XInput was asked", n);
        // off, and no pad manager yet: every call goes through
        if (n % 64 == 0) {
            x1_enable = 0; g_calls = 0; g_emptyCalls = 0;
            stock(a.data(), &pa);
            const int want = g_calls;
            g_calls = 0;
            patched(b.data(), &pb);
            expect(g_calls == want, "off: not every call went through", n);
            x1_enable = 1; mgrB = nullptr; g_calls = 0;
            patched(b.data(), &pb);
            expect(g_calls == want, "no pad manager: not every call went through", n);
            mgrB = b.data();
        }
    }
    printf("200000 cases, %lld with a pad; XInput calls stock %lld, X1 %lld; skipped %u passed %u\n", active, stockCalls, newCalls, x1_skip, x1_pass);
    expect(x1_skip && x1_pass, "counters", -1);
    puts(fail ? "FAILED" : "ALL PASSED");
    return fail ? 1 : 0;
}
