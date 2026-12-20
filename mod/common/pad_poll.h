// common/pad_poll.h (was style_meter/style_padpoll.h; shared pad snapshot, rule 12). #169692 [StyleMeter] PadPollFast: one XInput snapshot per style meter tick (SmFeed), empty slots re-asked every SM_PAD_REPROBE_MS.
// Pure logic (the XInputGetState pointer and the clock are passed in) so tests/pad_poll_test.c runs it without a pad.
// Why: on Windows xinput1_4 re-enumerates devices for an empty slot on every call (cfgmgr32 + DeviceIoControl). Main PC profile #10662
// has 7.1% of KIDSTaskScheduler0 (the frame-step thread [App]Game waits on) in NtDeviceIoControlFile = ~0.7 ms/frame at 98 fps.
#pragma once
#include <stdint.h>
#include <string.h>
#define SM_PAD_REPROBE_MS 2000u  // the game's own pad scan re-probes empty slots every 2 s too
typedef DWORD (WINAPI *SmXgsFn)(DWORD, void*);
typedef struct {
    uint32_t seq;            // tick the snapshot belongs to
    uint8_t st[4][16];       // XINPUT_STATE: packet, wButtons +4, LT +6, RT +7
    int ok[4];               // slot answered this tick
    int emptyHave[4]; DWORD emptyT[4];  // slot was empty at emptyT (GetTickCount)
} SmPadPoll;
static void SmPadPollInit(SmPadPoll* p) { memset(p, 0, sizeof *p); p->seq = 0xFFFFFFFFu; }
// Reads the pads at most once per seq. Returns the number of XInputGetState calls made (0 = snapshot reused).
static int SmPadPollTick(SmPadPoll* p, uint32_t seq, DWORD now, SmXgsFn xgs) {
    if (p->seq == seq) return 0;
    p->seq = seq; int calls = 0;
    for (DWORD i = 0; i < 4; ++i) {
        if (p->emptyHave[i] && now - p->emptyT[i] < SM_PAD_REPROBE_MS) { p->ok[i] = 0; continue; }
        memset(p->st[i], 0, sizeof p->st[i]); p->ok[i] = xgs(i, p->st[i]) == 0; ++calls;
        if (p->ok[i]) p->emptyHave[i] = 0; else { p->emptyHave[i] = 1; p->emptyT[i] = now; }
    }
    return calls;
}
// SmPadNow's pick: the first answering pad with input, else the first answering pad.
static void SmPadPick(const SmPadPoll* p, uint16_t* b, uint8_t* lt, uint8_t* rt) {
    *b = 0; *lt = *rt = 0;
    for (int i = 0; i < 4; ++i) { if (!p->ok[i]) continue; const uint8_t* st = p->st[i];
        const uint16_t bb = (uint16_t)(st[4] | st[5] << 8); const int in = bb || st[6] > 64 || st[7] > 64;
        if (in || !*b) { *b = bb; *lt = st[6]; *rt = st[7]; } if (in) return; }
}
// SmInputNow's pads: every answering pad OR'd, the larger trigger values.
static void SmPadOr(const SmPadPoll* p, uint16_t* b, uint8_t* lt, uint8_t* rt) {
    *b = 0; *lt = *rt = 0;
    for (int i = 0; i < 4; ++i) { if (!p->ok[i]) continue; const uint8_t* st = p->st[i];
        *b |= (uint16_t)(st[4] | st[5] << 8); if (st[6] > *lt) *lt = st[6]; if (st[7] > *rt) *rt = st[7]; }
}
