// mlprobe_split_diff.cpp - differential driver for mlprobe::Start and mlprobe::Common (M6 P5c split proof, cx-pc2 #160388).
// Build once per tree with /DML_SRC=\"<tree>/mod/Nioh3EngineFix/src/mlprobe.cpp\" and diff stdout base vs split.
//   drv start <case> <inidir>  one process per case: fake image = C:/nioh3-re/Nioh3.mem.bin (flat v2.02, RVA = offset);
//                              prints the return value, the MLPC log lines, the 3 site bytes (jmp target as an offset
//                              into the thunk page), the thunk page bytes with its absolute pointers masked, g_active.
//   drv common <calls> <seed>  random LOD / PRE / MIC hook calls over fake memory at fixed addresses + OnFrame; prints
//                              each recorded Call, its Agg row, and the frame-sequence / duplicate counters at the end.
#include ML_SRC

#include <cstdarg>
#include <cstdlib>

static void Log(const char* f, ...) {
    va_list a;
    va_start(a, f);
    vprintf(f, a);
    va_end(a);
    printf("\n");
}
static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t R() {
    rs ^= rs << 13;
    rs ^= rs >> 7;
    rs ^= rs << 17;
    return rs;
}

using namespace mlprobe;

static int RunStart(int k, const char* iniDir) {
    FILE* f = fopen("C:/nioh3-re/Nioh3.mem.bin", "rb");
    if (!f) return 3;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    fread(img, 1, n, f);
    fclose(f);
    wchar_t ini[MAX_PATH];
    swprintf(ini, MAX_PATH, L"%hs\\ml_%d.ini", iniDir, k);
    WritePrivateProfileStringW(L"Profiler", L"MeshletProbe", k == 0 ? L"0" : L"1", ini);
    // cases: 0 ini off, 1 no log, 2 unknown build, 3 all good, 4-6 site k-4 bytes, 7-9 site k-7 already hooked,
    // 10 every site bad (nothing to write), 11 no ini path
    if (k >= 4 && k <= 6) img[kSites[k - 4].rva + 2] ^= 0xFF;
    if (k >= 7 && k <= 9) img[kSites[k - 7].rva] = 0xE9;
    if (k == 10)
        for (const Site& s : kSites) img[s.rva + 4] = 0x00;
    StartInfo si{};
    si.log = k == 1 ? nullptr : Log;
    si.iniPath = k == 11 ? nullptr : ini;
    si.base = (uintptr_t)img;
    si.knownBuild = k != 2;
    const bool r = Start(si);
    printf("case %d -> %d active %d\n", k, (int)r, (int)Active());
    uint8_t* thunks = nullptr;
    for (const Site& s : kSites) {
        const uint8_t* p = img + s.rva;
        int32_t rel = 0;
        memcpy(&rel, p + 1, 4);
        uint8_t* t = (uint8_t*)(p + 5 + rel);
        MEMORY_BASIC_INFORMATION mi{};
        const bool patched = p[0] == 0xE9 && VirtualQuery(t, &mi, sizeof mi) && mi.State == MEM_COMMIT &&
                             mi.AllocationBase != (void*)img;   // a jmp into our thunk page (not a pre-set E9)
        if (patched) {
            if (!thunks) thunks = (uint8_t*)((uintptr_t)t & ~(uintptr_t)0xFFF);
            printf("site %X %s: jmp thunk+%llX\n", s.rva, s.name, (unsigned long long)(t - thunks));
        } else {
            printf("site %X %s: %02X %02X %02X %02X %02X\n", s.rva, s.name, p[0], p[1], p[2], p[3], p[4]);
        }
    }
    if (thunks) {
        // mask the absolute pointers the thunks embed (counters, hooks, return sites, image addresses)
        printf("thunk page:");
        for (size_t i = 0; i < kThunkPage;) {
            uint64_t v = 0;
            if (i + 8 <= kThunkPage) memcpy(&v, thunks + i, 8);
            const char* tok = nullptr;
            char tb[48];
            for (int j = 0; j < kNumFn && !tok; ++j) {
                if (v == (uint64_t)&g_count[j]) { snprintf(tb, sizeof tb, "<count%d>", j); tok = tb; }
                else if (v == (uint64_t)kHooks[j]) { snprintf(tb, sizeof tb, "<hook%d>", j); tok = tb; }
            }
            if (!tok && v >= (uint64_t)img && v < (uint64_t)img + (uint64_t)n) {
                snprintf(tb, sizeof tb, "<img+%llX>", (unsigned long long)(v - (uint64_t)img));
                tok = tb;
            }
            if (!tok && v >= (uint64_t)thunks && v < (uint64_t)thunks + kThunkPage) {
                snprintf(tb, sizeof tb, "<thunk+%llX>", (unsigned long long)(v - (uint64_t)thunks));
                tok = tb;
            }
            if (tok) {
                printf(" %s", tok);
                i += 8;
            } else {
                printf(" %02X", thunks[i]);
                ++i;
            }
        }
        printf("\n");
    }
    return 0;
}

static int RunCommon(int calls, uint64_t seed) {
    rs = seed | 1;
    g_log = Log;
    g_base = 0x500000000ull;
    g_imageEnd = g_base + 0x5000000;
    InterlockedExchange(&g_active, 1);
    // fake memory: 64 KB random arena, objects pointed to from inside it
    uint8_t* m = (uint8_t*)VirtualAlloc((void*)0x600000000ull, 0x400000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!m) return 2;
    const uintptr_t mb = (uintptr_t)m;
    auto ptr = [&](int kind) -> uint64_t {   // 0 valid arena address, 1 null, 2 low, 3 unmapped
        switch (kind) {
        case 0: return mb + (R() % 0x3E0000 & ~7ull);
        case 1: return 0;
        case 2: return 0x8000;
        default: return 0x7000000000ull;
        }
    };
    uint64_t sp[16];
    for (int i = 0; i < calls; ++i) {
        // refresh a few random arena bytes so reads see changing values; small value pool so duplicates happen
        for (int j = 0; j < 64; ++j) m[R() % 0x400000] = (uint8_t)(R() % 4);
        const Fn fn = (Fn)(R() % kNumFn);
        static const uint64_t sysPool[3] = {0x600010000ull, 0x600020000ull, 0x600030000ull};
        const uint64_t rcx = R() % 12 == 0 ? ptr((int)(R() % 4)) : sysPool[R() % 3];
        const uint64_t r8 = R() % 10 == 0 ? ptr((int)(R() % 4)) : 0x600040000ull + (R() % 4) * 0x2000;
        const uint64_t r9 = R() % 10 == 0 ? ptr((int)(R() % 4)) : 0x600050000ull + (R() % 3) * 0x100;
        for (int j = 0; j < 16; ++j) sp[j] = R() % 4 == 0 ? R() : R() % 3;
        sp[0] = R() % 8 == 0 ? 0x1234 : g_base + 0x531000 + (R() % 6) * 0x40;
        sp[5] = R() % 8 == 0 ? ptr((int)(R() % 4)) : 0x600060000ull + (R() % 3) * 0x40;
        // the PayloadBuf / mode / gate fields and the commit vtable chain
        *(uint64_t*)(rcx >= mb && rcx + kOffPayloadBuf + 8 < mb + 0x400000 ? rcx + kOffPayloadBuf : mb) =
            R() % 5 == 0 ? 0 : 0x600070000ull + (R() % 3) * 0x40;
        if (r8 >= mb && r8 + 8 < mb + 0x400000) *(uint64_t*)r8 = R() % 5 == 0 ? 0 : 0x600080000ull;
        *(uint64_t*)(mb + 0x80000 + 0xC8) = g_base + 0x700000 + (R() % 3) * 0x10;
        Common(fn, rcx, 0, r8, r9, sp);
        if (R() % 7 == 0) OnFrame();
        const Call& c = g_cur.empty() ? Call{} : g_cur.back();
        printf("#%d fn %d caller %X tid0 %d sys %llX res %llX lev %d %d %d cam %08X f11 %u p9 %X p10 %llX ctx %llX c1430 %X "
               "cnt %d mode %d gate %u p6 %d p7 %u commit %X | cur %zu\n",
               i, (int)c.fn, c.caller, c.tid != 0, (unsigned long long)c.sys, (unsigned long long)c.res, c.levels, c.roots,
               c.cull, c.cam, c.flag11, c.p9, (unsigned long long)c.p10, (unsigned long long)c.ctx, c.ctx1430, c.cnt, c.mode,
               c.gate, c.p6, c.p7, c.commit, g_cur.size());
    }
    for (const auto& kv : g_agg) {
        const Agg& a = kv.second;
        printf("agg %llX calls %llu frames %llu nsys %d more %d ntid %d lev %d..%d %.0f %.0f %.0f f11 %llu cnt %llu %llu %llu "
               "gate %llu %llu %llu sum %.0f max %d m4 %llu commit %X\n",
               (unsigned long long)kv.first, (unsigned long long)a.calls, (unsigned long long)a.frames, a.nsys, (int)a.sysMore,
               a.ntid, a.levMin, a.levMax, a.levSum, a.rootSum, a.cullSum, (unsigned long long)a.flag11,
               (unsigned long long)a.cnt0, (unsigned long long)a.cntSmall, (unsigned long long)a.cntBig,
               (unsigned long long)a.gate, (unsigned long long)a.gateSmall, (unsigned long long)a.gateZero, a.cntSum, a.cntMax,
               (unsigned long long)a.mode4, a.commit);
    }
    printf("seq frames %llu distinct %zu dup %llu %llu %llu lod2 %llu pair %X %X hook %lld\n",
           (unsigned long long)g_seqFrames, g_seq.size(), (unsigned long long)g_dupIdent, (unsigned long long)g_dupSameSys,
           (unsigned long long)g_dupOtherSys, (unsigned long long)g_lodFrames2, g_dupPairA, g_dupPairB,
           (long long)g_hookCalls);
    return 0;
}

int main(int argc, char** argv) {
    if (argc > 3 && !strcmp(argv[1], "start")) return RunStart(atoi(argv[2]), argv[3]);
    if (argc > 3 && !strcmp(argv[1], "common")) return RunCommon(atoi(argv[2]), strtoull(argv[3], nullptr, 0));
    printf("usage: drv start <case 0-11> <inidir> | drv common <calls> <seed>\n");
    return 1;
}
