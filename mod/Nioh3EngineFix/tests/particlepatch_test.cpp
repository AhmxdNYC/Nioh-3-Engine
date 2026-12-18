// particlepatch_test [exe dump ...]: Particle visibility / size kernel patch (src/particlepatch.h).
//  (1) always: a synthetic cs_5_0 with the game's RDEF names and load pattern (fxc-compiled) is patched and RUN on a
//      WARP device: alpha byte scaled with ceil (0 stays 0, 1 stays >= 1), RGB untouched, X / Y scale multiplied;
//      refusals on garbage / non-compute / neutral levels.
//  (2) per exe dump: every embedded DXBC blob IsParticleBuilder() accepts (expect 4 per build) is patched at three
//      level pairs; the patched container must disassemble, pass D3D11 CreateComputeShader validation on WARP
//      (checksum + bytecode), contain exactly the inserted instructions, and the stock blob must be refused at 100/100.
#include "../src/particlepatch.h"
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

static int fails = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)

static std::vector<uint8_t> Load(const char* p) {
    std::vector<uint8_t> v; FILE* f = nullptr;
    if (fopen_s(&f, p, "rb") || !f) return v;
    _fseeki64(f, 0, SEEK_END); v.resize((size_t)_ftelli64(f)); _fseeki64(f, 0, SEEK_SET);
    if (!v.empty() && fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    fclose(f); return v;
}
static std::string Dis(const std::vector<uint8_t>& b) {
    ID3DBlob* t = nullptr;
    if (FAILED(D3DDisassemble(b.data(), b.size(), 0, nullptr, &t)) || !t) return {};
    std::string s((const char*)t->GetBufferPointer(), t->GetBufferSize());
    t->Release();
    s.erase(std::remove(s.begin(), s.end(), '\0'), s.end());
    return s;
}
static int Count(const std::string& s, const char* w) {
    int n = 0;
    for (size_t p = s.find(w); p != std::string::npos; p = s.find(w, p + 1)) ++n;
    return n;
}
static int Temps(const std::string& s) {
    const size_t p = s.find("dcl_temps ");
    return p == std::string::npos ? -1 : atoi(s.c_str() + p + 10);
}

static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;

static const char* kSynth = R"(
uint nMaxParticleNum; uint nAlphaTest; float4x4 matLookAt;
RWByteAddressBuffer VertexBuffer : register(u0);
RWByteAddressBuffer ParticleBuffer : register(u1);
[numthreads(32, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
    uint n = nMaxParticleNum;
    uint c = ParticleBuffer.Load(n * 48 + id * 4);
    float sx = asfloat(ParticleBuffer.Load(n * 52 + id * 4));
    float sy = asfloat(ParticleBuffer.Load(n * 56 + id * 4));
    float sz = asfloat(ParticleBuffer.Load(n * 60 + id * 4));
    uint k = ParticleBuffer.Load(n * 44 + id * 4);
    if (nAlphaTest > 7) sx += matLookAt[0].x;
    VertexBuffer.Store4(id * 20, uint4(c, asuint(sx), asuint(sy), asuint(sz)));
    VertexBuffer.Store(id * 20 + 16, k);
}
)";

// run the kernel over 32 particles; returns VertexBuffer words
static std::vector<uint32_t> Run(const std::vector<uint8_t>& cs, const std::vector<uint32_t>& pbuf) {
    std::vector<uint32_t> r;
    ID3D11ComputeShader* sh = nullptr;
    if (FAILED(g_dev->CreateComputeShader(cs.data(), cs.size(), nullptr, &sh))) return r;
    auto mk = [&](UINT bytes, const void* init, ID3D11Buffer** b, ID3D11UnorderedAccessView** u) {
        D3D11_BUFFER_DESC d = {bytes, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0};
        D3D11_SUBRESOURCE_DATA s = {init, 0, 0};
        g_dev->CreateBuffer(&d, init ? &s : nullptr, b);
        D3D11_UNORDERED_ACCESS_VIEW_DESC v = {};
        v.Format = DXGI_FORMAT_R32_TYPELESS; v.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        v.Buffer.NumElements = bytes / 4; v.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
        g_dev->CreateUnorderedAccessView(*b, &v, u);
    };
    ID3D11Buffer *vb = nullptr, *pb = nullptr, *cb = nullptr, *rb = nullptr;
    ID3D11UnorderedAccessView *vu = nullptr, *pu = nullptr;
    std::vector<uint32_t> zero(32 * 5, 0);
    mk((UINT)zero.size() * 4, zero.data(), &vb, &vu);
    mk((UINT)pbuf.size() * 4, pbuf.data(), &pb, &pu);
    uint32_t cbd[20] = {32, 0};
    D3D11_BUFFER_DESC cd = {sizeof cbd, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA cs0 = {cbd, 0, 0};
    g_dev->CreateBuffer(&cd, &cs0, &cb);
    D3D11_BUFFER_DESC rd = {(UINT)zero.size() * 4, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0};
    g_dev->CreateBuffer(&rd, nullptr, &rb);
    ID3D11UnorderedAccessView* uavs[2] = {vu, pu};
    g_ctx->CSSetShader(sh, nullptr, 0);
    g_ctx->CSSetUnorderedAccessViews(0, 2, uavs, nullptr);
    g_ctx->CSSetConstantBuffers(0, 1, &cb);
    g_ctx->Dispatch(1, 1, 1);
    g_ctx->CopyResource(rb, vb);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(g_ctx->Map(rb, 0, D3D11_MAP_READ, 0, &m))) {
        r.assign((const uint32_t*)m.pData, (const uint32_t*)m.pData + zero.size());
        g_ctx->Unmap(rb, 0);
    }
    ID3D11UnorderedAccessView* nul[2] = {};
    g_ctx->CSSetUnorderedAccessViews(0, 2, nul, nullptr);
    for (IUnknown* x : {(IUnknown*)sh, (IUnknown*)vb, (IUnknown*)pb, (IUnknown*)cb, (IUnknown*)rb, (IUnknown*)vu, (IUnknown*)pu})
        if (x) x->Release();
    return r;
}
static float Fl(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static uint32_t U(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

static void Synthetic() {
    ID3DBlob *b = nullptr, *e = nullptr;
    HRESULT hr = D3DCompile(kSynth, strlen(kSynth), nullptr, nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e);
    if (e) { std::printf("%s", (const char*)e->GetBufferPointer()); e->Release(); }
    CHECK(SUCCEEDED(hr) && b);
    if (!b) return;
    const std::vector<uint8_t> stock((uint8_t*)b->GetBufferPointer(), (uint8_t*)b->GetBufferPointer() + b->GetBufferSize());
    b->Release();
    CHECK(particlepatch::IsParticleBuilder(stock.data(), stock.size()));
    std::vector<uint8_t> out;
    CHECK(!particlepatch::PatchParticleBuilder(stock.data(), stock.size(), 1.f, 1.f, out));    // neutral: keep stock
    CHECK(!particlepatch::PatchParticleBuilder(stock.data(), stock.size(), 1.5f, 1.f, out));   // out of range
    CHECK(!particlepatch::PatchParticleBuilder(stock.data(), stock.size(), 0.5f, 0.f, out));
    // particle data: 32 particles, fields up to 64 bytes * 32
    std::vector<uint32_t> pbuf(32 * 64 / 4 * 4 + 64, 0);
    const uint32_t n = 32;
    auto fld = [&](uint32_t K, uint32_t id) -> uint32_t& { return pbuf[(n * K + id * 4) / 4]; };
    const uint32_t alphas[6] = {0, 1, 2, 128, 254, 255};
    for (uint32_t id = 0; id < 32; ++id) {
        fld(48, id) = (alphas[id % 6] << 24) | 0x00A1B2C3u;
        fld(52, id) = U(1.0f + id);
        fld(56, id) = U(2.0f + id);
        fld(60, id) = U(3.0f + id);
        fld(44, id) = 0xDEADBEEFu;
    }
    const auto base = Run(stock, pbuf);
    CHECK(base.size() == 160);
    struct Lv { float a, s; } lv[3] = {{0.35f, 1.f}, {1.f, 0.6f}, {0.05f, 0.25f}};
    for (const Lv& L : lv) {
        particlepatch::Sites st;
        CHECK(particlepatch::PatchParticleBuilder(stock.data(), stock.size(), L.a, L.s, out, &st));
        CHECK(st.alpha == (L.a < 1 ? 1 : 0) && st.scale == (L.s != 1 ? 2 : 0));
        const auto r = Run(out, pbuf);
        CHECK(r.size() == 160);
        if (r.size() != 160 || base.size() != 160) continue;
        for (uint32_t id = 0; id < 32; ++id) {
            const uint32_t c0 = base[id * 5], c1 = r[id * 5];
            const uint32_t a0 = c0 >> 24, a1 = c1 >> 24;
            uint32_t want = a0;
            if (L.a < 1) {
                const float x = (float)a0 * L.a;
                want = (uint32_t)x + ((float)(uint32_t)x < x ? 1u : 0u);  // ceil
            }
            CHECK((c1 & 0xFFFFFF) == (c0 & 0xFFFFFF));
            CHECK(a1 == want);
            CHECK((a0 == 0) == (a1 == 0));
            CHECK(Fl(r[id * 5 + 1]) == Fl(base[id * 5 + 1]) * L.s);
            CHECK(Fl(r[id * 5 + 2]) == Fl(base[id * 5 + 2]) * L.s);
            CHECK(r[id * 5 + 3] == base[id * 5 + 3]);  // field 60 untouched
            CHECK(r[id * 5 + 4] == base[id * 5 + 4]);  // field 44 untouched
        }
    }
    // refusals
    std::vector<uint8_t> junk(64, 0);
    CHECK(!particlepatch::IsParticleBuilder(junk.data(), junk.size()));
    CHECK(!particlepatch::PatchParticleBuilder(junk.data(), junk.size(), 0.5f, 0.5f, out));
    CHECK(!particlepatch::IsParticleBuilder(stock.data(), stock.size() - 4));
    ID3DBlob* ps = nullptr;
    const char* kPs = "uint nAlphaTest; float4x4 matLookAt; RWByteAddressBuffer VertexBuffer : register(u1);"
                      "RWByteAddressBuffer ParticleBuffer : register(u2); float4 main() : SV_Target { return ParticleBuffer.Load(nAlphaTest*48) + VertexBuffer.Load(0) + matLookAt[0]; }";
    if (SUCCEEDED(D3DCompile(kPs, strlen(kPs), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, &ps, nullptr)) && ps) {
        CHECK(!particlepatch::IsParticleBuilder((uint8_t*)ps->GetBufferPointer(), ps->GetBufferSize()));
        ps->Release();
    }
    std::printf("synthetic: run on WARP ok\n");
}

static void Dump(const char* path) {
    const auto img = Load(path);
    CHECK(!img.empty());
    if (img.empty()) return;
    int found = 0;
    for (size_t i = 0; i + 32 <= img.size(); i += 4) {
        if (memcmp(&img[i], "DXBC", 4) != 0) continue;
        uint32_t sz;
        memcpy(&sz, &img[i + 24], 4);
        if (sz < 64 || sz > img.size() - i) continue;
        const uint8_t* b = &img[i];
        if (!particlepatch::IsParticleBuilder(b, sz)) continue;
        ++found;
        const std::vector<uint8_t> stock(b, b + sz);
        uint8_t sum[16];
        dxbcpatch::Checksum(b, sz, sum);
        CHECK(memcmp(sum, b + 4, 16) == 0);
        const std::string d0 = Dis(stock);
        std::vector<uint8_t> out;
        CHECK(!particlepatch::PatchParticleBuilder(b, sz, 1.f, 1.f, out));
        struct Lv { float a, s; } lv[3] = {{0.35f, 1.f}, {1.f, 0.6f}, {0.15f, 0.4f}};
        int sa = 0, ss = 0;
        for (const Lv& L : lv) {
            particlepatch::Sites st;
            const bool ok = particlepatch::PatchParticleBuilder(b, sz, L.a, L.s, out, &st);
            CHECK(ok);
            if (!ok) continue;
            const std::string d1 = Dis(out);
            CHECK(!d1.empty());
            CHECK(Temps(d1) == Temps(d0) + 1);
            CHECK(Count(d1, "round_pi") - Count(d0, "round_pi") == st.alpha);
            CHECK(Count(d1, "bfi ") - Count(d0, "bfi ") == st.alpha);
            CHECK(Count(d1, "utof ") - Count(d0, "utof ") == st.alpha);
            CHECK(Count(d1, "ftou ") - Count(d0, "ftou ") == st.alpha);
            CHECK(Count(d1, "\nmul ") + Count(d1, " mul ") - Count(d0, "\nmul ") - Count(d0, " mul ") == st.alpha + st.scale);
            if (L.a < 1) CHECK(st.alpha >= 1);
            if (L.s != 1) CHECK(st.scale >= 2);
            ID3D11ComputeShader* sh = nullptr;
            CHECK(SUCCEEDED(g_dev->CreateComputeShader(out.data(), out.size(), nullptr, &sh)));
            if (sh) sh->Release();
            if (L.a < 1) sa = st.alpha;
            if (L.s != 1) ss = st.scale;
        }
        std::printf("  kernel @0x%zX %u B: alpha sites %d, size sites %d\n", i, sz, sa, ss);
    }
    std::printf("%s: %d particle builders\n", path, found);
    CHECK(found == 4);
}

int main(int argc, char** argv) {
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &g_dev, nullptr, &g_ctx);
    CHECK(SUCCEEDED(hr));
    if (FAILED(hr)) { std::printf("FAILED (no WARP device)\n"); return 1; }
    Synthetic();
    for (int i = 1; i < argc; ++i) Dump(argv[i]);
    g_ctx->Release();
    g_dev->Release();
    std::printf("%s particlepatch_test (%d dump%s)\n", fails ? "FAILED" : "PASS", argc - 1, argc == 2 ? "" : "s");
    return fails ? 1 : 0;
}
