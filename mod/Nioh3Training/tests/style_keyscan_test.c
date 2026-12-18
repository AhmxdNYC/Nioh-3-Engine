// #169769/#169882 [StyleMeter] KeyScanFast: style_keyscan.h against a fake keyboard + fake key / button event counter (no game).
// Checks: same held-key bitmap as the old 251-key loop on every tick of a random input stream (presses, releases, mouse moves, wheel,
// synthetic mouse jiggles, idle, alt-tab), scans only after key / button events (+1 per second), and the #169867 failing case:
// a mouse move or synthetic input every tick (GetLastInputInfo idle = 0 ms) must not cause a scan per tick.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../style_meter/style_keyscan.h"
static uint8_t g_down[256]; static long g_calls;
static SHORT WINAPI FakeGaks(int vk) { ++g_calls; return g_down[vk & 255] ? (SHORT)(-0x7FFF - 1) : 0; }
static uint32_t rng = 777;
static uint32_t Rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }
static void Old(uint32_t keys[8]) {  // style_meter_game.h SmInputNow key part before #169769
    for (int i = 0; i < 8; ++i) keys[i] = 0;
    for (int vk = 0x01; vk <= 0xFE; ++vk) {
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
        if (FakeGaks(vk) & 0x8000) keys[vk >> 5] |= 1u << (vk & 31);
    }
}
#define HELD(b, vk) ((b)[(vk) >> 5] >> ((vk) & 31) & 1)
int main(void) {
    SmKeyScan s; SmKeyScanInit(&s); uint32_t a[8], b[8]; LONG seq = 0;
    // message filter: key / button transitions count; move, wheel, char do not
    assert(SmKeyMsgCounts(WM_KEYDOWN) && SmKeyMsgCounts(WM_KEYUP) && SmKeyMsgCounts(WM_SYSKEYDOWN) && SmKeyMsgCounts(WM_SYSKEYUP));
    assert(SmKeyMsgCounts(WM_LBUTTONDOWN) && SmKeyMsgCounts(WM_RBUTTONUP) && SmKeyMsgCounts(WM_MBUTTONDBLCLK) && SmKeyMsgCounts(WM_XBUTTONUP));
    assert(!SmKeyMsgCounts(WM_MOUSEMOVE) && !SmKeyMsgCounts(WM_MOUSEWHEEL) && !SmKeyMsgCounts(WM_MOUSEHWHEEL) && !SmKeyMsgCounts(WM_CHAR));
    // 1) idle: one scan, then one per SM_KEY_VERIFY_MS only
    DWORD now = 100000;
    assert(SmKeyScanTick(&s, 1, 1, seq, now, FakeGaks, b) == 251);
    long scans = 0;
    for (int t = 0; t < 3000; ++t) { now += 10; scans += SmKeyScanTick(&s, 1, 1, seq, now, FakeGaks, b) != 0; }  // 30 s
    assert(scans >= 29 && scans <= 31);
    // 2) #169867 failing case: mouse moves / synthetic input every tick (the old GetLastInputInfo stamp changed every tick, scans = ticks).
    //    They never touch seq, so 30 s of it = the verify scans only.
    scans = 0; for (int t = 0; t < 3000; ++t) { now += 10; scans += SmKeyScanTick(&s, 1, 1, seq, now, FakeGaks, b) != 0; }
    assert(scans <= 31);
    // 3) a key held with no new events: still reported held every tick, one scan for the press
    g_down['W'] = 1; ++seq; now += 10;
    assert(SmKeyScanTick(&s, 1, 1, seq, now, FakeGaks, b) == 251 && HELD(b, 'W'));
    scans = 0; long ticks = 0;
    for (int t = 0; t < 500; ++t) { now += 10; ++ticks; scans += SmKeyScanTick(&s, 1, 1, seq, now, FakeGaks, b) != 0; assert(HELD(b, 'W')); }
    assert(scans <= 5 && s.misses == 0);
    // 4) release seen on the next tick
    g_down['W'] = 0; ++seq; now += 10; SmKeyScanTick(&s, 1, 1, seq, now, FakeGaks, b); assert(!HELD(b, 'W'));
    // 5) an input path the hook does not see: caught by the verify scan within 1 s and counted as a miss
    g_down[VK_SPACE] = 1; int seen = 0;
    for (int t = 0; t < 101 && !seen; ++t) { now += 10; SmKeyScanTick(&s, 1, 1, seq, now, FakeGaks, b); seen = HELD(b, VK_SPACE); }
    assert(seen && s.misses == 1); g_down[VK_SPACE] = 0; ++seq;
    // 6) no hook (gate 0): every tick scans, like the old code
    for (int t = 0; t < 10; ++t) { now += 10; assert(SmKeyScanTick(&s, 1, 0, seq, now, FakeGaks, b) == 251); }
    // 7) random stream vs the old loop, every tick
    SmKeyScanInit(&s); memset(g_down, 0, sizeof g_down); long fast = 0, old = 0, n = 0, ev = 0;
    for (int t = 0; t < 300000; ++t) {
        now += 1 + Rnd() % 20;
        const uint32_t r = Rnd() % 100; int front = 1;
        if (r < 3) { g_down[1 + Rnd() % 254] ^= 1; ++seq; ++ev; }   // key / button down or up (hook sees the message)
        // r 3..60: mouse move / wheel / synthetic jiggle: no key change, seq untouched
        if ((Rnd() % 500) == 0) front = 0;                          // alt-tab tick
        long c0 = g_calls; SmKeyScanTick(&s, front, 1, seq, now, FakeGaks, b); fast += g_calls - c0;
        if (!front) { for (int i = 0; i < 8; ++i) assert(b[i] == 0); continue; }
        c0 = g_calls; Old(a); old += g_calls - c0; ++n;
        assert(!memcmp(a, b, sizeof a));
    }
    assert(s.misses == 0);
    printf("style_keyscan_test: OK (held key: %ld scans in %ld ticks; random stream %ld ticks, %ld key events: %.1f calls/tick vs old %.1f)\n",
        scans, ticks, n, ev, (double)fast / n, (double)old / n);
    return 0;
}
