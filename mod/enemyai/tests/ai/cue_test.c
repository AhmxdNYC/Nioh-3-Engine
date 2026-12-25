// cue_test.c - the sound of an ambush: a valid WAV, no click at the ends, loud but not clipped, the volume works (ai/cue.h).
#include <stdio.h>
#include <stdlib.h>
#define RX_PURE_ONLY 1
#include "../../ai/cue.h"
static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(int argc, char** argv) {
    const int16_t* s = (const int16_t*)(g_cue_wav + 44); uint32_t v; int p = CueMake(100);
    CK(!memcmp(g_cue_wav, "RIFF", 4) && !memcmp(g_cue_wav + 8, "WAVEfmt ", 8) && !memcmp(g_cue_wav + 36, "data", 4)); memcpy(&v, g_cue_wav + 4, 4); CK(v == sizeof g_cue_wav - 8); memcpy(&v, g_cue_wav + 40, 4); CK(v == CUE_N * 2); memcpy(&v, g_cue_wav + 24, 4); CK(v == CUE_HZ);
    CK(p > 24000 && p < 32000 && abs(s[0]) < 600 && abs(s[CUE_N - 1]) < 60); int at = 0; for (int i = 0; i < CUE_N; ++i) if (abs(s[i]) > abs(s[at])) at = i; CK(at < CUE_HZ / 10);   // the hit comes at once
    CK(CueMake(35) < 11000 && CueMake(0) == 0); p = CueMake(70); printf("peak at 70%%: %d of 32767\n", p);
    if (argc > 1) { FILE* f = fopen(argv[1], "wb"); if (f) { fwrite(g_cue_wav, 1, sizeof g_cue_wav, f); fclose(f); } }
    printf(fails ? "cue_test: %d FAILED\n" : "cue_test: OK\n", fails); return fails != 0;
}
