// psoswap_ptcl.inc - Particle visibility / Particle size on the GPU particle path. Included by psoswap.cpp (needs its
// internals). Design: notes/particle-visibility-material.md; the kernel patch is ../Nioh3EngineFix/src/particlepatch.h.
//
// At PSO creation every compute PSO whose shader is one of the game's GPU particle vertex builders
// (particlepatch::IsParticleBuilder: cs_5_0, RDEF VertexBuffer + ParticleBuffer + nAlphaTest + matLookAt; 4 per build) is
// captured: a copy of its desc + CS bytecode, the root signature AddRef'd and one reference on the game's PSO (its address
// is never reused while mapped). A worker thread reads the two levels (ASI export Nioh3EngineFix_ParticleLook, polled
// every 250 ms; the boot ini when the export is missing), patches the game's own kernel on this machine (nothing
// game-derived ships) and creates a twin through the runtime's original method, one per (alpha, size) pair, reused when
// the slider comes back. gpuopt's SetPipelineState / Reset / ClearState hook binds the twin (HotMap) while a level is
// below 100. Both at 100 = the game's own PSO, untouched. Twins stay alive (a command list may still reference them).
//
// Armed (PSO creation hooked for it) only when ParticleVisibility or ParticleSize is below 100 at launch, or
// [ExtraPerf] ParticleLive = 1, so a player who never uses the rows keeps today's boot path (regression #194439).

constexpr int kPtclMax = 32;
constexpr int kPtclTwinCap = 25;  // 5 visibility x 5 size levels

struct PtclRec {
    IUnknown* base = nullptr;      // the game's PSO (our reference)
    ID3D12Device* dev = nullptr;   // our reference
    CreateCsFn cs = nullptr;       // the runtime's original method
    CreateStreamFn stream = nullptr;
    bool isStream = false;
    D3D12_COMPUTE_PIPELINE_STATE_DESC cd{};
    std::vector<uint64_t> sbuf;    // stream: subobject stream copy
    size_t csOff = SIZE_MAX;       // stream: offset of the CS D3D12_SHADER_BYTECODE in sbuf
    size_t ssize = 0;
    IUnknown* rootSig = nullptr;   // AddRef'd
    std::vector<uint8_t> code;     // the game's CS bytecode
    volatile uintptr_t alt = 0;    // twin for the published levels (0 = none / refused)
    volatile LONG key = -1;        // (alpha pct << 8 | size pct) alt was built for
    IUnknown* twins[kPtclTwinCap] = {};
    LONG twinKey[kPtclTwinCap] = {};
    particlepatch::Sites twinSites[kPtclTwinCap];
    particlepatch::Sites sites;    // patch sites of the bound twin (log / status)
    int nTwins = 0;
};
PtclRec* g_ptclRec[kPtclMax] = {};
volatile LONG g_ptclN = 0;
volatile LONG g_ptclOn = 0;          // 1 = bind twins
volatile LONG g_ptclVis = 100, g_ptclSize = 100;  // boot ini values (used when the ASI export is missing)
SRWLOCK g_ptclLock = SRWLOCK_INIT;
HANDLE g_ptclEvent = nullptr;
volatile LONG64 g_ptclBinds = 0;
volatile LONG g_ptclFails = 0, g_ptclTwinsMade = 0, g_ptclSkipped = 0, g_ptclAlphaSites = 0, g_ptclSizeSites = 0;

bool PtclIsBuilder(const D3D12_SHADER_BYTECODE& cs, std::vector<uint8_t>& copy) {
    if (!cs.pShaderBytecode || cs.BytecodeLength < 64 || cs.BytecodeLength > (1u << 20)) return false;
    copy.resize(cs.BytecodeLength);
    if (!SafeCopy(copy.data(), cs.pShaderBytecode, cs.BytecodeLength)) return false;
    if (memcmp(copy.data(), "DXBC", 4) != 0) return false;
    return particlepatch::IsParticleBuilder(copy.data(), copy.size());
}

void PtclFree(PtclRec* r) {
    if (r->rootSig) r->rootSig->Release();
    if (r->dev) r->dev->Release();
    if (r->base) r->base->Release();
    delete r;
}

bool PtclFile(PtclRec* r, void** pp) {
    void* basePtr = nullptr;
    if (!pp || !SafeCopy(&basePtr, pp, sizeof basePtr) || !basePtr) return false;
    void* base = nullptr;
    if (FAILED(static_cast<IUnknown*>(basePtr)->QueryInterface(kIID_Pso, &base)) || !base) return false;
    r->base = static_cast<IUnknown*>(base);
    AcquireSRWLockExclusive(&g_ptclLock);
    const LONG n = g_ptclN;
    bool ok = n < kPtclMax;
    for (LONG i = 0; ok && i < n; ++i)
        if (g_ptclRec[i]->base == r->base) ok = false;
    if (ok) {
        g_ptclRec[n] = r;
        MemoryBarrier();
        g_ptclN = n + 1;
    }
    ReleaseSRWLockExclusive(&g_ptclLock);
    if (!ok) return false;
    LOG("PTCL: particle kernel PSO %p captured (%s, CS %u bytes) - %ld so far", base, r->isStream ? "stream" : "compute",
        (unsigned)r->code.size(), (long)(n + 1));
    if (g_ptclEvent) SetEvent(g_ptclEvent);
    return true;
}

void PtclCaptureCs(CreateCsFn create, ID3D12Device* dev, const D3D12_COMPUTE_PIPELINE_STATE_DESC* d, void** pp) {
    if (!g_cfg.ptcl || !create || !dev || !d) return;
    D3D12_COMPUTE_PIPELINE_STATE_DESC cd;
    if (!SafeCopy(&cd, d, sizeof cd)) return;
    std::vector<uint8_t> code;
    if (!PtclIsBuilder(cd.CS, code)) return;
    PtclRec* r = new PtclRec;
    r->cs = create;
    r->cd = cd;
    r->code = std::move(code);
    r->cd.CS = {};
    r->cd.CachedPSO = {};
    if (r->cd.pRootSignature) { r->rootSig = r->cd.pRootSignature; r->rootSig->AddRef(); }
    r->dev = dev;
    dev->AddRef();
    if (!PtclFile(r, pp)) PtclFree(r);
}

// a stream with a CS subobject: only root signature / CS / node mask / flags / cached PSO are accepted (else stock)
void PtclCaptureStream(CreateStreamFn create, ID3D12Device* dev, const D3D12_PIPELINE_STATE_STREAM_DESC* d, void** pp) {
    if (!g_cfg.ptcl || !create || !dev || !d) return;
    D3D12_PIPELINE_STATE_STREAM_DESC sd{};
    if (!SafeCopy(&sd, d, sizeof sd) || !sd.pPipelineStateSubobjectStream || sd.SizeInBytes < 8 || sd.SizeInBytes > (1u << 16))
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
            if (!PtclIsBuilder(bc, code)) return;
            csOff = inner;
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE) {
            memcpy(&rs, b + inner, sizeof rs);
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO) {
            memset(b + inner, 0, sizeof(D3D12_CACHED_PIPELINE_STATE));
        } else if (type != D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_NODE_MASK && type != D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_FLAGS) {
            return;  // a compute stream with something we do not copy: stock
        }
        pos = next;
    }
    if (csOff == SIZE_MAX) return;
    PtclRec* r = new PtclRec;
    r->isStream = true;
    r->stream = create;
    r->code = std::move(code);
    r->csOff = csOff;
    r->ssize = sd.SizeInBytes;
    r->sbuf = std::move(buf);
    if (rs) { r->rootSig = rs; rs->AddRef(); }
    r->dev = dev;
    dev->AddRef();
    if (!PtclFile(r, pp)) PtclFree(r);
}

HRESULT PtclCreateCs(CreateCsFn f, ID3D12Device* dev, const D3D12_COMPUTE_PIPELINE_STATE_DESC* d, void** alt) {
    __try { return f(dev, d, kIID_Pso, alt); } __except (EXCEPTION_EXECUTE_HANDLER) { return E_UNEXPECTED; }
}
HRESULT PtclCreateStream(CreateStreamFn f, ID3D12Device* dev, const D3D12_PIPELINE_STATE_STREAM_DESC* d, void** alt) {
    __try { return f(dev, d, kIID_Pso, alt); } __except (EXCEPTION_EXECUTE_HANDLER) { return E_UNEXPECTED; }
}

bool PtclBuild(PtclRec* r, int vis, int size) {
    const LONG key = (LONG)(vis << 8 | size);
    for (int i = 0; i < r->nTwins; ++i)
        if (r->twinKey[i] == key) {
            r->sites = r->twinSites[i];
            r->alt = (uintptr_t)r->twins[i];
            r->key = key;
            return true;
        }
    r->key = key;  // the previous twin stays bound until this one is ready
    if (r->nTwins >= kPtclTwinCap) { InterlockedIncrement(&g_ptclFails); r->alt = 0; return false; }
    std::vector<uint8_t> patched;
    particlepatch::Sites st;
    if (!particlepatch::PatchParticleBuilder(r->code.data(), r->code.size(), vis / 100.0f, size / 100.0f, patched, &st)) {
        InterlockedIncrement(&g_ptclFails);
        LOG("PTCL: PSO %p: the particle kernel has an unexpected form - left stock", (void*)r->base);
        r->alt = 0;
        return false;
    }
    void* alt = nullptr;
    HRESULT hr;
    ++t_depth;
    if (r->isStream) {
        std::vector<uint64_t> buf = r->sbuf;
        D3D12_SHADER_BYTECODE bc = {patched.data(), patched.size()};
        memcpy(reinterpret_cast<uint8_t*>(buf.data()) + r->csOff, &bc, sizeof bc);
        D3D12_PIPELINE_STATE_STREAM_DESC sd = {r->ssize, buf.data()};
        hr = PtclCreateStream(r->stream, r->dev, &sd, &alt);
    } else {
        D3D12_COMPUTE_PIPELINE_STATE_DESC cd = r->cd;
        cd.CS = {patched.data(), patched.size()};
        hr = PtclCreateCs(r->cs, r->dev, &cd, &alt);
    }
    --t_depth;
    if (FAILED(hr) || !alt) {
        InterlockedIncrement(&g_ptclFails);
        LOG("PTCL: PSO %p: the runtime refused the particle twin (hr %08lX) - left stock", (void*)r->base, (unsigned long)hr);
        r->alt = 0;
        return false;
    }
    r->twinKey[r->nTwins] = key;
    r->twinSites[r->nTwins] = st;
    r->twins[r->nTwins++] = static_cast<IUnknown*>(alt);
    r->sites = st;
    InterlockedIncrement(&g_ptclTwinsMade);
    LOG("PTCL: PSO %p (CS %u bytes): twin for visibility %d%% size %d%% - alpha sites %d, size sites %d", (void*)r->base,
        (unsigned)r->code.size(), vis, size, st.alpha, st.scale);
    r->alt = (uintptr_t)alt;
    return true;
}

// the live levels: the ASI's export (menu / remote / Shrine changes), else the boot ini
void PtclLevels(int& vis, int& size) {
    using Fn = int (*)(int*, int*);
    static Fn fn = nullptr;
    static int tries = 0;
    if (!fn && tries < 40) {  // the ASI is loaded before the shader DLL; a few retries cover an odd load order
        ++tries;
        HMODULE h = N3ModA("Nioh3EngineFix");
        fn = h ? reinterpret_cast<Fn>(GetProcAddress(h, "Nioh3EngineFix_ParticleLook")) : nullptr;
    }
    vis = (int)g_ptclVis;
    size = (int)g_ptclSize;
    if (fn) {
        int v = 100, s = 100;
        if (fn(&v, &s)) { vis = v; size = s; }
    }
    vis = vis < 1 ? 1 : vis > 100 ? 100 : vis;
    size = size < 10 ? 10 : size > 100 ? 100 : size;
}

void PtclSetBind(bool on);
DWORD WINAPI PtclThread(void*) {
    int lastV = -1, lastS = -1;
    LONG lastN = -1;
    for (;;) {
        WaitForSingleObject(g_ptclEvent, 250);
        int vis, size;
        PtclLevels(vis, size);
        const LONG n = g_ptclN;
        if (vis == lastV && size == lastS && n == lastN) continue;
        const bool on = vis < 100 || size < 100;
        if (!on) {
            InterlockedExchange(&g_ptclOn, 0);  // off is immediate: the game's own kernels from the next dispatch
            PtclSetBind(false);
        } else {
            const LONG key = (LONG)(vis << 8 | size);
            int built = 0, ok = 0;
            for (LONG i = 0; i < n; ++i) {
                PtclRec* r = g_ptclRec[i];
                if (r->key == key) continue;
                ++built;
                if (PtclBuild(r, vis, size)) ++ok;
            }
            // totals over every kernel's bound twin (expected 3.00.02 / day1: alpha 51 = 17+16+17+1, size 8 = 4 x 2)
            LONG ta = 0, ts = 0;
            for (LONG i = 0; i < n; ++i)
                if (g_ptclRec[i]->alt) { ta += g_ptclRec[i]->sites.alpha; ts += g_ptclRec[i]->sites.scale; }
            InterlockedExchange(&g_ptclAlphaSites, ta);
            InterlockedExchange(&g_ptclSizeSites, ts);
            if (built)
                LOG("PTCL: %d of %d particle twin(s) ready for visibility %d%% size %d%% (all kernels: alpha sites %ld, size sites %ld)",
                    ok, built, vis, size, (long)ta, (long)ts);
            PtclSetBind(true);  // route binds first, then publish
            InterlockedExchange(&g_ptclOn, 1);
        }
        if (vis != lastV || size != lastS) LOG("PTCL: particle visibility %d%%, size %d%% -> %s", vis, size, on ? "twins bound" : "game kernels");
        lastV = vis; lastS = size; lastN = n;
    }
}

void PtclStart(const std::wstring& ini) {
    auto rd = [&](const wchar_t* k, int def) { return (int)GetPrivateProfileIntW(L"ExtraPerf", k, def, ini.c_str()); };
    g_ptclVis = rd(L"ParticleVisibility", 100);
    g_ptclSize = rd(L"ParticleSize", 100);
    const int live = rd(L"ParticleLive", 0);
    g_cfg.ptcl = (live || g_ptclVis < 100 || g_ptclSize < 100) ? 1 : 0;
    if (!g_cfg.ptcl) return;
    g_ptclEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_ptclEvent) { g_cfg.ptcl = 0; return; }
    if (HANDLE h = CreateThread(nullptr, 0, PtclThread, nullptr, 0, nullptr)) CloseHandle(h);
    else { g_cfg.ptcl = 0; return; }
    LOG("PTCL: GPU particle kernels armed (visibility %ld%%, size %ld%%%s); the 4 vertex builders are captured at creation",
        (long)g_ptclVis, (long)g_ptclSize, live ? ", ParticleLive = 1" : "");
}
