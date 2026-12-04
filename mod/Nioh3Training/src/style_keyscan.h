// #169769/#169882 [StyleMeter] KeyScanFast: the APM key scan (SmInputNow: GetAsyncKeyState on 251 virtual keys every style meter tick,
// ~0.18 ms per frame on KIDSTaskScheduler0 in Main PC profile #10662) runs only when a key or mouse button can have gone down or up.
// Gate = key / button event counter (seq) kept by a WH_GETMESSAGE hook on the game window's thread (style_meter_game.h SmKeyMsgProc):
// WM_KEYDOWN/UP, WM_SYSKEYDOWN/UP, mouse button down/up/dblclk, WM_INPUT keyboard or mouse-button. Mouse moves, wheel and synthetic
// mouse jiggles do not count. #169882: the first gate (GetLastInputInfo) changed on every mouse move and on the fleet tools' synthetic
// input (Main PC idle = 0 ms always), so scans = ticks in game (#169867, 2977-3138 per 30 s).
// Bound: a full scan at least every SM_KEY_VERIFY_MS even with no event; if it finds a different key state while seq did not move,
// that is a miss (an input path the hook does not see), counted for the log. Pure logic (all calls passed in) for tests/style_keyscan_test.c.
#pragma once
#include <stdint.h>
#include <string.h>
#define SM_KEY_VERIFY_MS 1000u
typedef SHORT (WINAPI *SmGaksFn)(int);
typedef struct {
    int have;           // keys[] is a real scan (game window in front at that time)
    LONG seq;           // event counter read just before that scan
    DWORD scanT;        // GetTickCount at that scan
    unsigned misses;    // verify scans that found a change with no counted event
    uint32_t keys[8];   // bit vk: held (0x8000)
} SmKeyScan;
static inline void SmKeyScanInit(SmKeyScan* s) { memset(s, 0, sizeof *s); }
// The old loop, verbatim: every vk 0x01..0xFE but the generic Shift / Ctrl / Alt. Returns the number of calls.
static inline int SmKeyScanAll(uint32_t keys[8], SmGaksFn gaks) {
    int n = 0; for (int i = 0; i < 8; ++i) keys[i] = 0;
    for (int vk = 0x01; vk <= 0xFE; ++vk) {
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;
        ++n; if (gaks(vk) & 0x8000) keys[vk >> 5] |= 1u << (vk & 31);
    }
    return n;
}
// front = game window in front (else no keys, like the old code); seq = event counter read now; gate = 0: scan every tick (hook not
// installed). now = GetTickCount. keys = this tick's held keys. Returns the GetAsyncKeyState calls made (0 = last scan reused).
static inline int SmKeyScanTick(SmKeyScan* s, int front, int gate, LONG seq, DWORD now, SmGaksFn gaks, uint32_t keys[8]) {
    if (!front) { s->have = 0; for (int i = 0; i < 8; ++i) keys[i] = 0; return 0; }
    if (gate && s->have && seq == s->seq && now - s->scanT < SM_KEY_VERIFY_MS) { memcpy(keys, s->keys, sizeof s->keys); return 0; }
    uint32_t prev[8]; memcpy(prev, s->keys, sizeof prev); const int verify = gate && s->have && seq == s->seq;
    const int n = SmKeyScanAll(s->keys, gaks); s->have = 1; s->seq = seq; s->scanT = now;
    if (verify && memcmp(prev, s->keys, sizeof prev)) ++s->misses;
    memcpy(keys, s->keys, sizeof s->keys); return n;
}
// Which window messages count as a key / button event (WM_INPUT is decided by the caller from the raw input header).
static inline int SmKeyMsgCounts(UINT m) {
    return m == WM_KEYDOWN || m == WM_KEYUP || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP
        || (m >= WM_LBUTTONDOWN && m <= WM_MBUTTONDBLCLK) || (m >= WM_XBUTTONDOWN && m <= WM_XBUTTONDBLCLK);
}
