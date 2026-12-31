// trips_tip_calc.h - the load tip page hook, the pure part (trips_tip.h; tests/trips_tip_test.c, tests/trips_tip_thunk_test.cpp).
// C and C++, no Windows calls: the code checks on the tip page's own code, and the bytes of the call-site thunk.
#ifndef N3_TRIPS_TIP_CALC_H
#define N3_TRIPS_TIP_CALC_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// TipPageConfirmCheck, whole: push rbx; sub rsp,20h; mov rbx,rcx; call ConfirmPressed; test al,al; je; call; test al,al; jne; call;
// test al,al; jne; call; mov rax,[rbx]; xor edx,edx; mov rcx,rbx; call [rax+38h]; mov al,1. The rel32 of its four E8 calls (bytes
// 10, 19, 28, 37 on) differ on every build and are not compared.
static const uint8_t kTtCheck[54] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0, 0, 0, 0, 0x84, 0xC0, 0x74, 0x26,
    0xE8, 0, 0, 0, 0, 0x84, 0xC0, 0x75, 0x1D, 0xE8, 0, 0, 0, 0, 0x84, 0xC0, 0x75, 0x14,
    0xE8, 0, 0, 0, 0, 0x48, 0x8B, 0x03, 0x33, 0xD2, 0x48, 0x8B, 0xCB, 0xFF, 0x50, 0x38, 0xB0, 0x01};
// TipPageLoadDoneTick head: push rbx; sub rsp,0B0h; cmp byte [rcx+71Bh],0
static const uint8_t kTtTick[16] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0xB0, 0, 0, 0, 0x80, 0xB9, 0x1B, 0x07, 0, 0, 0};
enum { TT_SITE_IN_CHECK = 9 };  // the patched call is the check's first one

static inline int TtRel32Byte(size_t i) { return (i >= 10 && i <= 13) || (i >= 19 && i <= 22) || (i >= 28 && i <= 31) || (i >= 37 && i <= 40); }
// 1 = the tip page's code is the game's own: check / tick = their code, checkAt = the check's address, callee = ConfirmPressed's.
static inline int TtStock(const uint8_t* check, uint64_t checkAt, const uint8_t* tick, uint64_t callee) {
    int32_t rel;
    size_t i;
    for (i = 0; i < sizeof kTtCheck; ++i)
        if (!TtRel32Byte(i) && check[i] != kTtCheck[i]) return 0;
    memcpy(&rel, check + TT_SITE_IN_CHECK + 1, 4);
    return checkAt + TT_SITE_IN_CHECK + 5 + (uint64_t)(int64_t)rel == callee && !memcmp(tick, kTtTick, sizeof kTtTick);
}

// ---- the thunk page: code at 0, then the player's switch (one byte), the answered counter (int32) and the unwind entry
enum { TT_SWITCH = 0x300, TT_COUNT = 0x304, TT_UNWIND = 0x380, TT_PAGE = 0x1000 };
// Version 1, prolog 7, two unwind slots: UWOP_ALLOC_LARGE, C8 / 8.
static const uint8_t kTtUnwind[8] = {1, 7, 2, 0, 7, 1, 0x19, 0};

// The game's check calls this instead of ConfirmPressed (original). switch on, or permission() says yes: counts and answers "pressed".
// Else the original runs with the registers it was called with. The original changes only rax and the flags, so everything a C callback
// may change is kept: rcx rdx r8-r11 xmm0-5. Returns the code's length.
static inline size_t TtBuild(uint8_t* out, uint64_t original, uint64_t permission) {
    // rsp comes in 8 mod 16. C8 = shadow 20 + six registers 30 + six xmm 60 + padding 18; the callback gets an aligned stack.
    static const uint8_t save[] = {0x48, 0x81, 0xEC, 0xC8, 0, 0, 0, 0x48, 0x89, 0x4C, 0x24, 0x20, 0x48, 0x89, 0x54, 0x24, 0x28,
                                   0x4C, 0x89, 0x44, 0x24, 0x30, 0x4C, 0x89, 0x4C, 0x24, 0x38, 0x4C, 0x89, 0x54, 0x24, 0x40, 0x4C, 0x89, 0x5C, 0x24, 0x48};
    static const uint8_t load[] = {0x48, 0x8B, 0x4C, 0x24, 0x20, 0x48, 0x8B, 0x54, 0x24, 0x28, 0x4C, 0x8B, 0x44, 0x24, 0x30,
                                   0x4C, 0x8B, 0x4C, 0x24, 0x38, 0x4C, 0x8B, 0x54, 0x24, 0x40, 0x4C, 0x8B, 0x5C, 0x24, 0x48};
    static const uint8_t leave[] = {0x48, 0x81, 0xC4, 0xC8, 0, 0, 0};
    const uint64_t sw = (uint64_t)(uintptr_t)(out + TT_SWITCH);
    size_t n = 0, userJump, denyJump, grant, deny;
    int32_t d;
    uint32_t i, at;
#define TT_PUT(p, k) do { memcpy(out + n, (p), (k)); n += (k); } while (0)
#define TT_B(...) do { const uint8_t b_[] = {__VA_ARGS__}; TT_PUT(b_, sizeof b_); } while (0)
    TT_PUT(save, sizeof save);
    for (i = 0; i < 6; ++i) { TT_B(0xF3, 0x0F, 0x7F, (uint8_t)(0x84 + i * 8), 0x24); at = 0x50 + i * 16; TT_PUT(&at, 4); }  // movdqu [rsp+at], xmm(i)
    TT_B(0x48, 0xB8); TT_PUT(&sw, 8);                                      // mov rax, switch
    TT_B(0x80, 0x38, 0, 0x0F, 0x85); userJump = n; n += 4;                 // cmp byte [rax], 0; jne grant
    TT_B(0x48, 0xB8); TT_PUT(&permission, 8); TT_B(0xFF, 0xD0, 0xEB, 2);   // mov rax, permission; call rax; jmp over grant
    grant = n; TT_B(0xB0, 1);                                              // mov al, 1
    for (i = 0; i < 6; ++i) { TT_B(0xF3, 0x0F, 0x6F, (uint8_t)(0x84 + i * 8), 0x24); at = 0x50 + i * 16; TT_PUT(&at, 4); }
    TT_PUT(load, sizeof load);
    TT_B(0x84, 0xC0, 0x0F, 0x84); denyJump = n; n += 4;                    // test al, al; je deny
    TT_B(0xB0, 1, 0xF0, 0xFF, 0x05); d = (int32_t)(TT_COUNT - (n + 4)); TT_PUT(&d, 4);  // mov al, 1; lock inc [count]
    TT_PUT(leave, sizeof leave); TT_B(0xC3);
    deny = n; TT_PUT(leave, sizeof leave); TT_B(0xFF, 0x25, 0, 0, 0, 0); TT_PUT(&original, 8);  // jmp [rip] original
    d = (int32_t)(grant - (userJump + 4)); memcpy(out + userJump, &d, 4);
    d = (int32_t)(deny - (denyJump + 4)); memcpy(out + denyJump, &d, 4);
#undef TT_B
#undef TT_PUT
    return n;
}
#endif
