// fs_harness.cpp - the real Nioh3FpsShaders.dll + the real Nioh3Pso.dll on a real D3D12 device of this PC, no game and no EngineFix.
// Run: py -I mod/fpsshader/tests/run_fs_harness.py (must end "ALL FS CHECKS OK"). A fake Core v4 (this file) carries the services,
// the ctx values and the [Mods] switch. Compute shaders write u[i] = i * mul + add; the readback says which shader the GPU ran.
//   ShaderSwap: a replacement runs instead of its shader (plain create, stream create, pipeline-library load); garbage, another
//     stage and a file the runtime refuses leave the game's own shader; DumpMode 2 writes the blobs; fs.swap = 1 is published.
//   ShaderHot: t1 (on_ file) starts OFF, t2 (off_ file) starts ON; the Pso tool's switch of that name picks the twin live, through
//     SetPipelineState and Reset(initial PSO); an unrelated PSO is never touched; [Mods] FpsShaders = 0 binds the game's own PSOs.
//   Its settings rows are published; every setting comes from Nioh3FpsShaders.ini beside the DLL.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "../../n3engine/src/core_api.h"
#include "../../shared/abi/pso_abi.h"
#include "../../shared/abi/sections_abi.h"

// ---- fake Core v4 ----
struct Svc { const void* t; uint32_t ver, size; };
static std::map<std::string, Svc> g_svc;
static std::map<std::string, int64_t> g_ctx;
static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile long g_modOn = 1;
static void CLog(const char* tag, int, const char* fmt, ...) {
    char b[900];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    printf("  log| [%s] %s\n", tag, b);
}
static int CPublish(const char* n, uint32_t v, const void* t, uint32_t sz, const char*) { g_svc[n] = {t, v, sz}; return 1; }
static const void* CGet(const char* n, uint32_t minv, uint32_t* sz) {
    const auto it = g_svc.find(n);
    if (it == g_svc.end() || it->second.ver < minv) return nullptr;
    if (sz) *sz = it->second.size;
    return it->second.t;
}
static int CAcquire(const char*, const char*) { return 1; }
static int CClaim(uintptr_t, uint32_t, const char*) { return 1; }
static const char* COwner(uintptr_t) { return nullptr; }
static volatile long* CFlag(const char* n) { return _stricmp(n, "FpsShaders") ? nullptr : &g_modOn; }
template <class R>
static R CSet(const char* k, int64_t v) {
    AcquireSRWLockExclusive(&g_lock);
    g_ctx[k] = v;
    ReleaseSRWLockExclusive(&g_lock);
    return R(1);
}
static int64_t CCtxGet(const char* k, int64_t def) {
    AcquireSRWLockShared(&g_lock);
    const auto it = g_ctx.find(k);
    const int64_t v = it == g_ctx.end() ? def : it->second;
    ReleaseSRWLockShared(&g_lock);
    return v;
}

static int g_fail = 0;
#define CHECK(c, ...)                         \
    do {                                      \
        if (c) {                              \
            printf("OK   ");                  \
        } else {                              \
            printf("FAIL ");                  \
            ++g_fail;                         \
        }                                     \
        printf(__VA_ARGS__);                  \
        printf("\n");                         \
    } while (0)

static std::vector<uint8_t> Compile(int mul, int add, int reg = 0) {
    char s[400];
    snprintf(s, sizeof s,
             "RWStructuredBuffer<uint> u : register(u%d);\n"
             "[numthreads(64,1,1)] void main(uint3 id : SV_DispatchThreadID) { u[id.x] = id.x * %du + %du; }\n", reg, mul, add);
    ID3DBlob *code = nullptr, *err = nullptr;
    if (FAILED(D3DCompile(s, strlen(s), "h", nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        printf("compile failed: %s\n", err ? (const char*)err->GetBufferPointer() : "?");
        exit(2);
    }
    std::vector<uint8_t> v((uint8_t*)code->GetBufferPointer(), (uint8_t*)code->GetBufferPointer() + code->GetBufferSize());
    code->Release();
    return v;
}
static std::wstring Digest(const std::vector<uint8_t>& b) {
    wchar_t s[40];
    for (int i = 0; i < 16; ++i) swprintf(s + 2 * i, 3, L"%02x", b[4 + i]);
    return s;
}
static void WriteFileBytes(const std::wstring& p, const void* d, size_t n) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"wb") || !f) return;
    fwrite(d, 1, n, f);
    fclose(f);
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

// viaReset: Reset(allocator, pso) (initial-PSO path); else Reset(allocator, null) + SetPipelineState (slot 25)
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
    printf("     %-34s u[0..2] = %u %u %u (want %d %d %d) via %s\n", what, m[0], m[1], m[2], add, mul + add, 2 * mul + add,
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

static ID3D12PipelineState* MakeCs(Gpu& g, const std::vector<uint8_t>& cs) {
    D3D12_COMPUTE_PIPELINE_STATE_DESC d = {};
    d.pRootSignature = g.rs;
    d.CS = {cs.data(), cs.size()};
    ID3D12PipelineState* p = nullptr;
    if (FAILED(g.dev->CreateComputePipelineState(&d, IID_PPV_ARGS(&p)))) return nullptr;
    return p;
}

static bool Hot(const char* set, int on) {  // what EngineFix's LiveCtl does; the DLL polls every 100 ms
    const auto* sw = static_cast<const N3PsoSwitchApi*>(CGet(N3_PSOSWITCH_SVC, 1, nullptr));
    if (!sw || !sw->set(set, on)) return false;
    Sleep(300);
    return true;
}
static std::string LogText(const std::wstring& p) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    std::string s(1 << 18, 0);
    DWORD n = 0;
    if (f != INVALID_HANDLE_VALUE) {
        ReadFile(f, &s[0], (DWORD)s.size(), &n, nullptr);
        CloseHandle(f);
    }
    s.resize(n);
    return s;
}

int wmain(int argc, wchar_t** argv) {  // <Nioh3Pso.dll> <Nioh3FpsShaders.dll alone in a scratch folder, its shipped ini beside it>
    if (argc < 3) { printf("usage: fs_harness <Nioh3Pso.dll> <Nioh3FpsShaders.dll>\n"); return 2; }
    std::wstring dir = argv[2];
    dir.resize(dir.find_last_of(L"\\/"));
    const std::wstring ini = dir + L"\\Nioh3FpsShaders.ini", swap = dir + L"\\swap", hot = dir + L"\\hot";
    for (const auto& d : {swap, hot, hot + L"\\t1", hot + L"\\T2", hot + L"\\empty"}) CreateDirectoryW(d.c_str(), nullptr);

    const auto S = Compile(1, 100), S2 = Compile(4, 11);  // swapped
    const auto X = Compile(1, 200), Y = Compile(1, 300), Z = Compile(1, 400), Z2 = Compile(6, 5, 1);  // garbage / stage / refused (u1)
    const auto A = Compile(1, 1), A2 = Compile(3, 7);    // t1: stock A installed, replacement A2
    const auto B = Compile(1, 50), B2 = Compile(5, 9);   // t2: replacement B2 installed, stock B
    const auto G = Compile(1, 600);                      // unrelated
    ID3DBlob *vs = nullptr, *err = nullptr;
    const char* vsrc = "float4 main(uint i : SV_VertexID) : SV_Position { return float4(i, 0, 0, 1); }";
    D3DCompile(vsrc, strlen(vsrc), "v", nullptr, nullptr, "main", "vs_5_0", 0, 0, &vs, &err);
    WriteFileBytes(swap + L"\\" + Digest(S) + L".dxbc", S2.data(), S2.size());
    WriteFileBytes(swap + L"\\" + Digest(X) + L".dxbc", "not a shader at all, only text", 30);
    WriteFileBytes(swap + L"\\" + Digest(Y) + L".dxbc", vs->GetBufferPointer(), vs->GetBufferSize());
    WriteFileBytes(swap + L"\\" + Digest(Z) + L".dxbc", Z2.data(), Z2.size());
    WriteFileBytes(hot + L"\\t1\\on_" + Digest(A) + L".dxbc", A2.data(), A2.size());
    WriteFileBytes(hot + L"\\T2\\off_" + Digest(B2) + L".dxbc", B.data(), B.size());
    WriteFileBytes(hot + L"\\empty\\readme.txt", "x", 1);
    WritePrivateProfileStringW(L"ShaderSwap", L"Enabled", L"1", ini.c_str());
    WritePrivateProfileStringW(L"ShaderSwap", L"Folder", L"swap", ini.c_str());
    WritePrivateProfileStringW(L"ShaderSwap", L"DumpMode", L"2", ini.c_str());
    WritePrivateProfileStringW(L"ShaderHot", L"Enabled", L"1", ini.c_str());
    WritePrivateProfileStringW(L"ShaderHot", L"Folder", L"hot", ini.c_str());

    static Nioh3CoreApi core{};
    core.version = NIOH3_CORE_API_VERSION;
    core.size = sizeof core;
    core.log = CLog;
    core.mod_flag = CFlag;
    core.svc_publish = CPublish;
    core.svc_get = CGet;
    core.svc_acquire = CAcquire;
    core.hook_claim = CClaim;
    core.hook_owner = COwner;
    core.ctx_set = CSet;
    core.ctx_get = CCtxGet;
    HMODULE tool = LoadLibraryW(argv[1]);
    auto toolInit = tool ? (Nioh3Mod_Init_t)GetProcAddress(tool, "Nioh3Mod_Init") : nullptr;
    CHECK(toolInit && toolInit(&core) == 7, "Nioh3Pso.dll started");
    HMODULE fs = LoadLibraryW(argv[2]);
    auto fsInit = fs ? (Nioh3Mod_Init_t)GetProcAddress(fs, "Nioh3Mod_Init") : nullptr;
    CHECK(fsInit && fsInit(&core) == 7, "Nioh3FpsShaders.dll started");
    if (!fsInit) return 1;
    CHECK(!GetProcAddress(fs, "Nioh3FpsShaders_GetApi"), "no host table exported");
    CHECK(CCtxGet(N3CTX_PSO_REWRITTEN, 0) == 1, "pso.rewritten = 1: a pipeline library stays off");
    const auto* sw = static_cast<const N3PsoSwitchApi*>(CGet(N3_PSOSWITCH_SVC, 1, nullptr));
    CHECK(sw && sw->get("t1") == 0 && sw->get("T2") == 1 && sw->get("empty") == -1 && !sw->add("t1", 1, "x"),
          "t1 starts OFF (on_ file), t2 ON (off_ file), a folder without shader files is no set");
    uint32_t rows = 0;
    const auto* sec = static_cast<const N3SectionProvider*>(CGet("section.EngineFix.Gpu.FpsShaders", N3_SECTIONS_VERSION, nullptr));
    CHECK(sec && sec->count(&rows) == N3SEC_OK && rows == 6, "settings rows published (%u)", rows);

    Gpu g;
    if (FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&g.dev)))) {
        printf("no D3D12 device: this check needs one\n");
        return 1;
    }
    Init(g);

    // ---- ShaderSwap ----
    ID3D12PipelineState* p = MakeCs(g, S);
    CHECK(p && Both(g, p, 4, 11, "S -> S2"), "swap: the replacement runs");
    p = MakeCs(g, X);
    CHECK(p && Both(g, p, 1, 200, "X, garbage file"), "a garbage file leaves the game's shader");
    p = MakeCs(g, Y);
    CHECK(p && Both(g, p, 1, 300, "Y, vertex shader file"), "a file of another stage leaves the game's shader");
    p = MakeCs(g, Z);
    CHECK(p && Both(g, p, 1, 400, "Z, refused by the runtime"), "a refused replacement falls back to the game's shader");
    struct alignas(void*) Stream {
        struct alignas(void*) { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t = D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE; ID3D12RootSignature* rs = nullptr; } rs;
        struct alignas(void*) { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t = D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CS; D3D12_SHADER_BYTECODE cs = {}; } cs;
    } st;
    st.rs.rs = g.rs;
    const D3D12_PIPELINE_STATE_STREAM_DESC sd = {sizeof st, &st};
    ID3D12Device2* d2 = nullptr;
    g.dev->QueryInterface(IID_PPV_ARGS(&d2));
    if (d2) {
        st.cs.cs = {S.data(), S.size()};
        p = nullptr;
        CHECK(SUCCEEDED(d2->CreatePipelineState(&sd, IID_PPV_ARGS(&p))) && p && Both(g, p, 4, 11, "S, stream"), "swap through a stream create");
        CHECK(st.cs.cs.pShaderBytecode == S.data(), "the game's own stream is not written");
    }

    // ---- ShaderHot ----
    ID3D12PipelineState *pA = MakeCs(g, A), *pB = MakeCs(g, B2), *pG = MakeCs(g, G);
    CHECK(pA && pB && pG, "PSOs created");
    Sleep(1500);  // the tool hooks the command lists shortly after the device
    CHECK(Both(g, pA, 1, 1, "t1 OFF: game PSO A"), "t1 OFF -> stock A");
    CHECK(Both(g, pB, 5, 9, "t2 ON: game PSO B2"), "t2 ON -> installed replacement B2");
    CHECK(Hot("T1", 1) && Both(g, pA, 3, 7, "t1 ON: twin A2"), "t1 ON -> A2");
    CHECK(Both(g, pB, 5, 9, "t2 still ON") && Both(g, pG, 1, 600, "unrelated G"), "t2 and an unrelated PSO untouched");
    CHECK(Hot("t2", 0) && Both(g, pB, 1, 50, "t2 OFF: twin B"), "t2 OFF -> stock B");
    CHECK(!Hot("nope", 1), "unknown set: no key");
    if (d2) {
        st.cs.cs = {A.data(), A.size()};
        p = nullptr;
        CHECK(SUCCEEDED(d2->CreatePipelineState(&sd, IID_PPV_ARGS(&p))) && p && Both(g, p, 3, 7, "A, stream, t1 ON"), "a stream PSO gets its twin");
    }
    ID3D12Device1* d1 = nullptr;
    ID3D12PipelineLibrary* lib = nullptr;
    if (SUCCEEDED(g.dev->QueryInterface(IID_PPV_ARGS(&d1))) && SUCCEEDED(d1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&lib)))) {
        lib->StorePipeline(L"A", pA);
        D3D12_COMPUTE_PIPELINE_STATE_DESC d = {};
        d.pRootSignature = g.rs;
        d.CS = {A.data(), A.size()};
        p = nullptr;
        CHECK(SUCCEEDED(lib->LoadComputePipeline(L"A", &d, IID_PPV_ARGS(&p))) && p && Both(g, p, 3, 7, "A from a library, t1 ON"),
              "a library-loaded PSO gets its twin");
    } else {
        printf("     (no pipeline library on this device: library check skipped)\n");
    }
    // the [Mods] switch, live
    g_modOn = 0;
    Sleep(300);
    CHECK(Both(g, pA, 1, 1, "mod off: A") && Both(g, pB, 5, 9, "mod off: B2"), "[Mods] FpsShaders = 0: the game's own PSOs");
    p = MakeCs(g, S);
    CHECK(p && Both(g, p, 1, 100, "mod off: S"), "and no swap in a new PSO");
    g_modOn = 1;
    Sleep(300);
    CHECK(Both(g, pA, 3, 7, "mod on again: A2"), "on again: the twin");
    CHECK(Hot("t1", 0) && Both(g, pA, 1, 1, "t1 OFF again"), "t1 OFF -> stock A");

    CHECK(GetFileAttributesW((swap + L"\\dump\\" + Digest(G) + L".dxbc").c_str()) != INVALID_FILE_ATTRIBUTES, "DumpMode 2 wrote a seen shader");
    const std::string log = LogText(dir + L"\\Nioh3FpsShaders.log");
    printf("---- Nioh3FpsShaders.log ----\n%s----\n", log.c_str());
    CHECK(log.find("ShaderFiles: ran at") != std::string::npos && log.find("HOT: set 't1': twin 1 ready") != std::string::npos, "its own log");
    printf(g_fail ? "%d CHECK(S) FAILED\n" : "ALL FS CHECKS OK\n", g_fail);
    fflush(stdout);
    ExitProcess(g_fail ? 1 : 0);  // the DLLs' threads never end
}
