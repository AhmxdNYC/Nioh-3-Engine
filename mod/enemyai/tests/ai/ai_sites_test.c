// ai_sites_test: AiOffsets (ai_sites.h) - an offset counts only when both of its sites were found and say the same. No game needed.
#define RX_PURE_ONLY 1
#include <stdio.h>
#include "../../ai/ai_sites.h"
static int bad;
#define CK(c) do { if (!(c)) { ++bad; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    uint32_t v[AI_NSITE], out[AO_N]; int per[AO_N] = {0};
    for (int i = 0; i < AI_NSITE; ++i) { ++per[kAiSite[i].what]; v[i] = 0x100u + 8u * kAiSite[i].what; }
    for (int w = 0; w < AO_N; ++w) { CK(per[w] == 2); CK(kAiOffName[w] && kAiOffName[w][0]); }
    CK(AiOffsets(v, out) == AO_N); for (int w = 0; w < AO_N; ++w) CK(out[w] == 0x100u + 8u * w);
    for (int i = 0; i < AI_NSITE; ++i) {
        const int w = kAiSite[i].what; const uint32_t keep = v[i];
        v[i] = 0; CK(AiOffsets(v, out) == AO_N - 1 && !out[w]);            // not found, or found twice
        v[i] = keep + 4; CK(AiOffsets(v, out) == AO_N - 1 && !out[w]);     // the two disagree: neither is believed
        v[i] = 0x200000; CK(AiOffsets(v, out) == AO_N - 1 && !out[w]);     // no struct is that big
        v[i] = keep; for (int k = 0; k < AO_N; ++k) if (k != w) CK(out[k] == 0x100u + 8u * k);   // the others are untouched
    }
    for (int i = 0; i < AI_NSITE; ++i) v[i] = 0;
    CK(AiOffsets(v, out) == 0);
    printf("ai_sites_test: %s\n", bad ? "FAILED" : "PASS"); return bad != 0;
}
