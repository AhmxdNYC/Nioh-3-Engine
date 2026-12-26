// combat_judge_calc.h - the N3CB_JUDGE site: the game's own "does this hit kill" decision in the hit apply, before the HP damage call
// (pure: tests/combat_judge_test.c runs the stub for real, tests/judge_patterns_test.py finds the site in every dump).
//
//   mov rcx,[r13+1C8h] | test rcx,rcx | je | test byte [rcx],0Fh | jne | call GetVictim | (v2.02: jmp +3 | mov rax,r15) |
//   mov rdx,[rax+3A0h] | cmp dword [rdx+48h],1 | je | cvttss2si eax,xmm15 | movsxd rcx,eax | cmp [rdx+58h],rcx | ja (not lethal)
//
// r13 = the hit and xmm15 = its raw HP damage for the whole function, as at the HP damage call. The GetVictim call is redirected: the stub
// calls it, asks the detour for the damage and puts the answer in xmm15, so this decision, the reaction and the HP damage all use it.
// Found from the HP damage call (itself found by pattern): the sequence stands once in the code before it, on every game version.
#ifndef N3_COMBAT_JUDGE_CALC_H
#define N3_COMBAT_JUDGE_CALC_H
#include <stdint.h>
#include <string.h>

#define N3CB_JUDGE_BACK 0x1800  // how far before the HP damage call the sequence is looked for (found 0x73E / 0x866 before it)
#define N3CB_JUDGE_MAX 64       // the longest match
// p[0..N3CB_JUDGE_MAX) readable. The offset of the call instruction, 0 = not here.
static inline int N3CbJudgeAt(const uint8_t* p) {
    if (memcmp(p, "\x49\x8B\x8D\xC8\x01\x00\x00\x48\x85\xC9\x74", 11) || memcmp(p + 12, "\xF6\x01\x0F\x75", 4) || p[17] != 0xE8) return 0;
    const uint8_t* q = p + 22;
    if (!memcmp(q, "\xEB\x03\x49\x8B\xC7", 5)) q += 5;
    if (memcmp(q, "\x48\x8B\x90\xA0\x03\x00\x00\x39", 8) || (q[8] & 0xC7) != 0x42 || q[9] != 0x48 || q[10] != 0x74) return 0;
    return memcmp(q + 12, "\xF3\x41\x0F\x2C\xC7\x48\x63\xC8\x48\x39\x4A\x58", 12) ? 0 : 17;
}
// code[0..n) = the bytes before the HP damage call. The call's offset in it, -1 = not there or not the only one. *found = how many.
static inline int N3CbJudgeFind(const uint8_t* code, int n, int* found) {
    int at = -1, k = 0;
    for (int i = 0; i + N3CB_JUDGE_MAX <= n; ++i) { const int o = N3CbJudgeAt(code + i); if (o) { at = i + o; ++k; } }
    if (found) *found = k;
    return k == 1 ? at : -1;
}
// The stub: rcx as the game set it -> [*prev](rcx) = the victim, xmm15 = detour(victim, hit = r13, xmm15), returns the victim.
// prev = where the previous target is stored (written before the call is redirected). Returns the length; buf needs 80 bytes.
static inline int N3CbJudgeStub(uint8_t* buf, const void* prev, const void* detour) {
    uint8_t* p = buf;
#define JB(s) do { memcpy(p, s, sizeof(s) - 1); p += sizeof(s) - 1; } while (0)
#define JQ(v) do { const uint64_t q_ = (uint64_t)(uintptr_t)(v); memcpy(p, &q_, 8); p += 8; } while (0)
    JB("\x48\x83\xEC\x38");                 // sub rsp,38h
    JB("\x48\xB8"); JQ(prev);                 // mov rax,prev
    JB("\xFF\x10");                           // call [rax]
    JB("\x48\x89\x44\x24\x20");             // mov [rsp+20h],rax
    JB("\x48\x8B\xC8");                      // mov rcx,rax
    JB("\x49\x8B\xD5");                      // mov rdx,r13
    JB("\x41\x0F\x28\xD7");                 // movaps xmm2,xmm15
    JB("\x48\xB8"); JQ(detour);               // mov rax,detour
    JB("\xFF\xD0");                           // call rax
    JB("\x44\x0F\x28\xF8");                 // movaps xmm15,xmm0
    JB("\x48\x8B\x44\x24\x20");             // mov rax,[rsp+20h]
    JB("\x48\x83\xC4\x38\xC3");             // add rsp,38h | ret
#undef JB
#undef JQ
    return (int)(p - buf);
}
// float damage -> the int the game compares (cvttss2si), kept inside int
static inline int32_t N3CbJudgeInt(float d) { return d >= 2147483520.0f ? 2147483520 : d <= 0.0f ? 0 : (int32_t)d; }
#endif
