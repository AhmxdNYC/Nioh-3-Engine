// ledge_test.c - ledge.h: a step between him and you, does he get anywhere, when to jump. gcc -O1 -I. tests/ai/ledge_test.c -lm
#include <stdio.h>
#include <string.h>
#include "../../ai/ledge.h"
static int fails, n; 
#define CK(c) do { ++n; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static int L(const float* h, int k, float* e, float* s) { uint8_t ok[LD_CELLS + 1]; memset(ok, 1, sizeof ok); *e = *s = 0; return LdLine(h, ok, k, e, s); }
int main(void) {
    float e, s; uint8_t ok[LD_CELLS + 1]; memset(ok, 1, sizeof ok);
    { const float h[7] = {0, 0, 0, 0, 0, 0, 0}; CK(L(h, 6, &e, &s) == LD_FLAT); }
    { float h[11]; for (int i = 0; i < 11; ++i) h[i] = 34.0f * i; CK(L(h, 10, &e, &s) == LD_FLAT); }                       // a slope he walks up
    { const float h[7] = {0, 0, 0, 60, 60, 60, 60}; CK(L(h, 6, &e, &s) == LD_STEP_UP && e == 100 && s == 60); }
    { const float h[7] = {100, 100, 0, 0, 0, 0, 0}; CK(L(h, 6, &e, &s) == LD_STEP_DOWN && e == 50 && s == -100); }
    { const float h[7] = {0, 0, 199, 199, 199, 199, 199}; CK(L(h, 6, &e, &s) == LD_STEP_UP); } { const float h[7] = {0, 0, 201, 201, 201, 201, 201}; CK(L(h, 6, &e, &s) == LD_BAD); }
    { const float h[7] = {0, 0, -319, -319, -319, -319, -319}; CK(L(h, 6, &e, &s) == LD_STEP_DOWN); } { const float h[7] = {0, 0, -321, -321, -321, -321, -321}; CK(L(h, 6, &e, &s) == LD_BAD); }
    { const float h[8] = {0, 0, 60, 120, 180, 180, 180, 180}; CK(L(h, 7, &e, &s) == LD_STEP_UP); } { const float h[8] = {0, 60, 120, 180, 240, 240, 240, 240}; CK(L(h, 7, &e, &s) == LD_BAD); }
    { const float h[7] = {0, 0, 60, 60, 60, 60, 60}; ok[4] = 0; CK(LdLine(h, ok, 6, &e, &s) == LD_BAD); ok[4] = 1; ok[0] = 0; CK(LdLine(h, ok, 6, &e, &s) == LD_BAD); ok[0] = 1; CK(LdLine(h, ok, 0, &e, &s) == LD_BAD && LdLine(h, ok, LD_CELLS + 1, &e, &s) == LD_BAD); }
    LdTrail t; memset(&t, 0, sizeof t); CK(!LdStuck(&t, 99, 0, 500, 0)); for (int i = 0; i < 9; ++i) LdPut(&t, 0, 0, 0); CK(LdStuck(&t, 9, 0, 500, 0) == 1 && !LdStuck(&t, 7, 0, 500, 0));   // he stands, but not long enough
    memset(&t, 0, sizeof t); for (int i = 0; i < 40; ++i) { LdPut(&t, 0, 0, 25.0f * i); CK(!LdStuck(&t, i, 0, 5000, 0)); }                                         // he walks to you
    memset(&t, 0, sizeof t); { int hit = 0; for (int i = 0; i < 40; ++i) { const int q = i % 12; LdPut(&t, 25.0f * (q < 6 ? q : 12 - q), 0, 0); hit |= LdStuck(&t, i, 0, 500, 0) == 2; } CK(hit); }   // to and fro
    memset(&t, 0, sizeof t); for (int i = 0; i < 40; ++i) { const float a = 0.12f * i; LdPut(&t, 400 * sinf(a), 0, 400 * cosf(a)); CK(!LdStuck(&t, i, 0, 0, 0)); }                                  // round you: a flank, not stuck
    memset(&t, 0, sizeof t); for (int i = 0; i < 9; ++i) LdPut(&t, 30.0f * i, 0, 0); CK(LdStuck(&t, 9, 100, 600, 80) == 3 && !LdStuck(&t, 9, 100, 600, 40) && !LdStuck(&t, 6, 100, 600, -80) && LdStuck(&t, 9, 100, 600, -80) == 3);   // you are higher, he passes by
    memset(&t, 0, sizeof t); for (int i = 0; i < 9; ++i) { LdPut(&t, 0, 0, 30.0f * i); CK(!LdStuck(&t, i, 0, 900, 120)); }   // up a slope to you
    memset(&t, 0, sizeof t); for (int i = 0; i < 70000; ++i) LdPut(&t, (float)i, 0, 0); CK(LdAt(&t, 0) >= 0 && t.x[LdAt(&t, 0)] == 69999.0f && t.x[LdAt(&t, 25)] == 69974.0f && LdAt(&t, 26) < 0);
    CK(LdJump(LD_STEP_UP, 100, 0, 4, 1 << 30) && !LdJump(LD_STEP_UP, 100, 0, 3, 1 << 30) && !LdJump(LD_STEP_UP, 100, 45, 0, 899) && LdJump(LD_STEP_UP, 100, 45, 0, 1 << 30) && LdJump(LD_STEP_UP, 100, 45, 0, 1000) && !LdJump(LD_STEP_UP, 100, 39, 3, 1000) && LdJump(LD_STEP_UP, 100, 45, 5, 1000) && !LdJump(LD_STEP_UP, 100, 45, 5, 899));
    CK(LdJump(LD_STEP_DOWN, 100, 50, 0, 1 << 30) && !LdJump(LD_STEP_DOWN, 100, 49, 9, 1 << 30) && !LdJump(LD_FLAT, 0, 500, 50, 1 << 30));
    CK(LdOver(LD_STEP_UP, 100, 80, 101, 40) && !LdOver(LD_STEP_UP, 100, 80, 101, 30) && !LdOver(LD_STEP_UP, 100, 80, 99, 80) && LdOver(LD_STEP_DOWN, 100, -150, 120, -120) && !LdOver(LD_STEP_DOWN, 100, -150, 120, -90) && LdOver(LD_LOW, 100, 0, 191, 0) && !LdOver(LD_LOW, 100, 0, 189, 60) && LdJump(LD_LOW, 100, 0, 5, 1 << 30));
    printf("%d checks, %d failed\n", n, fails); return fails != 0;
}
