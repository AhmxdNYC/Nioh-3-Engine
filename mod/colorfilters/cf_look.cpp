// cf_look.cpp - the color filter's drawer (human #194016, TASK #194017; design notes/colorfilter-194017.md). Moved out of the Shader
// Optimizer (Nioh3FpsShaders.dll psoswap_look.inc) into Color Filters on the Pso tool (audit crossmod #1 / #3): the filter works with
// FpsShaders off, and no mod hosts another's feature.
//
// Every graphics PSO the engine creates (device or pipeline library) whose pixel shader is the game's LUT composite
// (dxbcpatch::IsComposite: RDEF has cbComposite + g_tLdrLut) is captured from the Pso tool's observer: a deep copy of its desc
// (shader blobs, input layout, root signature AddRef'd) and one reference on the game's PSO (its address is never reused while
// mapped; the tool holds no references). A worker patches the game's own PS bytecode with the current grade (on this machine;
// nothing game-derived ships) and creates a twin with the tool's create_raw (the runtime's original method: no hook sees the twin).
// The tool's command-list hook binds the twin while g_lookOn is 1 (bind_add gate). Off = the game's own PSO, untouched. Old twins
// stay alive (a command list may still reference them); a session makes a handful.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <string>
#include <vector>
#include "cf_look.h"
#include "cf_look_calc.h"
#include "../shared/abi/pso_abi.h"

namespace cflook {
namespace {

constexpr int kLookMax = 32;
constexpr int kLookTwinCap = 128;  // distinct grades per record over a session (a grade seen before reuses its twin)
constexpr const char* kOwner = "ColorFilters";

const Nioh3CoreApi* g_core = nullptr;
const N3PsoApi* g_pso = nullptr;
CurrentFn g_current = nullptr;
LogFn g_log = nullptr;
bool g_armed = false;

#define LOG(...)                       \
    do {                               \
        if (g_log) g_log(__VA_ARGS__); \
    } while (0)

struct LookRec {
    IUnknown* base = nullptr;      // the game's PSO (ID3D12PipelineState, our reference)
    IUnknown* dev = nullptr;       // our reference
    bool isStream = false;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC gd{};
    std::vector<uint8_t> blobs[5];                // gfx: VS PS DS HS GS copies
    std::vector<D3D12_INPUT_ELEMENT_DESC> il;
    std::vector<std::string> sem;
    std::vector<uint64_t> sbuf;                   // stream: subobject stream copy (pointers repointed into this record)
    std::vector<std::vector<uint8_t>> sblobs;     // stream shader copies
    size_t psOff = SIZE_MAX;                      // stream: offset of the PS D3D12_SHADER_BYTECODE in sbuf
    size_t ssize = 0;                             // stream: the game's SizeInBytes
    IUnknown* rootSig = nullptr;                  // AddRef'd
    std::vector<uint8_t> ps;                      // the game's PS bytecode
    int bind = 0;                                 // the tool's bind handle (0 = none: never bound)
    LONG gen = -1;                                // look generation the bound twin was built for (worker only)
    IUnknown* twins[kLookTwinCap] = {};
    dxbcpatch::Grade twinGrade[kLookTwinCap];
    int nTwins = 0;
};
LookRec* g_lookRec[kLookMax] = {};
volatile LONG g_lookN = 0;        // published records (written before the count)
volatile long g_lookOn = 0;       // 1 = bind twins (the bind map's gate)
SRWLOCK g_lookLock = SRWLOCK_INIT;
HANDLE g_lookEvent = nullptr;
volatile int64_t g_lookBinds = 0;
volatile LONG64 g_lookPatchUs = 0;
volatile LONG g_lookFails = 0, g_lookSkipped = 0, g_lookTwinsMade = 0;

bool SafeCopy(void* dst, const void* src, size_t n) {
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool PsIsComposite(const D3D12_SHADER_BYTECODE& ps, std::vector<uint8_t>& copy) {
    if (!ps.pShaderBytecode || ps.BytecodeLength < 32 || ps.BytecodeLength > (1u << 20)) return false;
    copy.resize(ps.BytecodeLength);
    if (!SafeCopy(copy.data(), ps.pShaderBytecode, ps.BytecodeLength)) return false;
    if (memcmp(copy.data(), "DXBC", 4) != 0) return false;
    return dxbcpatch::IsComposite(copy.data(), copy.size());
}

void Free(LookRec* r) {
    if (r->rootSig) r->rootSig->Release();
    if (r->dev) r->dev->Release();
    if (r->base) r->base->Release();
    delete r;
}

bool File(LookRec* r, const N3PsoCall* c) {
    void* base = nullptr;
    if (FAILED(static_cast<IUnknown*>(c->pso)->QueryInterface(d3dpso::kIID_Pso, &base)) || !base) return false;
    r->base = static_cast<IUnknown*>(base);
    AcquireSRWLockExclusive(&g_lookLock);
    const LONG n = g_lookN;
    bool ok = n < kLookMax;
    for (LONG i = 0; ok && i < n; ++i)
        if (g_lookRec[i]->base == r->base) ok = false;  // the same PSO again (library reload): keep the first
    if (ok) {
        r->bind = g_pso->bind_add(r->base, nullptr, &g_lookOn, 1, &g_lookBinds);
        g_lookRec[n] = r;
        MemoryBarrier();
        g_lookN = n + 1;
    }
    ReleaseSRWLockExclusive(&g_lookLock);
    if (!ok) return false;
    LOG("LOOK: composite PSO %p captured (%s, %s, PS %u bytes) - %ld so far%s", base, r->isStream ? "stream" : "graphics",
        c->from == N3PSO_FROM_LIBRARY ? "pipeline library" : "device", (unsigned)r->ps.size(), (long)(n + 1),
        r->bind ? "" : "; the bind map refused it, it stays stock");
    if (g_lookEvent) SetEvent(g_lookEvent);
    return true;
}

// the input layout's elements and semantic names copied into the record; false = unreadable / too many
bool CopyInputLayout(LookRec* r, D3D12_INPUT_LAYOUT_DESC& ild) {
    if (!ild.NumElements) {
        ild.pInputElementDescs = nullptr;
        return true;
    }
    if (ild.NumElements > 64 || !ild.pInputElementDescs || !r->il.empty()) return false;
    r->il.resize(ild.NumElements);
    if (!SafeCopy(r->il.data(), ild.pInputElementDescs, ild.NumElements * sizeof(D3D12_INPUT_ELEMENT_DESC))) return false;
    r->sem.resize(ild.NumElements);
    for (UINT i = 0; i < ild.NumElements; ++i) {
        char nm[64] = {};
        if (r->il[i].SemanticName) SafeCopy(nm, r->il[i].SemanticName, sizeof nm - 1);
        r->sem[i] = nm;
    }
    for (UINT i = 0; i < ild.NumElements; ++i) r->il[i].SemanticName = r->sem[i].c_str();
    ild.pInputElementDescs = r->il.data();
    return true;
}

void Keep(LookRec* r, void* device) {
    r->dev = static_cast<IUnknown*>(device);
    r->dev->AddRef();
}

void CaptureGfx(const N3PsoCall* c) {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC gd;
    if (!SafeCopy(&gd, c->desc, sizeof gd)) return;
    std::vector<uint8_t> ps;
    if (!PsIsComposite(gd.PS, ps)) return;
    if (gd.StreamOutput.NumEntries || gd.StreamOutput.NumStrides) {
        InterlockedIncrement(&g_lookSkipped);
        LOG("LOOK: composite PSO with stream output - left stock");
        return;
    }
    LookRec* r = new LookRec;
    r->gd = gd;
    r->ps = std::move(ps);
    D3D12_SHADER_BYTECODE* slots[5] = {&r->gd.VS, &r->gd.PS, &r->gd.DS, &r->gd.HS, &r->gd.GS};
    for (int i = 0; i < 5; ++i) {
        D3D12_SHADER_BYTECODE& s = *slots[i];
        if (!s.pShaderBytecode || !s.BytecodeLength) { s = {}; continue; }
        if (s.BytecodeLength > (16u << 20)) { delete r; return; }
        r->blobs[i].resize(s.BytecodeLength);
        if (!SafeCopy(r->blobs[i].data(), s.pShaderBytecode, s.BytecodeLength)) { delete r; return; }
        s = {r->blobs[i].data(), r->blobs[i].size()};
    }
    if (!CopyInputLayout(r, r->gd.InputLayout)) { delete r; return; }
    r->gd.CachedPSO = {};
    if (r->gd.pRootSignature) { r->rootSig = r->gd.pRootSignature; r->rootSig->AddRef(); }
    Keep(r, c->device);
    if (!File(r, c)) Free(r);
}

void CaptureStream(const N3PsoCall* c) {
    D3D12_PIPELINE_STATE_STREAM_DESC sd{};
    if (!SafeCopy(&sd, c->desc, sizeof sd) || !sd.pPipelineStateSubobjectStream || sd.SizeInBytes < 8 || sd.SizeInBytes > (1u << 20))
        return;
    std::vector<uint64_t> buf((sd.SizeInBytes + 7) / 8, 0);
    uint8_t* b = reinterpret_cast<uint8_t*>(buf.data());
    if (!SafeCopy(b, sd.pPipelineStateSubobjectStream, sd.SizeInBytes)) return;
    // pass 1: is the PS the composite? anything we cannot walk -> leave it stock
    const size_t psOff = FindPs(b, sd.SizeInBytes);
    if (psOff == SIZE_MAX) return;
    D3D12_SHADER_BYTECODE psbc;
    memcpy(&psbc, b + psOff, sizeof psbc);
    std::vector<uint8_t> ps;
    if (!PsIsComposite(psbc, ps)) return;
    LookRec* r = new LookRec;
    r->isStream = true;
    r->ps = std::move(ps);
    r->psOff = psOff;
    r->ssize = sd.SizeInBytes;
    r->sbuf = std::move(buf);
    b = reinterpret_cast<uint8_t*>(r->sbuf.data());
    // pass 2: deep copy every pointer the twin's create reads; pointers we do not copy -> stock
    bool skip = false;
    const bool ok = WalkStream(b, sd.SizeInBytes, [&](uint32_t type, size_t inner) {
        if (IsShaderSub(type)) {
            D3D12_SHADER_BYTECODE bc;
            memcpy(&bc, b + inner, sizeof bc);
            if (bc.pShaderBytecode && bc.BytecodeLength) {
                if (bc.BytecodeLength > (16u << 20)) return false;
                r->sblobs.emplace_back(bc.BytecodeLength);
                if (!SafeCopy(r->sblobs.back().data(), bc.pShaderBytecode, bc.BytecodeLength)) return false;
                bc.pShaderBytecode = r->sblobs.back().data();
                memcpy(b + inner, &bc, sizeof bc);
            }
        } else if (type == kSubRootSig) {
            IUnknown* rs = nullptr;
            memcpy(&rs, b + inner, sizeof rs);
            if (rs && !r->rootSig) { r->rootSig = rs; rs->AddRef(); }
        } else if (type == kSubInputLayout) {
            D3D12_INPUT_LAYOUT_DESC ild;
            memcpy(&ild, b + inner, sizeof ild);
            if (!CopyInputLayout(r, ild)) return false;
            memcpy(b + inner, &ild, sizeof ild);
        } else if (type == kSubStreamOutput) {
            D3D12_STREAM_OUTPUT_DESC so;
            memcpy(&so, b + inner, sizeof so);
            if (so.NumEntries || so.NumStrides) { skip = true; return false; }
        } else if (type == kSubViewInstancing) {
            D3D12_VIEW_INSTANCING_DESC vi;
            memcpy(&vi, b + inner, sizeof vi);
            if (vi.ViewInstanceCount) { skip = true; return false; }
        } else if (type == kSubSerializedRootSig) {  // a pointer we do not copy
            skip = true;
            return false;
        } else if (type == kSubCachedPso) {
            memset(b + inner, 0, sizeof(D3D12_CACHED_PIPELINE_STATE));
        }
        return true;
    });
    if (!ok) {
        if (skip) InterlockedIncrement(&g_lookSkipped);
        Free(r);
        return;
    }
    Keep(r, c->device);
    if (!File(r, c)) Free(r);
}

void Observe(void*, const N3PsoCall* c) {
    if (!c || !c->desc || !c->pso || !c->device) return;
    if (c->kind == N3PSO_GFX) CaptureGfx(c);
    else if (c->kind == N3PSO_STREAM) CaptureStream(c);
}

// Worker: the twin of one record for this grade (reused when built before), handed to the bind map.
bool Build(LookRec* r, const dxbcpatch::Grade& g, LONG gen) {
    r->gen = gen;
    const int have = FindTwin(r->twinGrade, r->nTwins, g);
    if (have >= 0) {
        g_pso->bind_alt(r->bind, r->twins[have]);
        return true;
    }
    std::vector<uint8_t> patched;
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    const bool ok = dxbcpatch::Patch(r->ps.data(), r->ps.size(), g, patched);
    QueryPerformanceCounter(&t1);
    InterlockedExchange64(&g_lookPatchUs, (LONG64)((t1.QuadPart - t0.QuadPart) * 1000000 / f.QuadPart));
    if (!ok) {
        InterlockedIncrement(&g_lookFails);
        LOG("LOOK: PSO %p: the composite shader has an unexpected form - left stock", (void*)r->base);
        g_pso->bind_alt(r->bind, nullptr);
        return false;
    }
    if (r->nTwins >= kLookTwinCap) {
        InterlockedIncrement(&g_lookFails);
        LOG("LOOK: PSO %p: %d different filter settings this session - restart the game for more", (void*)r->base, kLookTwinCap);
        return false;
    }
    void* alt = nullptr;
    int32_t hr;
    if (r->isStream) {
        std::vector<uint64_t> buf = r->sbuf;
        D3D12_SHADER_BYTECODE bc = {patched.data(), patched.size()};
        memcpy(reinterpret_cast<uint8_t*>(buf.data()) + r->psOff, &bc, sizeof bc);
        D3D12_PIPELINE_STATE_STREAM_DESC sd = {r->ssize, buf.data()};
        hr = g_pso->create_raw(N3PSO_STREAM, r->dev, &sd, &alt);
    } else {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC gd = r->gd;
        gd.PS = {patched.data(), patched.size()};
        hr = g_pso->create_raw(N3PSO_GFX, r->dev, &gd, &alt);
    }
    if (FAILED(hr) || !alt) {
        InterlockedIncrement(&g_lookFails);
        LOG("LOOK: PSO %p: the runtime refused the filtered twin (hr %08lX) - left stock", (void*)r->base, (unsigned long)hr);
        g_pso->bind_alt(r->bind, nullptr);
        return false;
    }
    r->twinGrade[r->nTwins] = g;
    r->twins[r->nTwins++] = static_cast<IUnknown*>(alt);
    InterlockedIncrement(&g_lookTwinsMade);
    g_pso->bind_alt(r->bind, alt);
    return true;
}

colorgrade::Settings FromCf(const N3CfSettings& c) {
    colorgrade::Settings s;
    s.filter = c.filter; s.saturation = c.saturation; s.contrast = c.contrast;
    s.brightness = c.brightness; s.warmth = c.warmth; s.sharpen = c.sharpen;
    return s;
}

// Polls Color Filters' look (its page, Mod Forge writing the ini, the mod turned on / off bump the generation) and new captures.
DWORD WINAPI Worker(void*) {
    LONG lastGen = -1, lastN = -1;
    ULONGLONG lastStats = GetTickCount64();
    for (;;) {
        WaitForSingleObject(g_lookEvent, 250);
        if (GetTickCount64() - lastStats >= 30000) {
            lastStats = GetTickCount64();
            char st[200];
            LOG("look: %s", Status(st, sizeof st));
        }
        N3CfSettings cs{};
        int32_t live = 0;
        const LONG gen = (LONG)g_current(&cs, &live);
        const LONG n = g_lookN;
        if (gen == lastGen && n == lastN) continue;
        const colorgrade::Settings s = FromCf(cs);
        bool on = false;
        const dxbcpatch::Grade g = PatchGrade(s, &on);
        if (!on) {
            InterlockedExchange(&g_lookOn, 0);  // Off is immediate: the game's own PSO from the next draw
            g_pso->bind_route(kOwner, 0);
        } else {
            int built = 0, ok = 0;
            for (LONG i = 0; i < n; ++i) {
                LookRec* r = g_lookRec[i];
                if (!r->bind || r->gen == gen) continue;
                ++built;
                if (Build(r, g, gen)) ++ok;
            }
            if (built)
                LOG("LOOK: %d of %d composite twin(s) built for filter generation %ld (patch %lld us)", ok, built, (long)gen,
                    (long long)g_lookPatchUs);
            g_pso->bind_route(kOwner, 1);  // route binds first, then publish
            InterlockedExchange(&g_lookOn, 1);
        }
        if (gen != lastGen)
            LOG("LOOK: filter generation %ld -> %s (%s, saturation %+d, contrast %+d, brightness %+d, warmth %+d, sharpen %d)", (long)gen,
                on ? "twins bound" : "game's own composite", colorgrade::kFilterNames[colorgrade::Sanitize(s).filter], s.saturation,
                s.contrast, s.brightness, s.warmth, s.sharpen);
        lastGen = gen;
        lastN = n;
    }
}

void ArmedCtx(int armed) {
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_set) g_core->ctx_set(N3CTX_LOOK_ARMED, armed ? 1 : 0);
}

}  // namespace

void Start(const Nioh3CoreApi* core, CurrentFn current, LogFn log) {
    g_core = core;
    g_current = current;
    g_log = log;
    N3CfSettings cs{};
    int32_t live = 0;
    if (current) current(&cs, &live);
    // Live = 1: arm every launch so the page can turn the filter on without a restart. Default 0 (regression #194439): a player
    // with the filter off keeps the stock boot path (nothing registered with the Pso tool for it).
    if (!current || !ShouldArm(live, FromCf(cs))) {
        ArmedCtx(0);
        LOG("LOOK: not armed ([Look] Live = 0 and the filter is off); the filter applies after one game restart once turned on");
        return;
    }
    uint32_t size = 0;
    const N3PsoApi* pso = NIOH3_CORE_HAS_V4(core) && core->svc_get
                              ? static_cast<const N3PsoApi*>(core->svc_get(N3_PSO_SVC, N3_PSO_VERSION, &size))
                              : nullptr;
    if (!pso || size < sizeof(N3PsoApi) || !pso->observe || !pso->create_raw || !pso->bind_add || !pso->bind_alt || !pso->bind_route) {
        ArmedCtx(0);
        LOG("LOOK: the Pso tool is not installed (no \"pso\" service v%d) - the color filter stays off", N3_PSO_VERSION);
        return;
    }
    g_pso = pso;
    if (core->svc_acquire) core->svc_acquire(N3_PSO_SVC, kOwner);
    g_lookEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE h = g_lookEvent ? CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr) : nullptr;
    if (!h || !pso->observe(50, &Observe, nullptr, kOwner)) {
        if (h) CloseHandle(h);  // the worker idles: nothing is ever captured
        ArmedCtx(0);
        LOG("LOOK: could not arm (worker or Pso observer refused) - the color filter stays off");
        return;
    }
    CloseHandle(h);
    g_armed = true;
    ArmedCtx(1);
    const colorgrade::Settings s = colorgrade::Sanitize(FromCf(cs));
    LOG("LOOK: color filter %s (saturation %+d, contrast %+d, brightness %+d, warmth %+d, sharpen %d)%s; composite PSOs are captured "
        "at creation through the Pso tool", colorgrade::kFilterNames[s.filter], s.saturation, s.contrast, s.brightness, s.warmth,
        s.sharpen, live ? ", [Look] Live = 1" : "");
}

bool Armed() { return g_armed; }

const char* Status(char* buf, size_t n) {
    if (!buf || !n) return "";
    if (!g_armed) {
        snprintf(buf, n, "not armed ([Look] Live = 0, or no Pso tool)");
        return buf;
    }
    snprintf(buf, n, "%s: %ld composite PSO(s), %ld twin(s) made, %ld failed, %ld skipped, %lld binds, patch %lld us",
             g_lookOn ? "ON" : "off", (long)g_lookN, (long)g_lookTwinsMade, (long)g_lookFails, (long)g_lookSkipped,
             (long long)g_lookBinds, (long long)g_lookPatchUs);
    return buf;
}

}  // namespace cflook
