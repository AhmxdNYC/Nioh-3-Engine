// pso_ptcl.cpp - Particle visibility / Particle size on the GPU particle path (was psoswap_ptcl.inc in Nioh3FpsShaders.dll; design
// notes/particle-visibility-material.md; the kernel patch is ../Nioh3EngineFix/src/particlepatch.h). EngineFix owns both rows, so
// it owns the twins; the Pso tool (shared/abi/pso_abi.h) reports the creates, creates the twins on the runtime's own method and
// binds them in its command-list hook.
//
// Every compute PSO (plain or stream) whose shader is one of the game's GPU particle vertex builders
// (particlepatch::IsParticleBuilder: cs_5_0, RDEF VertexBuffer + ParticleBuffer + nAlphaTest + matLookAt; 4 per build) is captured:
// a copy of its desc + CS bytecode, the root signature AddRef'd, the device and one reference on the game's PSO (its address is never
// reused while mapped) and one bind-map entry (gate g_ptclOn). A worker reads EngineFix's live levels (extraperf, every 250 ms),
// patches the game's own kernel on this machine (nothing game-derived ships) and creates a twin, one per (visibility, size) pair,
// reused when the slider comes back. Both at 100 = the game's own PSO. Twins stay alive (a command list may still reference them).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <cstring>
#include <vector>

#include "pso_ptcl.h"
#include "pso_client.h"
#include "pso_ptcl_calc.h"
#include "extraperf.h"
#include "../common/d3dpso.h"
#include "../Nioh3EngineFix/src/particlepatch.h"
#include "../shared/abi/pso_abi.h"

namespace psotool {
namespace {

constexpr int kPtclMax = 32;
constexpr int kPtclTwinCap = 25;  // 5 visibility x 5 size levels

struct PtclRec {
    IUnknown* base = nullptr;     // the game's PSO (ID3D12PipelineState, our reference)
    IUnknown* dev = nullptr;      // our reference
    bool isStream = false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC cd{};
    std::vector<uint64_t> sbuf;   // stream: subobject stream copy
    size_t csOff = SIZE_MAX;      // stream: offset of the CS D3D12_SHADER_BYTECODE in sbuf
    size_t ssize = 0;
    IUnknown* rootSig = nullptr;  // AddRef'd
    std::vector<uint8_t> code;    // the game's CS bytecode
    int bind = 0;                 // the Pso tool's bind-map handle
    bool hasAlt = false;          // a twin is bound for the published levels
    volatile LONG key = -1;       // (vis << 8 | size) the bound twin was built for
    IUnknown* twins[kPtclTwinCap] = {};
    int32_t twinKey[kPtclTwinCap] = {};
    particlepatch::Sites twinSites[kPtclTwinCap];
    particlepatch::Sites sites;   // patch sites of the bound twin (log / status)
    int nTwins = 0;
};

const N3PsoApi* g_api = nullptr;
lever::LogFn g_log = nullptr;
bool g_armed = false;
PtclRec* g_rec[kPtclMax] = {};
volatile LONG g_n = 0;
volatile long g_on = 0;  // the bind-map gate: 1 = bind twins
SRWLOCK g_lock = SRWLOCK_INIT;
HANDLE g_event = nullptr;
volatile int64_t g_binds = 0;
volatile LONG g_fails = 0, g_twinsMade = 0, g_alphaSites = 0, g_sizeSites = 0;
int g_bootVis = 100, g_bootSize = 100;

#define LOG(...)                                   \
    do {                                           \
        if (g_log) {                               \
            char _b[600];                          \
            snprintf(_b, sizeof _b, __VA_ARGS__);  \
            g_log("PTCL: %s", _b);                 \
        }                                          \
    } while (0)

bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsBuilder(const D3D12_SHADER_BYTECODE& cs, std::vector<uint8_t>& copy) {
    if (!cs.pShaderBytecode || cs.BytecodeLength < 64 || cs.BytecodeLength > (1u << 20)) return false;
    copy.resize(cs.BytecodeLength);
    if (!SafeCopy(copy.data(), cs.pShaderBytecode, cs.BytecodeLength)) return false;
    if (memcmp(copy.data(), "DXBC", 4) != 0) return false;
    return particlepatch::IsParticleBuilder(copy.data(), copy.size());
}

void Free(PtclRec* r) {
    if (r->rootSig) r->rootSig->Release();
    if (r->dev) r->dev->Release();
    if (r->base) r->base->Release();
    delete r;
}

bool File(PtclRec* r, const N3PsoCall* c) {
    void* base = nullptr;
    if (!c->pso || FAILED(static_cast<IUnknown*>(c->pso)->QueryInterface(d3dpso::kIID_Pso, &base)) || !base) return false;
    r->base = static_cast<IUnknown*>(base);
    static_cast<IUnknown*>(c->device)->AddRef();
    r->dev = static_cast<IUnknown*>(c->device);
    AcquireSRWLockExclusive(&g_lock);
    const LONG n = g_n;
    bool ok = n < kPtclMax;
    for (LONG i = 0; ok && i < n; ++i)
        if (g_rec[i]->base == r->base) ok = false;  // the same PSO again (library reload): keep the first
    if (ok) {
        r->bind = g_api->bind_add(r->base, nullptr, &g_on, 1, &g_binds);
        ok = r->bind > 0;
        if (!ok) LOG("bind map full - particle kernel PSO %p left stock", base);
    }
    if (ok) {
        g_rec[n] = r;
        MemoryBarrier();
        g_n = n + 1;
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (!ok) return false;
    LOG("particle kernel PSO %p captured (%s, CS %u bytes) - %ld so far", base, r->isStream ? "stream" : "compute",
        (unsigned)r->code.size(), (long)(n + 1));
    if (g_event) SetEvent(g_event);
    return true;
}

void CaptureCs(const N3PsoCall* c) {
    D3D12_COMPUTE_PIPELINE_STATE_DESC cd;
    if (!SafeCopy(&cd, c->desc, sizeof cd)) return;
    std::vector<uint8_t> code;
    if (!IsBuilder(cd.CS, code)) return;
    PtclRec* r = new PtclRec;
    r->cd = cd;
    r->code = std::move(code);
    r->cd.CS = {};
    r->cd.CachedPSO = {};
    if (r->cd.pRootSignature) { r->rootSig = r->cd.pRootSignature; r->rootSig->AddRef(); }
    if (!File(r, c)) Free(r);
}

// a stream with a CS subobject: only root signature / CS / node mask / flags / cached PSO are accepted (else stock)
void CaptureStream(const N3PsoCall* c) {
    D3D12_PIPELINE_STATE_STREAM_DESC sd{};
    if (!SafeCopy(&sd, c->desc, sizeof sd) || !sd.pPipelineStateSubobjectStream || sd.SizeInBytes < 8 || sd.SizeInBytes > (1u << 16))
        return;
    std::vector<uint64_t> buf((sd.SizeInBytes + 7) / 8, 0);
    uint8_t* b = reinterpret_cast<uint8_t*>(buf.data());
    if (!SafeCopy(b, sd.pPipelineStateSubobjectStream, sd.SizeInBytes)) return;
    size_t pos = 0, csOff = SIZE_MAX;
    std::vector<uint8_t> code;
    IUnknown* rs = nullptr;
    while (pos + 4 <= sd.SizeInBytes) {
        uint32_t type;
        memcpy(&type, b + pos, 4);
        size_t isz, ial;
        if (!d3dpso::InnerLayout(type, isz, ial, true)) return;
        const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
        const size_t next = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
        if (inner + isz > sd.SizeInBytes) return;
        if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CS) {
            D3D12_SHADER_BYTECODE bc;
            memcpy(&bc, b + inner, sizeof bc);
            if (!IsBuilder(bc, code)) return;
            csOff = inner;
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE) {
            memcpy(&rs, b + inner, sizeof rs);
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO) {
            memset(b + inner, 0, sizeof(D3D12_CACHED_PIPELINE_STATE));
        } else if (type != D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_NODE_MASK && type != D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_FLAGS) {
            return;  // a compute stream with something we do not copy (or a graphics stream): stock
        }
        pos = next;
    }
    if (csOff == SIZE_MAX) return;
    PtclRec* r = new PtclRec;
    r->isStream = true;
    r->code = std::move(code);
    r->csOff = csOff;
    r->ssize = sd.SizeInBytes;
    r->sbuf = std::move(buf);
    if (rs) { r->rootSig = rs; rs->AddRef(); }
    if (!File(r, c)) Free(r);
}

void Observe(void*, const N3PsoCall* c) {
    if (!c->desc || !c->pso || !c->device) return;
    if (c->kind == N3PSO_CS) CaptureCs(c);
    else if (c->kind == N3PSO_STREAM) CaptureStream(c);
}

bool Build(PtclRec* r, int vis, int size) {
    const int32_t key = ptclcalc::Key(vis, size);
    const int have = ptclcalc::FindTwin(r->twinKey, r->nTwins, key);
    if (have >= 0) {
        r->sites = r->twinSites[have];
        g_api->bind_alt(r->bind, r->twins[have]);
        r->hasAlt = true;
        r->key = key;
        return true;
    }
    r->key = key;  // the previous twin stays bound until this one is ready
    auto refuse = [&]() {
        InterlockedIncrement(&g_fails);
        g_api->bind_alt(r->bind, nullptr);
        r->hasAlt = false;
        return false;
    };
    if (r->nTwins >= kPtclTwinCap) return refuse();
    std::vector<uint8_t> patched;
    particlepatch::Sites st;
    if (!particlepatch::PatchParticleBuilder(r->code.data(), r->code.size(), vis / 100.0f, size / 100.0f, patched, &st)) {
        LOG("PSO %p: the particle kernel has an unexpected form - left stock", (void*)r->base);
        return refuse();
    }
    void* alt = nullptr;
    int32_t hr;
    if (r->isStream) {
        std::vector<uint64_t> buf = r->sbuf;
        D3D12_SHADER_BYTECODE bc = {patched.data(), patched.size()};
        memcpy(reinterpret_cast<uint8_t*>(buf.data()) + r->csOff, &bc, sizeof bc);
        D3D12_PIPELINE_STATE_STREAM_DESC sd = {r->ssize, buf.data()};
        hr = g_api->create_raw(N3PSO_STREAM, r->dev, &sd, &alt);
    } else {
        D3D12_COMPUTE_PIPELINE_STATE_DESC cd = r->cd;
        cd.CS = {patched.data(), patched.size()};
        hr = g_api->create_raw(N3PSO_CS, r->dev, &cd, &alt);
    }
    if (FAILED(hr) || !alt) {
        LOG("PSO %p: the runtime refused the particle twin (hr %08lX) - left stock", (void*)r->base, (unsigned long)hr);
        return refuse();
    }
    r->twinKey[r->nTwins] = key;
    r->twinSites[r->nTwins] = st;
    r->twins[r->nTwins++] = static_cast<IUnknown*>(alt);
    r->sites = st;
    InterlockedIncrement(&g_twinsMade);
    LOG("PSO %p (CS %u bytes): twin for visibility %d%% size %d%% - alpha sites %d, size sites %d", (void*)r->base,
        (unsigned)r->code.size(), vis, size, st.alpha, st.scale);
    g_api->bind_alt(r->bind, alt);
    r->hasAlt = true;
    return true;
}

DWORD WINAPI Worker(void*) {
    int lastV = -1, lastS = -1;
    LONG lastN = -1;
    for (;;) {
        WaitForSingleObject(g_event, 250);
        int vis, size;
        ptclcalc::Levels(extraperf::PvisAvailable(), extraperf::PvisPct(), extraperf::PsizePct(), &vis, &size);
        const LONG n = g_n;
        if (vis == lastV && size == lastS && n == lastN) continue;
        const bool on = ptclcalc::On(vis, size);
        if (!on) {
            InterlockedExchange(&g_on, 0);  // off is immediate: the game's own kernels from the next dispatch
            g_api->bind_route("EngineFix.ptcl", 0);
        } else {
            const int32_t key = ptclcalc::Key(vis, size);
            int built = 0, ok = 0;
            for (LONG i = 0; i < n; ++i) {
                PtclRec* r = g_rec[i];
                if (r->key == key) continue;
                ++built;
                if (Build(r, vis, size)) ++ok;
            }
            // totals over every kernel's bound twin (expected 3.00.02 / day1: alpha 51 = 17+16+17+1, size 8 = 4 x 2)
            LONG ta = 0, ts = 0;
            for (LONG i = 0; i < n; ++i)
                if (g_rec[i]->hasAlt) { ta += g_rec[i]->sites.alpha; ts += g_rec[i]->sites.scale; }
            InterlockedExchange(&g_alphaSites, ta);
            InterlockedExchange(&g_sizeSites, ts);
            if (built)
                LOG("%d of %d particle twin(s) ready for visibility %d%% size %d%% (all kernels: alpha sites %ld, size sites %ld)", ok,
                    built, vis, size, (long)ta, (long)ts);
            g_api->bind_route("EngineFix.ptcl", 1);  // route binds first, then publish
            InterlockedExchange(&g_on, 1);
        }
        if (vis != lastV || size != lastS) LOG("particle visibility %d%%, size %d%% -> %s", vis, size, on ? "twins bound" : "game kernels");
        lastV = vis; lastS = size; lastN = n;
    }
}

}  // namespace

bool PtclWanted(const wchar_t* ini) {
    auto rd = [&](const wchar_t* k, int def) { return (int)GetPrivateProfileIntW(L"ExtraPerf", k, def, ini); };
    return ptclcalc::Arm(rd(L"ParticleLive", 0), rd(L"ParticleVisibility", 100), rd(L"ParticleSize", 100));
}

void PtclStart(const N3PsoApi* api, lever::LogFn log, const wchar_t* ini) {
    g_log = log;
    if (!api || g_armed) return;
    g_api = api;
    auto rd = [&](const wchar_t* k, int def) { return (int)GetPrivateProfileIntW(L"ExtraPerf", k, def, ini); };
    g_bootVis = rd(L"ParticleVisibility", 100);
    g_bootSize = rd(L"ParticleSize", 100);
    const int live = rd(L"ParticleLive", 0);
    if (!ptclcalc::Arm(live, g_bootVis, g_bootSize)) return;
    g_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_event) return;
    if (!api->observe(60, &Observe, nullptr, "EngineFix.ptcl")) {
        LOG("the Pso tool refused the observer - particle kernels stay stock");
        return;
    }
    if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h);
    else return;
    g_armed = true;
    LOG("GPU particle kernels armed (visibility %d%%, size %d%%%s); the 4 vertex builders are captured at creation", g_bootVis,
        g_bootSize, live ? ", ParticleLive = 1" : "");
}

bool PtclArmed() { return g_armed; }
const char* PtclStatus(char* buf, size_t n) {
    if (!buf || !n) return "";
    if (!g_armed) {
        snprintf(buf, n, "not armed (visibility and size 100 at launch, ParticleLive = 0, or no Pso tool)");
        return buf;
    }
    snprintf(buf, n, "%s: %ld kernel PSO(s), %ld twin(s) made, %ld failed, %lld binds, alpha sites %ld, size sites %ld (all kernels)",
             g_on ? "ON" : "off", (long)g_n, (long)g_twinsMade, (long)g_fails, (long long)g_binds, (long)g_alphaSites,
             (long)g_sizeSites);
    return buf;
}

}  // namespace psotool
