// memstats vs::LogBinds base vs split behaviour driver (M6 P5c, cx-pc2 #160219). Build twice, once per tree, and diff the outputs:
//   cl /EHsc /std:c++17 /O2 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /DMS_SRC=\"<tree>/mod/Nioh3EngineFix/src/memstats.cpp\"
//      memstats_logbinds_diff.cpp memstats_logbinds_stubs.cpp kernel32.lib user32.lib psapi.lib dxgi.lib d3d12.lib
#include MS_SRC
#include <cstdarg>
static void Log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t R() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
int main() {
    using namespace memstats::vs;
    memstats::g_log = Log;
    for (int round = 0; round < 40; ++round) {
        g_bindsOn = round % 9 != 4;   // some rounds off: no line, statics untouched
        const int dense = (int)(R() % 4);   // 0 = nothing new, 1 = few markers, 2 = many, 3 = every marker
        for (int i = 0; i < kMk; ++i) {
            const bool touch = dense == 3 || (dense == 1 && R() % 300 == 0) || (dense == 2 && R() % 6 == 0);
            if (!touch) continue;
            const LONG64 da = (LONG64)(R() % 5000), db = (LONG64)(R() % (da + 1)), dc = (LONG64)(R() % 50000000);
            g_bind[i][0] += da; g_bind[i][1] += (R() % 5 == 0) ? 0 : db; g_bind[i][2] += dc;
            if (R() % 50 == 0) g_bind[i][1] += 777;   // ties on sys
        }
        for (int k = 0; k < 8; ++k) { g_bindKind[k][0] += (LONG64)(R() % 100000); g_bindKind[k][1] += (LONG64)(R() % 1000); }
        for (int k = 0; k < 3; ++k) { c_desc[k][0] += (LONG64)(R() % 9999); c_desc[k][1] += (LONG64)(R() % 99); }
        g_nHeapR = (LONG)(R() % 64);
        for (int k = 0; k < 4; ++k) g_vbSize[k] += (LONG64)(R() % 1000);
        const int npso = round % 5 == 0 ? 0 : (int)(R() % 200);
        for (int j = 0; j < npso; ++j) {
            const int i = (int)(R() % kPso);
            g_pso[i].id = (LONG)(uint32_t)(R() % 3 == 0 ? (0x80000000u | (uint32_t)R()) : (uint32_t)(R() % 50));   // 0 = empty slot
            for (int k = 0; k < 6; ++k) g_pso[i].c[k] += (k & 1) ? (LONG64)(R() % 40) : (LONG64)(R() % 4000);
            if (R() % 7 == 0) g_pso[i].c[1] = g_pso[i].c[3] = g_pso[i].c[5] = 0;   // key 0
            if (R() % 11 == 0) { g_pso[i].c[1] = 100; g_pso[i].c[3] = 0; g_pso[i].c[5] = 0; }   // key ties
        }
        printf("round %d on=%d\n", round, g_bindsOn ? 1 : 0);
        LogBinds();
    }
    return 0;
}
