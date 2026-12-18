// #169692 [StyleMeter] PadPollFast: style_padpoll.h against a fake XInputGetState (no pad, no game).
// Checks: one read per slot per tick at most, empty slots re-asked only every 2 s, a pad plugged into an empty slot is seen within 2 s,
// and SmPadPick / SmPadOr give exactly what the old per-call reads (SmPadNow / SmInputNow loops) gave for the same pad states.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
#include "../../style_meter/style_padpoll.h"
static int g_conn[4]; static uint8_t g_state[4][16]; static int g_calls[4];
static DWORD WINAPI FakeXgs(DWORD i, void* st) {
    ++g_calls[i]; if (!g_conn[i]) return ERROR_DEVICE_NOT_CONNECTED;
    memcpy(st, g_state[i], 16); return 0;
}
static int Calls(void) { return g_calls[0] + g_calls[1] + g_calls[2] + g_calls[3]; }
// the old code, verbatim loops (style_meter_game.h SmPadNow / SmInputNow pad part before #169692)
static void OldPadNow(uint16_t* b, uint8_t* lt, uint8_t* rt) {
    *b = 0; *lt = *rt = 0;
    for (DWORD i = 0; i < 4; ++i) { uint8_t st[16] = {0}; if (FakeXgs(i, st) != 0) continue;
        const uint16_t bb = *(uint16_t*)(st + 4); if (bb || st[6] > 64 || st[7] > 64 || !*b) { *b = bb; *lt = st[6]; *rt = st[7]; } if (bb || st[6] > 64 || st[7] > 64) return; }
}
static void OldPadOr(uint16_t* b, uint8_t* lt, uint8_t* rt) {
    *b = 0; *lt = *rt = 0;
    for (DWORD i = 0; i < 4; ++i) { uint8_t st[16] = {0}; if (FakeXgs(i, st) != 0) continue;
        *b |= *(uint16_t*)(st + 4); if (st[6] > *lt) *lt = st[6]; if (st[7] > *rt) *rt = st[7]; }
}
static uint32_t rng = 12345;
static uint32_t Rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }
int main(void) {
    SmPadPoll p; SmPadPollInit(&p);
    // 1) slot 0 connected, 1-3 empty: first tick reads 4, then 1 per tick until 2 s pass, then 4 again
    g_conn[0] = 1; g_state[0][4] = 0x00; g_state[0][5] = 0x10;  // A
    DWORD now = 1000; uint32_t seq = 0;
    assert(SmPadPollTick(&p, ++seq, now, FakeXgs) == 4);
    assert(SmPadPollTick(&p, seq, now, FakeXgs) == 0);  // same tick: snapshot reused
    int ticks = 0, before = Calls();
    for (now = 1010; now < 1000 + SM_PAD_REPROBE_MS; now += 10) { assert(SmPadPollTick(&p, ++seq, now, FakeXgs) == 1); ++ticks; }
    assert(Calls() - before == ticks);
    assert(SmPadPollTick(&p, ++seq, 1000 + SM_PAD_REPROBE_MS, FakeXgs) == 4);  // re-probe
    // 2) hot-plug into slot 2: seen at the next re-probe, within 2 s
    g_conn[2] = 1; g_state[2][6] = 200;  // LT held
    DWORD plug = 1000 + SM_PAD_REPROBE_MS + 5; int seenAt = -1;
    for (now = plug; now <= plug + SM_PAD_REPROBE_MS; now += 10) { SmPadPollTick(&p, ++seq, now, FakeXgs); if (p.ok[2]) { seenAt = (int)(now - plug); break; } }
    assert(seenAt >= 0 && seenAt <= (int)SM_PAD_REPROBE_MS);
    // unplug slot 0: noticed on the very next tick (connected slots are read every tick)
    g_conn[0] = 0; SmPadPollTick(&p, ++seq, now + 10, FakeXgs); assert(!p.ok[0]);
    // 3) same values as the old reads for random pad states (all slots polled: fresh state each round)
    for (int r = 0; r < 20000; ++r) {
        for (int i = 0; i < 4; ++i) { g_conn[i] = (Rnd() & 3) != 0; memset(g_state[i], 0, 16);
            if (Rnd() & 1) { const uint16_t bb = (uint16_t)(Rnd() & ((Rnd() & 1) ? 0xFFFF : 0)); g_state[i][4] = (uint8_t)bb; g_state[i][5] = (uint8_t)(bb >> 8); }
            g_state[i][6] = (uint8_t)((Rnd() & 1) ? Rnd() : 0); g_state[i][7] = (uint8_t)((Rnd() & 1) ? Rnd() : 0); g_state[i][0] = (uint8_t)Rnd(); }
        SmPadPoll q; SmPadPollInit(&q); SmPadPollTick(&q, 1, 5000, FakeXgs);
        uint16_t b1, b2; uint8_t l1, l2, t1, t2;
        OldPadNow(&b1, &l1, &t1); SmPadPick(&q, &b2, &l2, &t2); assert(b1 == b2 && l1 == l2 && t1 == t2);
        OldPadOr(&b1, &l1, &t1); SmPadOr(&q, &b2, &l2, &t2); assert(b1 == b2 && l1 == l2 && t1 == t2);
    }
    // 4) no pad at all: after the first tick, zero reads until the 2 s re-probe
    memset(g_conn, 0, sizeof g_conn); SmPadPoll z; SmPadPollInit(&z);
    assert(SmPadPollTick(&z, 1, 100, FakeXgs) == 4);
    for (uint32_t s = 2; s < 150; ++s) assert(SmPadPollTick(&z, s, 100 + s * 10, FakeXgs) == 0);
    printf("style_padpoll_test: OK (%d ticks at 1 read, hot-plug seen after %d ms)\n", ticks, seenAt);
    return 0;
}
