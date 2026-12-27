// ai_countdown.h - where an enemy's AI keeps his attack turn: read out of the attack countdown 2757A8, the game function that uses all three
// fields. role: 1 = nearest enemy, 2 = next, 3 = the rest; timer: the countdown; want: "wants to attack". The function is the same code on every
// version, only the numbers in it differ (role 1AA4 on 2.02, 1AE4 on 3.00.x, 1AE8 on 3.01.01). No game access here: `fn` = its first byte. The
// first 15 bytes are not looked at (Enemy AI hooks them). Used by Enemy AI and Frame Pacing; on the game dumps: enemyai/tests/ai_offsets_test.py.
#pragma once
#include <stdint.h>
#include <string.h>
#define AI_COUNTDOWN_BYTES 0xE6  // read from fn on
typedef struct { uint32_t role, timer, want; } AiCountdownOff;  // all 0 = not known
static inline int AiCountdownRead(const uint8_t* fn, AiCountdownOff* out) {
    // {where, the bytes there, then the field}: each field is named twice
    static const struct { uint8_t at, op[2], tail, tailN; uint8_t what; } k[6] = {
        {0x6E, {0x8B, 0x87}, 0, 4, 0}, {0xB5, {0x8B, 0x87}, 4, 5, 0},   // mov eax,[rdi+role] ; dec eax ; cmp eax,1  /  cmp eax,1 ; jne
        {0x0F, {0x8B, 0x81}, 9, 3, 1}, {0xDE, {0x8B, 0x87}, 12, 2, 1},  // mov eax,[rcx+timer] ; xor ebx,ebx ; mov rdi  /  mov eax,[rdi+timer] ; sub eax,esi
        {0x42, {0xC6, 0x81}, 14, 1, 2}, {0x7B, {0xC6, 0x87}, 14, 1, 2}};  // mov byte [want],1
    static const uint8_t tail[15] = {0xFF, 0xC8, 0x83, 0xF8, 0x83, 0xF8, 0x01, 0x75, 0x09, 0x33, 0xDB, 0x48, 0x2B, 0xC6, 0x01};
    uint32_t v[3] = {0};
    out->role = out->timer = out->want = 0;
    for (int i = 0; i < 6; ++i) {
        uint32_t x;
        if (memcmp(fn + k[i].at, k[i].op, 2) || memcmp(fn + k[i].at + 6, tail + k[i].tail, k[i].tailN)) return 0;
        memcpy(&x, fn + k[i].at + 2, 4);
        if (x < 0x100 || x >= 0x10000 || (v[k[i].what] && v[k[i].what] != x)) return 0;
        v[k[i].what] = x;
    }
    if ((v[0] & 3) || (v[1] & 3)) return 0;
    out->role = v[0]; out->timer = v[1]; out->want = v[2];
    return 1;
}
