// psoswap_look.inc - [Look] color filter (human #194016, TASK #194017). Included by psoswap.cpp (needs its internals).
// Design: notes/colorfilter-194017.md.
//
// At PSO creation every graphics PSO whose pixel shader is the game's LUT composite (dxbcpatch::IsComposite: RDEF has
// cbComposite + g_tLdrLut) is captured: a deep copy of its desc (shader blobs, input layout, root signature AddRef'd) and
// one reference on the game's PSO (so its address is never reused while mapped). A worker thread patches the game's own
// PS bytecode with the current grade (dxbcpatch::Patch, on this machine; nothing game-derived ships) and creates a twin
// PSO through the runtime's original create method. gpuopt's SetPipelineState / Reset / ClearState hook binds the twin
// while the filter is on (LookMap). Off = g_lookOn 0 = the game's own PSO, untouched. Old twins stay alive (never
// released while a command list may still reference them); a session makes a handful.

constexpr int kLookMax = 32;
constexpr int kLookTwinCap = 128;  // distinct grades per record over a session (a grade seen before reuses its twin)

struct LookRec {
    IUnknown* base = nullptr;      // the game's PSO (ID3D12PipelineState, our reference)
    ID3D12Device* dev = nullptr;   // our reference
    CreateGfxFn gfx = nullptr;     // the runtime's original method (no hook of ours or anyone else's sees the twin)
    CreateStreamFn stream = nullptr;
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
    volatile uintptr_t alt = 0;                   // twin for the published grade (0 = none yet / patch refused)
    volatile LONG gen = -1;                       // grade generation alt was built for
    IUnknown* twins[kLookTwinCap] = {};
    dxbcpatch::Grade twinGrade[kLookTwinCap];
    int nTwins = 0;
};
LookRec* g_lookRec[kLookMax] = {};
volatile LONG g_lookN = 0;        // published records (base written before the count)
volatile LONG g_lookOn = 0;       // 1 = bind twins
volatile LONG g_lookGen = 0;      // bumped by every LookApply
dxbcpatch::Grade g_lookGrade;     // guarded by g_lookLock
bool g_lookWantOn = false;        // guarded by g_lookLock
SRWLOCK g_lookLock = SRWLOCK_INIT;
HANDLE g_lookEvent = nullptr;
volatile LONG64 g_lookBinds = 0, g_lookPatchUs = 0;
volatile LONG g_lookFails = 0, g_lookSkipped = 0, g_lookTwinsMade = 0;

bool LookPsIsComposite(const D3D12_SHADER_BYTECODE& ps, std::vector<uint8_t>& copy) {
    if (!ps.pShaderBytecode || ps.BytecodeLength < 32 || ps.BytecodeLength > (1u << 20)) return false;
    copy.resize(ps.BytecodeLength);
    if (!SafeCopy(copy.data(), ps.pShaderBytecode, ps.BytecodeLength)) return false;
    if (memcmp(copy.data(), "DXBC", 4) != 0) return false;
    return dxbcpatch::IsComposite(copy.data(), copy.size());
}

bool LookFile(LookRec* r, void** pp) {
    void* basePtr = nullptr;
    if (!pp || !SafeCopy(&basePtr, pp, sizeof basePtr) || !basePtr) return false;
    void* base = nullptr;
    if (FAILED(static_cast<IUnknown*>(basePtr)->QueryInterface(kIID_Pso, &base)) || !base) return false;
    r->base = static_cast<IUnknown*>(base);
    AcquireSRWLockExclusive(&g_lookLock);
    const LONG n = g_lookN;
    bool ok = n < kLookMax;
    for (LONG i = 0; ok && i < n; ++i)
        if (g_lookRec[i]->base == r->base) ok = false;  // the same PSO again (library reload): keep the first
    if (ok) {
        g_lookRec[n] = r;
        MemoryBarrier();
        g_lookN = n + 1;
    }
    ReleaseSRWLockExclusive(&g_lookLock);
    if (!ok) return false;
    LOG("LOOK: composite PSO %p captured (%s, PS %u bytes) - %ld so far", base, r->isStream ? "stream" : "graphics",
        (unsigned)r->ps.size(), (long)(n + 1));
    if (g_lookEvent) SetEvent(g_lookEvent);
    return true;
}
void LookFree(LookRec* r) {
    if (r->rootSig) r->rootSig->Release();
    if (r->dev) r->dev->Release();
    if (r->base) r->base->Release();
    delete r;
}

void LookCaptureGfx(CreateGfxFn create, ID3D12Device* dev, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d, void** pp) {
    if (!g_cfg.look || !create || !dev || !d) return;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC gd;
    if (!SafeCopy(&gd, d, sizeof gd)) return;
    std::vector<uint8_t> ps;
    if (!LookPsIsComposite(gd.PS, ps)) return;
    if (gd.StreamOutput.NumEntries || gd.StreamOutput.NumStrides) {
        InterlockedIncrement(&g_lookSkipped);
        LOG("LOOK: composite PSO with stream output - left stock");
        return;
    }
    LookRec* r = new LookRec;
    r->gfx = create;
    r->gd = gd;
    r->ps = ps;
    D3D12_SHADER_BYTECODE* slots[5] = {&r->gd.VS, &r->gd.PS, &r->gd.DS, &r->gd.HS, &r->gd.GS};
    for (int i = 0; i < 5; ++i) {
        D3D12_SHADER_BYTECODE& s = *slots[i];
        if (!s.pShaderBytecode || !s.BytecodeLength) { s = {}; continue; }
        if (s.BytecodeLength > (16u << 20)) { delete r; return; }
        r->blobs[i].resize(s.BytecodeLength);
        if (!SafeCopy(r->blobs[i].data(), s.pShaderBytecode, s.BytecodeLength)) { delete r; return; }
        s = {r->blobs[i].data(), r->blobs[i].size()};
    }
    const UINT ne = r->gd.InputLayout.NumElements;
    if (ne) {
        if (ne > 64 || !r->gd.InputLayout.pInputElementDescs) { delete r; return; }
        r->il.resize(ne);
        if (!SafeCopy(r->il.data(), r->gd.InputLayout.pInputElementDescs, ne * sizeof(D3D12_INPUT_ELEMENT_DESC))) { delete r; return; }
        r->sem.resize(ne);
        for (UINT i = 0; i < ne; ++i) {
            char nm[64] = {};
            if (r->il[i].SemanticName) SafeCopy(nm, r->il[i].SemanticName, sizeof nm - 1);
            r->sem[i] = nm;
        }
        for (UINT i = 0; i < ne; ++i) r->il[i].SemanticName = r->sem[i].c_str();
        r->gd.InputLayout.pInputElementDescs = r->il.data();
    } else {
        r->gd.InputLayout.pInputElementDescs = nullptr;
    }
    r->gd.CachedPSO = {};
    if (r->gd.pRootSignature) { r->rootSig = r->gd.pRootSignature; r->rootSig->AddRef(); }
    r->dev = dev;
    dev->AddRef();
    if (!LookFile(r, pp)) LookFree(r);
}

void LookCaptureStream(CreateStreamFn create, ID3D12Device* dev, const D3D12_PIPELINE_STATE_STREAM_DESC* d, void** pp) {
    if (!g_cfg.look || !create || !dev || !d) return;
    D3D12_PIPELINE_STATE_STREAM_DESC sd{};
    if (!SafeCopy(&sd, d, sizeof sd) || !sd.pPipelineStateSubobjectStream || sd.SizeInBytes < 8 || sd.SizeInBytes > (1u << 20))
        return;
    std::vector<uint64_t> buf((sd.SizeInBytes + 7) / 8, 0);
    uint8_t* b = reinterpret_cast<uint8_t*>(buf.data());
    if (!SafeCopy(b, sd.pPipelineStateSubobjectStream, sd.SizeInBytes)) return;
    // pass 1: is the PS the composite? anything with pointers we do not copy -> leave it stock
    size_t pos = 0, psOff = SIZE_MAX;
    std::vector<uint8_t> ps;
    while (pos + 4 <= sd.SizeInBytes) {
        uint32_t type;
        memcpy(&type, b + pos, 4);
        size_t isz, ial;
        if (!d3dpso::InnerLayout(type, isz, ial, true)) return;
        const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
        const size_t next = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
        if (inner + isz > sd.SizeInBytes) return;
        if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS) {
            D3D12_SHADER_BYTECODE bc;
            memcpy(&bc, b + inner, sizeof bc);
            if (!LookPsIsComposite(bc, ps)) return;
            psOff = inner;
        }
        pos = next;
    }
    if (psOff == SIZE_MAX) return;
    LookRec* r = new LookRec;
    r->isStream = true;
    r->stream = create;
    r->ps = ps;
    r->psOff = psOff;
    r->ssize = sd.SizeInBytes;
    r->sbuf = std::move(buf);
    b = reinterpret_cast<uint8_t*>(r->sbuf.data());
    pos = 0;
    while (pos + 4 <= sd.SizeInBytes) {
        uint32_t type;
        memcpy(&type, b + pos, 4);
        size_t isz, ial;
        d3dpso::InnerLayout(type, isz, ial, true);
        const size_t inner = (pos + 4 + ial - 1) & ~(ial - 1);
        const size_t next = (inner + isz + sizeof(void*) - 1) & ~(sizeof(void*) - 1);
        const bool shader = (type >= 1 && type <= 6) || type == 24 || type == 25;
        if (shader) {
            D3D12_SHADER_BYTECODE bc;
            memcpy(&bc, b + inner, sizeof bc);
            if (bc.pShaderBytecode && bc.BytecodeLength) {
                if (bc.BytecodeLength > (16u << 20)) { LookFree(r); return; }
                r->sblobs.emplace_back(bc.BytecodeLength);
                if (!SafeCopy(r->sblobs.back().data(), bc.pShaderBytecode, bc.BytecodeLength)) { LookFree(r); return; }
                bc.pShaderBytecode = r->sblobs.back().data();
                memcpy(b + inner, &bc, sizeof bc);
            }
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE) {
            IUnknown* rs = nullptr;
            memcpy(&rs, b + inner, sizeof rs);
            if (rs && !r->rootSig) { r->rootSig = rs; rs->AddRef(); }
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT) {
            D3D12_INPUT_LAYOUT_DESC ild;
            memcpy(&ild, b + inner, sizeof ild);
            if (ild.NumElements) {
                if (ild.NumElements > 64 || !ild.pInputElementDescs || !r->il.empty()) { LookFree(r); return; }
                r->il.resize(ild.NumElements);
                if (!SafeCopy(r->il.data(), ild.pInputElementDescs, ild.NumElements * sizeof(D3D12_INPUT_ELEMENT_DESC))) { LookFree(r); return; }
                r->sem.resize(ild.NumElements);
                for (UINT i = 0; i < ild.NumElements; ++i) {
                    char nm[64] = {};
                    if (r->il[i].SemanticName) SafeCopy(nm, r->il[i].SemanticName, sizeof nm - 1);
                    r->sem[i] = nm;
                }
                for (UINT i = 0; i < ild.NumElements; ++i) r->il[i].SemanticName = r->sem[i].c_str();
                ild.pInputElementDescs = r->il.data();
                memcpy(b + inner, &ild, sizeof ild);
            }
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_STREAM_OUTPUT) {
            D3D12_STREAM_OUTPUT_DESC so;
            memcpy(&so, b + inner, sizeof so);
            if (so.NumEntries || so.NumStrides) { InterlockedIncrement(&g_lookSkipped); LookFree(r); return; }
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VIEW_INSTANCING) {
            D3D12_VIEW_INSTANCING_DESC vi;
            memcpy(&vi, b + inner, sizeof vi);
            if (vi.ViewInstanceCount) { InterlockedIncrement(&g_lookSkipped); LookFree(r); return; }
        } else if (type == 29) {  // SERIALIZED_ROOT_SIGNATURE: a pointer we do not copy
            InterlockedIncrement(&g_lookSkipped); LookFree(r); return;
        } else if (type == D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO) {
            memset(b + inner, 0, sizeof(D3D12_CACHED_PIPELINE_STATE));
        }
        pos = next;
    }
    r->dev = dev;
    dev->AddRef();
    if (!LookFile(r, pp)) LookFree(r);
}

HRESULT LookCreateGfx(CreateGfxFn f, ID3D12Device* dev, const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d, void** alt) {
    __try { return f(dev, d, kIID_Pso, alt); } __except (EXCEPTION_EXECUTE_HANDLER) { return E_UNEXPECTED; }
}
HRESULT LookCreateStream(CreateStreamFn f, ID3D12Device* dev, const D3D12_PIPELINE_STATE_STREAM_DESC* d, void** alt) {
    __try { return f(dev, d, kIID_Pso, alt); } __except (EXCEPTION_EXECUTE_HANDLER) { return E_UNEXPECTED; }
}

// Worker: build the twin of every record for the current grade, then publish.
bool LookBuild(LookRec* r, const dxbcpatch::Grade& g, LONG gen) {
    for (int i = 0; i < r->nTwins; ++i)  // this grade was built before (slider back and forth): reuse its twin
        if (!memcmp(&r->twinGrade[i], &g, sizeof g)) {
            r->alt = (uintptr_t)r->twins[i];
            r->gen = gen;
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
        r->gen = gen;
        r->alt = 0;
        return false;
    }
    if (r->nTwins >= kLookTwinCap) {
        InterlockedIncrement(&g_lookFails);
        LOG("LOOK: PSO %p: %d different filter settings this session - restart the game for more", (void*)r->base, kLookTwinCap);
        r->gen = gen;
        return false;
    }
    void* alt = nullptr;
    HRESULT hr;
    ++t_depth;
    if (r->isStream) {
        std::vector<uint64_t> buf = r->sbuf;
        D3D12_SHADER_BYTECODE bc = {patched.data(), patched.size()};
        memcpy(reinterpret_cast<uint8_t*>(buf.data()) + r->psOff, &bc, sizeof bc);
        D3D12_PIPELINE_STATE_STREAM_DESC sd = {r->ssize, buf.data()};
        hr = LookCreateStream(r->stream, r->dev, &sd, &alt);
    } else {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC gd = r->gd;
        gd.PS = {patched.data(), patched.size()};
        hr = LookCreateGfx(r->gfx, r->dev, &gd, &alt);
    }
    --t_depth;
    if (FAILED(hr) || !alt) {
        InterlockedIncrement(&g_lookFails);
        LOG("LOOK: PSO %p: the runtime refused the filtered twin (hr %08lX) - left stock", (void*)r->base, (unsigned long)hr);
        r->gen = gen;
        r->alt = 0;
        return false;
    }
    r->twinGrade[r->nTwins] = g;
    r->twins[r->nTwins++] = static_cast<IUnknown*>(alt);
    InterlockedIncrement(&g_lookTwinsMade);
    r->alt = (uintptr_t)alt;
    r->gen = gen;
    return true;
}

static void LookSetBind(bool on) { BindRoute(0, on); }  // psoswap.cpp: shared with the particle twins

LONG g_lookCfGen = 0;  // Color Filters' generation last applied (LookThread only after LookStart)
// Color Filters changed its look (its page, Mod Forge, the mod turned off): apply it. Polled every 250 ms by LookThread.
void LookPollColorFilters() {
    const N3ColorFiltersApi* cf = CfApi();
    if (!cf) return;
    N3CfSettings s{};
    int32_t live = 0;
    const LONG gen = (LONG)cf->current(&s, &live);
    if (gen == g_lookCfGen) return;
    g_lookCfGen = gen;
    LookApply(s.filter, s.saturation, s.contrast, s.brightness, s.warmth, s.sharpen);
}

DWORD WINAPI LookThread(void*) {
    for (;;) {
        if (WaitForSingleObject(g_lookEvent, 250) == WAIT_TIMEOUT) {
            LookPollColorFilters();  // LookApply sets the event when the look changed
            continue;
        }
        for (;;) {
            AcquireSRWLockShared(&g_lookLock);
            const dxbcpatch::Grade g = g_lookGrade;
            const bool wantOn = g_lookWantOn;
            const LONG gen = g_lookGen;
            const LONG n = g_lookN;
            ReleaseSRWLockShared(&g_lookLock);
            if (wantOn) {
                int built = 0, ok = 0;
                for (LONG i = 0; i < n; ++i) {
                    LookRec* r = g_lookRec[i];
                    if (r->gen == gen) continue;
                    ++built;
                    if (LookBuild(r, g, gen)) ++ok;
                }
                if (built)
                    LOG("LOOK: %d of %d composite twin(s) built for filter generation %ld (patch %lld us)", ok, built, (long)gen,
                        (long long)g_lookPatchUs);
            }
            AcquireSRWLockShared(&g_lookLock);
            const bool same = gen == g_lookGen && n == g_lookN;
            const bool on = g_lookWantOn;
            ReleaseSRWLockShared(&g_lookLock);
            if (same) {
                if (on) LookSetBind(true);   // route binds first, then publish
                InterlockedExchange(&g_lookOn, on ? 1 : 0);
                if (!on) LookSetBind(false);
                break;
            }
        }
    }
}

// The look comes from Color Filters' service (its own [Look] settings, audit #7); the ini argument is no longer read.
void LookStart(const std::wstring&) {
    const N3ColorFiltersApi* cf = CfApi();
    if (!cf) {
        LOG("COLOR FILTER: Color Filters is not loaded (no \"colorfilters\" service); the filter stays off");
        g_cfg.look = 0;
        LookArmedCtx(0);
        return;
    }
    N3CfSettings s{};
    int32_t live = 0;
    g_lookCfGen = (LONG)cf->current(&s, &live);
    // Live = 1: arm the PSO-creation hook every launch so the menu can turn the filter on without a restart.
    // Default 0 (regression #194439): a player with the filter off keeps today's boot path (no device hooks for it).
    // Live = 0 and the filter off: nothing is hooked for the filter.
    g_cfg.look = (live || cf->active(&s)) ? 1 : 0;
    if (g_cfg.look) {
        g_lookEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!g_lookEvent) g_cfg.look = 0;
    }
    if (g_cfg.look) {
        if (HANDLE h = CreateThread(nullptr, 0, LookThread, nullptr, 0, nullptr)) CloseHandle(h);
        else g_cfg.look = 0;
    }
    LookArmedCtx(g_cfg.look);
    if (!g_cfg.look) return;
    LookApply(s.filter, s.saturation, s.contrast, s.brightness, s.warmth, s.sharpen);
    const int f = s.filter >= 0 && s.filter < cf->filter_count ? s.filter : 0;
    LOG("LOOK: color filter %s (saturation %+d, contrast %+d, brightness %+d, warmth %+d, sharpen %d); composite PSOs are captured at creation",
        cf->filter_names ? cf->filter_names[f] : "?", s.saturation, s.contrast, s.brightness, s.warmth, s.sharpen);
}
