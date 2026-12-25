// srt_harness.cpp - SRT (cbvupload.cpp SrtCall) against the game's own SynFlushSrvTables (v2.02 118C10) + ShaderVisibleDescRingAlloc
// (v2.02 1192B0), found by pattern in a game dump of any version, copied and relocated into this process. Not a game test.
// Built and run by tests\run_srt_harness.py.
//
// Two arms get the same stream of draws on their own mock SynCtx (staging heap, shader-visible SRV ring, lists):
//   stock   = the relocated 118C10 called directly,
//   patched = SrtCall (SRT on) -> the same relocated 118C10 for the stages it does not reuse.
// After every flush the harness reads, for every root the arms have bound, the n descriptors the GPU would read through
// the bound handle. They must be byte-identical between the arms at every draw, the dirty mask / c+10F4h must match, and at
// every list close every table bound in that list must still hold the bytes it had when bound (no ring overwrite).
// A tiny ring forces cuts inside 118C10 (ring full -> submit / wait / refresh mocks).
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <vector>

#include "../../perf/cbvupload.h"
#include "../../shared/codehash_calc.h"
#include "../../shared/tests/dump_image.h"

#define CHECK(c, ...)                                   \
    do {                                                \
        if (!(c)) {                                     \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                        \
            printf("\n");                               \
            exit(1);                                    \
        }                                               \
    } while (0)

static uint8_t* g_dump = nullptr;
static uint32_t g_fn = 0, g_desc = 0;  // the two functions in this image
// the same regions cbvupload.cpp checks before it installs
constexpr codehash::Region kFnCode = {0x118C10, 0x198, 0x8BECB27B, {0x93, 0xB5, 0xC2, 0xCA, 0xED}};
constexpr codehash::Region kDescCode = {0x1192B0, 0xB4, 0x2542B674};
constexpr uint32_t kFnLen = kFnCode.len, kDescLen = kDescCode.len;
constexpr uint32_t kDescSz = 32;

struct MockObj {
    void** vtbl;
    struct Sim* sim;
};
struct Bound {
    uint32_t svIdx = 0, n = 0;
    std::vector<uint8_t> bytes;  // at bind time
};
struct Sim {
    const char* name = "";
    uint8_t* c = nullptr;
    std::vector<uint8_t> staging, sv, heapObj;
    // CPU handle encoding (vkd3d-proton, SrtDescBytes in cbvupload.cpp): 0 native (handle = address), 1 embedded planar
    // (payload | log2 heap bytes), 2 embedded packed (payload | 1), 3 no embedded descriptors (heap object | log2 count;
    // the bytes at the handle are the heap object, ID3D12DescriptorHeap vtable at +18h)
    int mode = 0;
    uint8_t* pay = nullptr;  // descriptor payload, 32-byte aligned
    uint64_t handle = 0;     // CPU handle of staging descriptor 0 (c+940h)
    std::vector<uint64_t> stamps;
    uint32_t svCap = 0;
    uint64_t svGpu = 0x200000000ull;
    MockObj dev{}, list[4]{};
    int listIdx = 0;
    uint64_t completed = 0, closes = 0, cuts = 0, copies = 0;
    std::map<uint32_t, Bound> bound;   // root -> table bound in the open list
    std::vector<Bound> openBinds;      // every bind of the open list
    uint64_t& Tag() { return *(uint64_t*)(c + 0x6D0); }
};
static Sim* g_cur = nullptr;

static void CloseList(Sim& s) {
    for (const Bound& b : s.openBinds)
        CHECK(memcmp(&s.sv[(size_t)b.svIdx * kDescSz], b.bytes.data(), b.bytes.size()) == 0, "%s: a table bound in list %llu was overwritten before close",
              s.name, (unsigned long long)s.Tag());
    s.openBinds.clear();
    s.bound.clear();  // a new list starts with no root tables (the engine re-dirties every stage)
    ++s.closes;
    s.Tag()++;
    s.listIdx = (s.listIdx + 1) % 4;
    *(MockObj**)(s.c + 0x580) = &s.list[s.listIdx];
}

extern "C" {
static void MockSubmit(uint8_t* listRing, uint8_t*, uint64_t fence, uint8_t) {
    Sim& s = *g_cur;
    CHECK(listRing == s.c + 0x5A0, "submit arg");
    if (fence >= s.Tag()) {
        ++s.cuts;
        CloseList(s);
        // the engine re-dirties every stage of the new list (stock and SRT alike: the cut is inside 118C10)
        *(uint32_t*)(s.c + 0x10F0) |= (1u << *(uint32_t*)(s.c + 0xAF0)) - 1;
    }
}
static void MockWait(uint8_t* c, uint64_t fence) {
    Sim& s = *g_cur;
    CHECK(c == s.c, "wait arg");
    if (fence > s.completed) s.completed = fence;
    if (s.completed >= s.Tag()) s.completed = s.Tag() - 1;
}
static void MockRefresh(uint8_t* c) { *(uint64_t*)(c + 0x2510) = g_cur->completed; }
static void __stdcall MockCopyDesc(MockObj* self, uint32_t n, uint64_t dst, uint64_t src, int type) {
    Sim& s = *self->sim;
    CHECK(type == 0, "heap type");
    CHECK(dst >= (uint64_t)s.sv.data() && dst + (uint64_t)n * kDescSz <= (uint64_t)s.sv.data() + s.sv.size(), "copy dst out of the sv heap");
    CHECK(src >= s.handle && (src - s.handle) % kDescSz == 0 && src - s.handle + (uint64_t)n * kDescSz <= (0x70 + 8 * 0x30) * kDescSz, "copy src");
    memcpy((void*)dst, s.pay + (src - s.handle), (size_t)n * kDescSz);  // the driver decodes the handle to the payload
    ++s.copies;
}
static void __stdcall MockSetTable(MockObj* self, uint32_t root, uint64_t gpu) {
    Sim& s = *self->sim;
    CHECK(self == *(MockObj**)(s.c + 0x580), "%s: SetGraphicsRootDescriptorTable on a list that is not open", s.name);
    CHECK(gpu >= s.svGpu && (gpu - s.svGpu) % kDescSz == 0 && (gpu - s.svGpu) / kDescSz < s.svCap, "table handle");
    Bound b;
    b.svIdx = (uint32_t)((gpu - s.svGpu) / kDescSz);
    s.bound[root] = b;  // n / bytes filled after the flush (c+10F4h)
}
}

static void* g_devVt[64];
static void* g_listVt[64];

struct Code {
    uint8_t* mem = nullptr;
    void (*fn)(uint8_t*, uint8_t**, uint64_t*) = nullptr;
};
static Code Build() {
    Code k;
    k.mem = (uint8_t*)VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    memcpy(k.mem, g_dump + g_fn, kFnLen);
    uint8_t* desc = k.mem + 0x400;
    memcpy(desc, g_dump + g_desc, kDescLen);
    uint8_t* stubs = k.mem + 0x800;
    const void* tg[4] = {desc, (void*)&MockSubmit, (void*)&MockWait, (void*)&MockRefresh};
    for (int i = 0; i < 4; ++i) {
        uint8_t* s = stubs + i * 16;
        s[0] = 0xFF, s[1] = 0x25;
        memset(s + 2, 0, 4);
        memcpy(s + 6, &tg[i], 8);
    }
    // its calls: descriptor ring, submit, wait, refresh, descriptor ring again
    const struct Fix {
        uint32_t off;
        int kind;
    } fx[] = {{0x92, 0}, {0xB4, 1}, {0xC1, 2}, {0xC9, 3}, {0xEC, 0}};
    for (const Fix& f : fx) {
        uint8_t* p = k.mem + f.off;
        CHECK(p[0] == 0xE8, "no call at +%X", f.off);
        const uint32_t to = dumpimg::RelTarget(g_dump, g_fn + f.off, 1, 5);
        CHECK((to == g_desc) == (f.kind == 0), "call at +%X goes to %X", f.off, to);
        const int32_t r = (int32_t)((stubs + f.kind * 16) - (p + 5));
        memcpy(p + 1, &r, 4);
    }
    FlushInstructionCache(GetCurrentProcess(), k.mem, 0x1000);
    k.fn = (void (*)(uint8_t*, uint8_t**, uint64_t*))k.mem;
    return k;
}

static void InitSim(Sim& s, const char* name, uint32_t svCap, uint32_t nStages, int mode) {
    s.name = name;
    s.c = (uint8_t*)calloc(1, 0x2600);
    s.mode = mode;
    s.staging.assign((0x70 + 8 * 0x30) * kDescSz + 64, 0);
    s.pay = (uint8_t*)(((uintptr_t)s.staging.data() + 31) & ~(uintptr_t)31);
    s.handle = (uint64_t)s.pay;
    if (mode == 1) s.handle |= 14;  // log2ceil(32 * 0x1F0)
    if (mode == 2) s.handle |= 1;
    if (mode == 3) {
        s.heapObj.assign(0x100 + 64, 0);
        uint8_t* o = (uint8_t*)(((uintptr_t)s.heapObj.data() + 31) & ~(uintptr_t)31);
        const void* vt = (const void*)&MockCopyDesc;  // stands in for the vtable inside vkd3d-proton's d3d12core.dll
        memcpy(o + 0x18, &vt, 8);
        s.handle = (uint64_t)o | 9;  // log2ceil(0x1F0)
    }
    s.svCap = svCap;
    s.sv.assign((size_t)svCap * kDescSz, 0xEE);
    s.stamps.assign(svCap, 0);
    s.dev = {g_devVt, &s};
    for (auto& l : s.list) l = {g_listVt, &s};
    uint8_t* c = s.c;
    *(MockObj**)(c + 0x580) = &s.list[0];
    *(uint64_t*)(c + 0x6D0) = 1;
    *(MockObj**)(c + 0x8E8) = &s.dev;
    *(uint32_t*)(c + 0x938) = kDescSz;
    *(uint64_t*)(c + 0x940) = s.handle;
    *(uint32_t*)(c + 0xAF0) = nStages;
    *(uint32_t*)(c + 0xAF8) = 3;  // root index of stage 0's SRV table
    uint8_t* r = c + 0x9D0;
    *(uint32_t*)(r + 0x18) = kDescSz;
    *(uint64_t*)(r + 0x20) = (uint64_t)s.sv.data();
    *(uint64_t*)(r + 0x28) = s.svGpu;
    *(uint64_t**)(r + 0x30) = s.stamps.data();
    *(uint32_t*)(r + 0x38) = 0;      // base
    *(uint32_t*)(r + 0x3C) = svCap;  // capacity
    *(uint32_t*)(r + 0x40) = 0x30;   // max request
    *(uint32_t*)(r + 0x44) = 0;
    *(uint32_t*)(r + 0x4C) = 0;
}

// what the GPU reads through the SRV roots the current shader uses (stages with n > 0)
static uint64_t Fold(const Sim& s, uint8_t* const* lays, uint32_t nStages) {
    uint64_t h = 1469598103934665603ull;
    const uint32_t root0 = *(uint32_t*)(s.c + 0xAF8);
    for (uint32_t st = 0; st < nStages; ++st) {
        const uint32_t n = *(const uint32_t*)(lays[st] + 0x48);
        if (!n) continue;
        auto it = s.bound.find(root0 + st);
        CHECK(it != s.bound.end(), "%s: stage %u used but no table bound in the open list", s.name, st);
        CHECK(it->second.n == n, "%s: stage %u bound %u descriptors, shader wants %u", s.name, st, it->second.n, n);
        h = (h ^ (root0 + st)) * 1099511628211ull;
        const uint8_t* p = &s.sv[(size_t)it->second.svIdx * kDescSz];
        for (uint32_t i = 0; i < n * kDescSz; ++i) h = (h ^ p[i]) * 1099511628211ull;
    }
    return h;
}

// after a flush: fill n / bytes of tables bound by this flush (c+10F4h written by the flush)
static void AfterFlush(Sim& s, uint32_t nStages) {
    const uint32_t root0 = *(uint32_t*)(s.c + 0xAF8);
    for (auto& kv : s.bound) {
        Bound& b = kv.second;
        if (!b.bytes.empty()) continue;
        const uint32_t st = kv.first - root0;
        CHECK(st < nStages, "root");
        b.n = *(uint32_t*)(s.c + 0x10F4 + st * 4);
        b.bytes.assign(&s.sv[(size_t)b.svIdx * kDescSz], &s.sv[(size_t)b.svIdx * kDescSz] + (size_t)b.n * kDescSz);
        s.openBinds.push_back(b);
    }
}

extern "C" void SrtCall(uint8_t* c, uint8_t** layouts, uint64_t* fenceCache);
static void SrtCallThunk(uint8_t* c, uint8_t** layouts, uint64_t* fenceCache) { SrtCall(c, layouts, fenceCache); }

struct Run {
    uint64_t draws = 0, copiesStock = 0, copiesSrt = 0, cutsStock = 0, cutsSrt = 0;
};

static Run RunStream(const Code& code, uint32_t seed, uint32_t svCap, int materials, int drawsPerList, int lists, double spurious, int srtOn,
                     int mode, int wine) {
    const uint32_t nStages = 5;
    Sim a, b;
    InitSim(a, "stock", svCap, nStages, mode);
    InitSim(b, "srt", svCap, nStages, mode);
    cbvupload::TestResetSrt();
    cbvupload::TestSetupSrt(code.fn, srtOn, 1);
    cbvupload::TestSetSrtWine(wine);
    std::mt19937 rng(seed);
    // shaders: per stage descriptor count (layout +48h); 0 = stage unused
    struct Shader {
        uint8_t* lay[8];
    };
    std::vector<Shader> shaders(6);
    std::vector<std::vector<uint8_t>> layMem;
    for (auto& sh : shaders) {
        for (int st = 0; st < 8; ++st) {
            layMem.emplace_back(size_t{0x60}, uint8_t{0});
            uint32_t n = (st < (int)nStages && rng() % 4) ? 1 + rng() % 0x30 : 0;
            if (st == 0 && !n) n = 1 + rng() % 16;
            memcpy(layMem.back().data() + 0x48, &n, 4);
            sh.lay[st] = layMem.back().data();
        }
    }
    // materials: staging content per stage (48 descriptors each)
    std::vector<std::vector<uint8_t>> mats(materials, std::vector<uint8_t>(8 * 0x30 * kDescSz));
    for (auto& m : mats)
        for (auto& x : m) x = (uint8_t)rng();
    Run run;
    uint64_t fenceA = 0, fenceB = 0;
    size_t lastShader = (size_t)-1;
    for (int L = 0; L < lists; ++L) {
        for (int d = 0; d < drawsPerList; ++d) {
            const size_t shi = rng() % shaders.size();
            const Shader& sh = shaders[shi];
            if (shi != lastShader) {  // a program / layout change re-dirties every SRV stage (table sizes change)
                *(uint32_t*)(a.c + 0x10F0) |= (1u << nStages) - 1;
                *(uint32_t*)(b.c + 0x10F0) |= (1u << nStages) - 1;
                lastShader = shi;
            }
            const int mi = rng() % materials;
            std::vector<uint8_t> m = mats[mi];
            if (rng() % 10 == 0) m[(rng() % (8 * 0x30)) * kDescSz + rng() % kDescSz] ^= 0x5A;  // a one-off texture
            if (rng() % 10 == 0) m[(rng() % nStages) * 0x30 * kDescSz + rng() % 14] ^= 0x33;  // first texture's address only
            if (rng() % 50 == 0) {  // root signature change: D3D12 drops every root binding, the engine re-dirties every stage
                *(uint32_t*)(a.c + 0xAF8) = *(uint32_t*)(b.c + 0xAF8) = 3 + rng() % 3;
                for (Sim* s : {&a, &b}) {
                    s->bound.clear();
                    *(uint32_t*)(s->c + 0x10F0) |= (1u << nStages) - 1;
                }
            }
            for (Sim* s : {&a, &b}) {
                uint32_t dirty = *(uint32_t*)(s->c + 0x10F0);
                for (uint32_t st = 0; st < nStages; ++st) {
                    uint8_t* stg = s->pay + (0x70 + st * 0x30) * kDescSz;
                    const uint8_t* src = m.data() + st * 0x30 * kDescSz;
                    if (memcmp(stg, src, 0x30 * kDescSz) != 0) {
                        memcpy(stg, src, 0x30 * kDescSz);
                        dirty |= 1u << st;
                    }
                }
                *(uint32_t*)(s->c + 0x10F0) = dirty;
            }
            if ((double)(rng() % 1000) / 1000.0 < spurious) {  // re-dirty without change (the engine does it on PSO / list changes)
                const uint32_t bits = rng() & ((1u << nStages) - 1);
                *(uint32_t*)(a.c + 0x10F0) |= bits;
                *(uint32_t*)(b.c + 0x10F0) |= bits;
            }
            uint8_t* lays[8];
            memcpy(lays, sh.lay, sizeof lays);
            // SynFlushPsoAndBindings repeats the flush while a cut inside changed the list (c+5C0h generation)
            for (Sim* sp : {&a, &b}) {
                g_cur = sp;
                for (int guard = 0;; ++guard) {
                    CHECK(guard < 8, "%s: flush never settles", sp->name);
                    const uint64_t closes = sp->closes;
                    if (sp == &a) code.fn(sp->c, lays, &fenceA);
                    else SrtCallThunk(sp->c, lays, &fenceB);
                    AfterFlush(*sp, nStages);
                    if (sp->closes == closes) break;
                }
            }
            ++run.draws;
            uint32_t used = 0;
            for (uint32_t st = 0; st < nStages; ++st)
                if (*(const uint32_t*)(lays[st] + 0x48)) used |= 1u << st;
            CHECK(!(*(uint32_t*)(a.c + 0x10F0) & used) && !(*(uint32_t*)(b.c + 0x10F0) & used), "seed %u draw %llu: a used stage is still dirty", seed,
                  (unsigned long long)run.draws);
            CHECK(Fold(a, lays, nStages) == Fold(b, lays, nStages), "seed %u draw %llu: the GPU would read different SRV tables", seed,
                  (unsigned long long)run.draws);
        }
        // frame / list end: both arms close; the GPU lags one list
        for (Sim* s : {&a, &b}) {
            g_cur = s;
            CloseList(*s);
            *(uint32_t*)(s->c + 0x10F0) |= (1u << nStages) - 1;  // the engine re-dirties every stage of a new list
            s->completed = s->Tag() >= 3 ? s->Tag() - 2 : 0;
        }
        fenceA = a.completed, fenceB = b.completed;
    }
    run.copiesStock = a.copies, run.copiesSrt = b.copies, run.cutsStock = a.cuts, run.cutsSrt = b.cuts;
    return run;
}

int main(int argc, char** argv) {
    CHECK(argc >= 2, "usage: srt_harness <flat game image>");
    g_dump = dumpimg::Load(argv[1]);
    CHECK(g_dump, "no image");
    g_fn = Grva(kFnCode.rva);
    g_desc = Grva(kDescCode.rva);
    CHECK(g_fn && codehash::Is(g_dump + g_fn, kFnCode), "SynFlushSrvTables is not the code we know (%X)", g_fn);
    CHECK(g_desc && codehash::Is(g_dump + g_desc, kDescCode), "ShaderVisibleDescRingAlloc is not the code we know (%X)", g_desc);
    g_devVt[0xC0 / 8] = (void*)&MockCopyDesc;
    g_listVt[0x100 / 8] = (void*)&MockSetTable;
    const Code code = Build();
    struct Case {
        uint32_t svCap;
        int mats, perList, lists;
        double spurious;
        int on;
        const char* what;
        int mode = 0, wine = 0;
    };
    const Case cases[] = {
        {4096, 4, 200, 20, 0.3, 1, "big ring, 4 materials (many repeats)"},
        {4096, 40, 200, 20, 0.3, 1, "big ring, 40 materials"},
        {300, 6, 150, 30, 0.5, 1, "tiny ring: cuts inside 118C10"},
        {200, 3, 300, 20, 0.8, 1, "tiny ring, 3 materials, many spurious dirties"},
        {4096, 4, 200, 10, 0.3, 0, "stats only (SRT = 2): never reuses"},
        {4096, 4, 200, 20, 0.3, 1, "vkd3d embedded planar (handle | 14), 4 mats", 1, 1},
        {300, 6, 150, 30, 0.5, 1, "vkd3d embedded planar, tiny ring", 1, 1},
        {4096, 4, 200, 20, 0.3, 1, "vkd3d embedded packed (handle | 1), 4 mats", 2, 1},
        {4096, 4, 200, 20, 0.3, 1, "vkd3d no embedded (heap object): stock only", 3, 1},
    };
    // SRT_HARNESS_MUTANT=1: the vkd3d planar case with the handle read raw (no decode) - must FAIL (proves the case bites)
    if (getenv("SRT_HARNESS_MUTANT")) {
        RunStream(code, 7919u + 4096, 4096, 4, 200, 20, 0.3, 1, 1, 0);
        printf("MUTANT SURVIVED\n");
        return 2;
    }
    uint64_t total = 0;
    for (const Case& k : cases)
        for (uint32_t seed = 1; seed <= 12; ++seed) {
            const cbvupload::SrtTestCounts c0 = cbvupload::TestGetSrt();
            (void)c0;
            const Run r = RunStream(code, seed * 7919u + k.svCap, k.svCap, k.mats, k.perList, k.lists, k.spurious, k.on, k.mode, k.wine);
            const cbvupload::SrtTestCounts c = cbvupload::TestGetSrt();
            if (!k.on) CHECK(r.copiesSrt == r.copiesStock, "stats-only arm copied differently (%llu vs %llu)", (unsigned long long)r.copiesSrt,
                             (unsigned long long)r.copiesStock);
            if (seed == 1)
                printf("  %-48s draws %llu | copies stock %llu, srt %llu (%.1f %% saved) | cuts %llu / %llu | srt tables %llu hits %llu full %llu nohandle %llu\n",
                       k.what, (unsigned long long)r.draws, (unsigned long long)r.copiesStock, (unsigned long long)r.copiesSrt,
                       r.copiesStock ? 100.0 * (double)(r.copiesStock - r.copiesSrt) / (double)r.copiesStock : 0.0, (unsigned long long)r.cutsStock,
                       (unsigned long long)r.cutsSrt, (unsigned long long)c.tables, (unsigned long long)c.hits, (unsigned long long)c.full,
                       (unsigned long long)c.noHandle);
            if (k.mode == 3) {
                CHECK(c.hits == 0 && r.copiesSrt == r.copiesStock, "%s: SRT compared heap-object bytes", k.what);
            } else {
                if (k.on && k.svCap > 1000 && k.mats <= 6) CHECK(r.copiesSrt < r.copiesStock, "%s: SRT saved no copies", k.what);
                if (k.on) CHECK(c.hits > 0, "%s: SRT reused nothing", k.what);
            }
            total += r.draws;
        }
    printf("ALL PASSED (%llu draws, every draw byte-identical SRV tables stock vs SRT, no bound table overwritten before close)\n",
           (unsigned long long)total);
    return 0;
}
