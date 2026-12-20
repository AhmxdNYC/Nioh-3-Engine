// pso_harness.cpp - Nioh3Pso.dll on a real D3D12 device of this PC (no game). Run by build.bat: pso_harness.exe <Nioh3Pso.dll>.
// This exe imports D3D12CreateDevice from d3d12.dll, so the tool arms the same import-slot path it uses in Nioh3.exe; every PSO
// below is created through the hooked device / library methods and every bind goes through the hooked command-list slots.
// Compute shaders write u[i] = i * mul + add; the readback says which PSO the GPU really ran. Checks:
//   - nothing is hooked before a registration (state OFF), the service is published under "pso";
//   - rewriter: a PSO from A is created from A2 (call.rewritten = 1), done() sees S_OK; a planned desc the runtime refuses
//     falls back to the game's desc (done() sees the failure; the PSO runs the stock shader);
//   - observers run in order with the PSO and its device; a library load reports from = LIBRARY;
//   - tracking: set_id of a PSO is non-zero and describe_set names its cs key;
//   - bind map: a twin made with create_raw (unseen by the observers) is bound instead of base while the gate is on, through
//     SetPipelineState and Reset(initial PSO); off = base; pol 0 inverts; route off = base whatever the gate;
//   - forwards_to resolves the hooked SetPipelineState slot to the runtime's method; on_device saw the device.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/pso_abi.h"

static int g_fail = 0;
#define CHECK(c, ...)                                  \
    do {                                               \
        const bool ok_ = (c);                          \
        printf(ok_ ? "OK   " : "FAIL ");               \
        if (!ok_) ++g_fail;                            \
        printf(__VA_ARGS__);                           \
        printf("\n");                                  \
    } while (0)

// ---- fake Core v4 ----
static const void* g_svc = nullptr;
static std::string g_log;
static void CLog(const char* tag, int, const char* fmt, ...) {
    char b[900];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    printf("  log| [%s] %s\n", tag, b);
    g_log += b;
    g_log += "\n";
}
static int CSvcPublish(const char* name, uint32_t, const void* t, uint32_t, const char*) {
    if (strcmp(name, N3_PSO_SVC)) return 0;
    g_svc = t;
    return 1;
}
static const void* CSvcGet(const char*, uint32_t, uint32_t*) { return nullptr; }
static int CClaim(uintptr_t, uint32_t, const char*) { return 1; }
static const char* COwner(uintptr_t) { return nullptr; }

static std::vector<uint8_t> Compile(int mul, int add) {
    char s[400];
    snprintf(s, sizeof s,
             "RWStructuredBuffer<uint> u : register(u0);\n"
             "[numthreads(64,1,1)] void main(uint3 id : SV_DispatchThreadID) { u[id.x] = id.x * %du + %du; }\n", mul, add);
    ID3DBlob *code = nullptr, *err = nullptr;
    if (FAILED(D3DCompile(s, strlen(s), "h", nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        printf("compile failed: %s\n", err ? (const char*)err->GetBufferPointer() : "?");
        exit(2);
    }
    std::vector<uint8_t> v((uint8_t*)code->GetBufferPointer(), (uint8_t*)code->GetBufferPointer() + code->GetBufferSize());
    code->Release();
    return v;
}

struct Gpu {
    ID3D12Device* dev = nullptr;
    ID3D12CommandQueue* q = nullptr;
    ID3D12CommandAllocator* ca = nullptr;
    ID3D12GraphicsCommandList* cl = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fv = 0;
    ID3D12RootSignature* rs = nullptr;
    ID3D12Resource *buf = nullptr, *rb = nullptr;
};
constexpr UINT kN = 256;

static void Init(Gpu& g) {
    D3D12_COMMAND_QUEUE_DESC qd = {D3D12_COMMAND_LIST_TYPE_DIRECT};
    g.dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&g.q));
    g.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g.ca));
    g.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g.ca, nullptr, IID_PPV_ARGS(&g.cl));
    g.cl->Close();
    g.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g.fence));
    D3D12_ROOT_PARAMETER p = {};
    p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    D3D12_ROOT_SIGNATURE_DESC rd = {1, &p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ID3DBlob *b = nullptr, *e = nullptr;
    D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &b, &e);
    g.dev->CreateRootSignature(0, b->GetBufferPointer(), b->GetBufferSize(), IID_PPV_ARGS(&g.rs));
    b->Release();
    D3D12_HEAP_PROPERTIES hp = {D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC r = {};
    r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    r.Width = kN * 4;
    r.Height = r.DepthOrArraySize = r.MipLevels = 1;
    r.SampleDesc.Count = 1;
    r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    r.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    g.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&g.buf));
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    r.Flags = D3D12_RESOURCE_FLAG_NONE;
    g.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g.rb));
}

// viaReset: Reset(allocator, pso) (initial-PSO path); else Reset(allocator, null) + SetPipelineState
static bool Run(Gpu& g, ID3D12PipelineState* pso, int mul, int add, bool viaReset, const char* what) {
    g.ca->Reset();
    g.cl->Reset(g.ca, viaReset ? pso : nullptr);
    if (!viaReset) g.cl->SetPipelineState(pso);
    g.cl->SetComputeRootSignature(g.rs);
    g.cl->SetComputeRootUnorderedAccessView(0, g.buf->GetGPUVirtualAddress());
    g.cl->Dispatch(kN / 64, 1, 1);
    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = g.buf;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    g.cl->ResourceBarrier(1, &b);
    g.cl->CopyResource(g.rb, g.buf);
    std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
    g.cl->ResourceBarrier(1, &b);
    g.cl->Close();
    ID3D12CommandList* l = g.cl;
    g.q->ExecuteCommandLists(1, &l);
    g.q->Signal(g.fence, ++g.fv);
    while (g.fence->GetCompletedValue() < g.fv) Sleep(1);
    uint32_t* m = nullptr;
    D3D12_RANGE rr = {0, kN * 4};
    g.rb->Map(0, &rr, (void**)&m);
    bool ok = true;
    for (UINT i = 0; i < kN; ++i) ok &= m[i] == i * (UINT)mul + (UINT)add;
    printf("     %-40s u[0..2] = %u %u %u (want %d %d %d) via %s\n", what, m[0], m[1], m[2], add, mul + add, 2 * mul + add,
           viaReset ? "Reset(initial PSO)" : "SetPipelineState");
    D3D12_RANGE none = {0, 0};
    g.rb->Unmap(0, &none);
    return ok;
}
static bool Both(Gpu& g, ID3D12PipelineState* p, int mul, int add, const char* what) {
    const bool a = Run(g, p, mul, add, false, what);
    const bool b = Run(g, p, mul, add, true, what);
    return a && b;
}

// ---- users ----
static const N3PsoApi* g_api = nullptr;
static std::vector<uint8_t> A, A2, B, G, G2, L, Bad;
static ID3D12RootSignature* g_rs = nullptr;
struct Seen {
    int calls = 0, rewritten = 0, library = 0, firstOrder = 0;
    void* lastPso = nullptr;
    void* lastDev = nullptr;
};
static Seen g_seen;
static int g_doneOk = 0, g_doneFail = 0, g_devices = 0, g_order = 0;
static D3D12_COMPUTE_PIPELINE_STATE_DESC g_plan;
static bool SameCs(const void* desc, const std::vector<uint8_t>& code) {
    const auto* d = static_cast<const D3D12_COMPUTE_PIPELINE_STATE_DESC*>(desc);
    return d->CS.BytecodeLength == code.size() && !memcmp(d->CS.pShaderBytecode, code.data(), code.size());
}
static int Plan(void*, const N3PsoCall* c, const void** out) {
    if (c->kind != N3PSO_CS || c->pso) return 0;
    const auto* d = static_cast<const D3D12_COMPUTE_PIPELINE_STATE_DESC*>(c->desc);
    if (SameCs(d, A)) { g_plan = *d; g_plan.CS = {A2.data(), A2.size()}; *out = &g_plan; return 1; }
    if (SameCs(d, B)) { g_plan = *d; g_plan.CS = {Bad.data(), Bad.size()}; *out = &g_plan; return 1; }  // refused by the runtime
    return 0;
}
static void Done(void*, const N3PsoCall*, int32_t hr) { (SUCCEEDED(hr) ? g_doneOk : g_doneFail)++; }
static void ObsFirst(void*, const N3PsoCall*) { if (!g_order) g_order = 1; }
static void ObsSecond(void*, const N3PsoCall* c) {
    if (g_order == 1) g_order = 2;
    ++g_seen.calls;
    g_seen.rewritten += c->rewritten;
    g_seen.library += c->from == N3PSO_FROM_LIBRARY;
    g_seen.lastPso = c->pso;
    g_seen.lastDev = c->device;
}
static void OnDev(void*, void*) { ++g_devices; }

static ID3D12PipelineState* MakeCs(Gpu& g, const std::vector<uint8_t>& cs) {
    D3D12_COMPUTE_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = g.rs;
    d.CS = {cs.data(), cs.size()};
    ID3D12PipelineState* p = nullptr;
    if (FAILED(g.dev->CreateComputePipelineState(&d, IID_PPV_ARGS(&p)))) return nullptr;
    return p;
}

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: pso_harness <Nioh3Pso.dll>\n"); return 2; }
    A = Compile(1, 1); A2 = Compile(3, 7); B = Compile(1, 50); G = Compile(1, 600); G2 = Compile(5, 9); L = Compile(2, 300);
    Bad = A; Bad[40] ^= 0x5A; Bad[41] ^= 0x5A;  // checksum no longer matches: the runtime refuses it

    HMODULE tool = LoadLibraryA(argv[1]);
    CHECK(tool != nullptr, "Nioh3Pso.dll loads (%s)", argv[1]);
    if (!tool) return 1;
    auto init = (Nioh3Mod_Init_t)GetProcAddress(tool, "Nioh3Mod_Init");
    static Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.log = CLog;
    core.svc_publish = CSvcPublish;
    core.svc_get = CSvcGet;
    core.hook_claim = CClaim;
    core.hook_owner = COwner;
    CHECK(init && init(&core) == 7 && g_svc, "Init publishes \"pso\"");
    g_api = static_cast<const N3PsoApi*>(g_svc);
    if (!g_api) return 1;
    CHECK(g_api->hdr.size == sizeof(N3PsoApi) && g_api->hdr.version == N3_PSO_VERSION, "table size / version");
    CHECK(g_api->state() == N3PSO_STATE_OFF, "nothing registered: state OFF (nothing hooked)");

    N3PsoRewriter rw{nullptr, Plan, Done};
    CHECK(g_api->rewrite(&rw, "FpsShaders") == 1, "rewriter set");
    CHECK(g_api->rewrite(&rw, "Other") == 0, "a second rewriter owner is refused");
    CHECK(g_api->observe(20, ObsSecond, nullptr, "Second") > 0 && g_api->observe(10, ObsFirst, nullptr, "First") > 0, "two observers");
    g_api->track("Harness");
    CHECK(g_api->tracking() == 1, "tracking on");
    CHECK(g_api->on_device(OnDev, nullptr, "Harness") > 0, "device observer");
    CHECK(g_api->state() == N3PSO_STATE_WAITING && g_log.find("import hook on d3d12.dll!D3D12CreateDevice armed") != std::string::npos,
          "import hook armed on this exe's d3d12.dll import");

    Gpu g;
    HRESULT hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g.dev));
    if (FAILED(hr)) {  // no hardware device: WARP through the same import
        printf("     no hardware D3D12 device (hr %08lX): this check needs one\n", (unsigned long)hr);
        return 1;
    }
    CHECK(g_api->state() == N3PSO_STATE_ACTIVE && g_devices == 1, "device hooked through the import, device observer called once");
    Init(g);
    g_rs = g.rs;

    // rewriter
    ID3D12PipelineState* pa = MakeCs(g, A);
    CHECK(pa && g_doneOk == 1 && g_seen.rewritten == 1, "A: created from the rewriter's desc (done S_OK, observer rewritten = 1)");
    CHECK(pa && Both(g, pa, 3, 7, "A -> A2 (rewritten)"), "A runs A2");
    ID3D12PipelineState* pb = MakeCs(g, B);
    CHECK(pb && g_doneFail == 1, "B: the planned desc is refused (done sees the failure)");
    CHECK(pb && Both(g, pb, 1, 50, "B (refused plan: game desc)"), "B falls back to the game's shader");
    CHECK(g_order == 2, "observers run lower order first");
    CHECK(g_seen.lastPso == pb && g_seen.lastDev != nullptr, "observer gets the PSO and its device");

    // tracking
    const uint32_t id = g_api->set_id(pa);
    char d[200] = "";
    CHECK(id != 0 && g_api->describe_set(id, d, sizeof d) > 0 && !strncmp(d, "cs=", 3), "set_id %u -> \"%s\"", id, d);
    CHECK(g_api->set_id((void*)0x12345670) == 0, "unknown PSO -> 0");

    // bind map
    ID3D12PipelineState* pg = MakeCs(g, G);
    const int callsBefore = g_seen.calls;
    D3D12_COMPUTE_PIPELINE_STATE_DESC td = {};
    td.pRootSignature = g.rs;
    td.CS = {G2.data(), G2.size()};
    void* twin = nullptr;
    CHECK(SUCCEEDED(g_api->create_raw(N3PSO_CS, g.dev, &td, &twin)) && twin, "create_raw makes the twin");
    CHECK(g_seen.calls == callsBefore, "observers never see a twin");
    static volatile long gate = 0;
    static volatile int64_t hits = 0;
    const int h = g_api->bind_add(pg, twin, &gate, 1, &hits);
    CHECK(h > 0 && g_api->bind_add(pg, twin, &gate, 1, &hits) == h, "bind_add files G (same handle again)");
    g_api->bind_route("Harness", 1);
    void* fw = nullptr;
    for (int t = 0; t < 100 && !fw; ++t) {
        Sleep(50);
        void** vt = *reinterpret_cast<void***>(g.cl);
        fw = g_api->forwards_to(vt[25]);
    }
    CHECK(fw != nullptr, "command-list hook in: forwards_to(SetPipelineState slot) = the runtime's method");
    CHECK(Both(g, pg, 1, 600, "G, gate off"), "gate off: the game's PSO");
    gate = 1;
    CHECK(Both(g, pg, 5, 9, "G, gate on"), "gate on: the twin through SetPipelineState and Reset");
    CHECK(hits >= 2, "alt binds counted (%lld)", (long long)hits);
    g_api->bind_route("Harness", 0);
    CHECK(Both(g, pg, 1, 600, "G, route off"), "route off: the game's PSO whatever the gate");
    g_api->bind_route("Harness", 1);
    CHECK(g_api->bind_alt(h, nullptr) == 1 && Both(g, pg, 1, 600, "G, no twin"), "bind_alt(NULL): the game's PSO");
    g_api->bind_alt(h, twin);
    ID3D12PipelineState* pa2 = MakeCs(g, A2);  // another base, pol 0: twin = the G twin while the gate is OFF
    const int h2 = g_api->bind_add(pa2, twin, &gate, 0, nullptr);
    gate = 0;
    CHECK(h2 > 0 && Both(g, pa2, 5, 9, "A2 base, pol 0, gate off"), "pol 0: the twin while the gate is off");
    gate = 1;
    CHECK(Both(g, pa2, 3, 7, "A2 base, pol 0, gate on"), "pol 0: the game's PSO while the gate is on");

    // pipeline library
    ID3D12Device1* d1 = nullptr;
    ID3D12PipelineLibrary* lib = nullptr;
    if (SUCCEEDED(g.dev->QueryInterface(IID_PPV_ARGS(&d1))) && SUCCEEDED(d1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&lib)))) {
        ID3D12PipelineState* pl = MakeCs(g, L);
        lib->StorePipeline(L"l", pl);
        const int libBefore = g_seen.library;
        D3D12_COMPUTE_PIPELINE_STATE_DESC ld = {};
        ld.pRootSignature = g.rs;
        ld.CS = {L.data(), L.size()};
        ID3D12PipelineState* pl2 = nullptr;
        const HRESULT lh = lib->LoadComputePipeline(L"l", &ld, IID_PPV_ARGS(&pl2));
        CHECK(SUCCEEDED(lh) && pl2 && g_seen.library == libBefore + 1, "library load seen with from = LIBRARY");
        CHECK(pl2 && Both(g, pl2, 2, 300, "library-loaded L"), "library-loaded PSO runs");
    } else {
        printf("     (no pipeline library on this device: library checks skipped)\n");
    }
    char st[400];
    printf("     status: %s\n", g_api->status(st, sizeof st));
    printf(g_fail ? "PSO HARNESS: %d FAILED\n" : "ALL PSO CHECKS OK\n", g_fail);
    return g_fail ? 1 : 0;
}
