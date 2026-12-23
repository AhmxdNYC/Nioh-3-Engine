// combat_judge_test.c - the N3CB_JUDGE site match and its stub (combat_judge_calc.h). The stub runs for real: a caller with the hit in r13
// and the damage in xmm15, as the game's hit apply has them.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../combat_calc.h"
#include "../combat_judge_calc.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// 3.00.02 +930C0F and v2.02 +329141, as they are in the game
static const uint8_t kDlc2[] = {0x49,0x8B,0x8D,0xC8,0x01,0,0, 0x48,0x85,0xC9, 0x74,0x0A, 0xF6,0x01,0x0F, 0x75,0x05, 0xE8,1,2,3,4,
    0x48,0x8B,0x90,0xA0,0x03,0,0, 0x39,0x72,0x48, 0x74,0x0E, 0xF3,0x41,0x0F,0x2C,0xC7, 0x48,0x63,0xC8, 0x48,0x39,0x4A,0x58, 0x77,0x2E};
static const uint8_t kV202[] = {0x49,0x8B,0x8D,0xC8,0x01,0,0, 0x48,0x85,0xC9, 0x74,0x0C, 0xF6,0x01,0x0F, 0x75,0x07, 0xE8,1,2,3,4, 0xEB,0x03, 0x49,0x8B,0xC7,
    0x48,0x8B,0x90,0xA0,0x03,0,0, 0x39,0x7A,0x48, 0x74,0x12, 0xF3,0x41,0x0F,0x2C,0xC7, 0x48,0x63,0xC8, 0x48,0x39,0x4A,0x58, 0x0F,0x87};

static uint64_t g_vic, g_seenArg, g_seenVic, g_seenHit; static float g_seenDmg, g_answer;
static uint64_t GetVictim(uint64_t a) { g_seenArg = a; return g_vic; }
static float Detour(uint64_t vic, uint64_t hit, float d) { g_seenVic = vic; g_seenHit = hit; g_seenDmg = d; return g_answer; }
static float CallSite(void* stub, uint64_t arg, uint64_t hit, float dmg, uint64_t* ret) {
    float out; uint64_t r;
    __asm__ volatile("movq %[hit], %%r13\n\t movss %[d], %%xmm15\n\t movq %[arg], %%rcx\n\t subq $32, %%rsp\n\t call *%[f]\n\t addq $32, %%rsp\n\t movss %%xmm15, %%xmm0\n\t"
        : "=a"(r), "=Yz"(out) : [f] "r"(stub), [arg] "r"(arg), [hit] "r"(hit), [d] "x"(dmg)
        : "rcx", "rdx", "r8", "r9", "r10", "r11", "r13", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm15", "memory", "cc");
    *ret = r; return out;
}

int main(void) {
    // ---- the match ----
    static uint8_t code[0x400]; int found;
    memset(code, 0xCC, sizeof code);
    CHECK(N3CbJudgeFind(code, sizeof code, &found) == -1 && found == 0);
    memcpy(code + 0x100, kDlc2, sizeof kDlc2);
    CHECK(N3CbJudgeFind(code, sizeof code, &found) == 0x111 && found == 1);
    memcpy(code + 0x200, kV202, sizeof kV202);
    CHECK(N3CbJudgeFind(code, sizeof code, &found) == -1 && found == 2);  // two: never guess
    memset(code + 0x100, 0xCC, sizeof kDlc2);
    CHECK(N3CbJudgeFind(code, sizeof code, &found) == 0x211 && found == 1);
    for (int i = 0; i < (int)sizeof kV202 - 2; ++i) {  // every byte matters, except the jump / call distances and the register compared with
        const uint8_t was = code[0x200 + i]; code[0x200 + i] ^= 0xC0;
        const int free_ = i == 11 || i == 16 || (i >= 18 && i < 22) || i == 38;
        CHECK((N3CbJudgeFind(code, sizeof code, &found) == 0x211) == free_);
        code[0x200 + i] = was;
    }
    // ---- the stub ----
    uint8_t* x = (uint8_t*)VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    static uint64_t (*volatile prev)(uint64_t); prev = GetVictim;
    const int len = N3CbJudgeStub(x, (const void*)&prev, (const void*)Detour);
    CHECK(len > 0 && len <= 80);
    FlushInstructionCache(GetCurrentProcess(), x, (SIZE_T)len);
    uint64_t r = 0; g_vic = 0x1234567890ull; g_answer = 2673.0f;
    const float d = CallSite(x, 0xAAAA0001ull, 0xBBBB0002ull, 5195.5f, &r);
    CHECK(d == 2673.0f && r == g_vic);  // the game reads the new damage and the same victim
    CHECK(g_seenArg == 0xAAAA0001ull && g_seenVic == g_vic && g_seenHit == 0xBBBB0002ull && g_seenDmg == 5195.5f);
    // ---- the damage as the game compares it, the stage ----
    CHECK(N3CbJudgeInt(5195.9f) == 5195 && N3CbJudgeInt(0.0f) == 0 && N3CbJudgeInt(-3.0f) == 0 && N3CbJudgeInt(1e20f) == 2147483520);
    static N3CbTable t;
    CHECK(N3CbAdd(&t, N3CB_KIND_HP, N3CB_JUDGE, 0, (void*)Detour, 0, 0, 0, "x") > 0 && N3CbAdd(&t, N3CB_KIND_KI, N3CB_JUDGE, 0, (void*)Detour, 0, 0, 0, "x") == 0);
    if (g_fail) { printf("combat_judge_test: %d failed\n", g_fail); return 1; }
    printf("combat_judge_test: ok\n");
    return 0;
}
