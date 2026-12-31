// World shading's per-draw work (perf/vrs_ceiling.cpp): the same random recording with VrsReport = 1 (every draw tells the driver), as
// players have it, with VrsLight, and with both switched on and off on the way.
// Every draw must get the same rate; the driver must be told less. The recordings hold lists that share a line of the rate table,
// pipelines destroyed and replaced at the same address, bundles, other callers' rates, Close / Reset / ClearState and menu changes.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../perf/vrs_ceiling_test.h"
#include "../../perf/vrs_menu.h"
#include "../../perf/gpuopt.h"

extern "C" { void* gpuopt_orig0[96]{}, *gpuopt_orig1[96]{}, *gpuopt_thunks0[96]{}, *gpuopt_thunks1[96]{}; volatile uint8_t gpuopt_vrs[96]{}; }
using namespace vrsceil;
namespace {
int g_vtSlots[2]{79, 79};
void* dv[14]{}, *lv[79]{}, *pv[4]{};
struct Obj { void** vt; };
Obj g_device{dv};
struct List { void** vt; D3D12_SHADING_RATE rate; char pad[1008]; };  // 1 KB apart: many share a table line
struct Pso { void** vt; vrsselect::Meta meta; };
long g_sent = 0, g_reads = 0;
HRESULT STDMETHODCALLTYPE Private(void* p, REFGUID, UINT* n, void* out) { ++g_reads; memcpy(out, &static_cast<Pso*>(p)->meta, *n); return S_OK; }
ULONG STDMETHODCALLTYPE Release(void*) { return 1; }
HRESULT STDMETHODCALLTYPE Feature(void*, D3D12_FEATURE, void* out, UINT) {
    auto* o = static_cast<D3D12_FEATURE_DATA_D3D12_OPTIONS6*>(out);
    o->VariableShadingRateTier = D3D12_VARIABLE_SHADING_RATE_TIER_2;
    o->AdditionalShadingRatesSupported = TRUE;
    return S_OK;
}
HRESULT STDMETHODCALLTYPE Device(void*, REFIID, void** out) { *out = &g_device; return S_OK; }
D3D12_COMMAND_LIST_TYPE STDMETHODCALLTYPE Type(void*) { return D3D12_COMMAND_LIST_TYPE_DIRECT; }
void STDMETHODCALLTYPE Rate(void* l, D3D12_SHADING_RATE r, const D3D12_SHADING_RATE_COMBINER*) { ++g_sent; static_cast<List*>(l)->rate = r; }
HRESULT STDMETHODCALLTYPE Reset(void* l, void*, void*) { static_cast<List*>(l)->rate = D3D12_SHADING_RATE_1X1; return S_OK; }

List g_lists[80];
Pso g_psos[40];
ID3D12GraphicsCommandList* CL(List& l) { return reinterpret_cast<ID3D12GraphicsCommandList*>(&l); }
void Set(const char* key, bool on) { char reply[96]; gpuopt::SetVrsTuning(key, on ? "1" : "0", reply, sizeof reply); }
vrsselect::Meta RandomMeta(std::mt19937& r) {
    vrsselect::Meta m;
    m.reject = r() % 3 ? 0u : (unsigned)vrsselect::Blend;
    m.blendMask = m.reject ? 1u : 0u;
    m.count = 6 + r() % 3;
    for (unsigned i = 0; i < m.count; ++i) m.formats[i] = 28;
    m.depth = r() % 4 != 0;
    m.skin = r() % 5 ? 0u : 3u;
    m.worldVs = r() % 2;
    m.inputKnown = 1;
    m.shaderPolicy = r() % 2 ? 2u : 1u;
    m.motion = r() % 6 == 0;
    if (r() % 9 == 0) m.reject |= vrsselect::Unknown;
    return m;
}
enum Arm { Report, Normal, Light, Switching, Arms };
std::vector<int> Run(unsigned seed, Arm arm) {
    std::mt19937 r(seed), sw(seed + 1000);
    std::vector<int> drawn;
    g_vrsMode = 3; g_vrsWideExclude = 0; g_vrsMotionGuard = false; g_vrsLayouts = 7; g_vrsRate = 0;
    g_vrsBootMode = 3; g_vrsBootTracking = true; g_vrsSkipSkinned = g_vrsKeepCharacters = true;
    Set("VrsReport", true); Set("VrsReport", arm == Report);
    Set("VrsLight", arm == Light);
    for (auto& p : g_psos) { p.vt = pv; p.meta = RandomMeta(r); }
    InterlockedIncrement(&vrsselect::g_psoCreates);
    for (auto& l : g_lists) { l.vt = lv; VrsReset<0>(CL(l), nullptr, nullptr); }
    int cur = 0;
    for (int i = 0; i < 40000; ++i) {
        if (arm == Switching && sw() % 500 == 0) Set(sw() % 2 ? "VrsLight" : "VrsReport", sw() % 2 != 0);
        if (r() % 16 == 0) cur = (int)(r() % 80);
        List& l = g_lists[cur];
        auto* cl = CL(l);
        const unsigned what = r() % 100;
        if (what < 45) { const bool indirect = r() % 2 != 0; VrsApply(cl, 0, false, indirect); drawn.push_back(l.rate); }
        else if (what < 80) VrsTrack(cl, 0, cmdlist::slot::SetPipelineState, (uintptr_t)&g_psos[r() % 40]);
        else if (what < 88) VrsTrack(cl, 0, cmdlist::slot::OMSetRenderTargets, 6 + r() % 3);
        else if (what < 90) {  // a bundle: the hook runs first, then the bundle, which may leave another rate
            VrsTrack(cl, 0, cmdlist::slot::ExecuteBundle, 0);
            VrsApply(cl, 0, false, true);
            drawn.push_back(l.rate);
            if (r() % 2) l.rate = D3D12_SHADING_RATE_4X4;
        } else if (what < 92) {  // somebody else sets a rate
            VrsTrack(cl, 0, cmdlist::slot::RSSetShadingRate, 0);
            l.rate = r() % 2 ? D3D12_SHADING_RATE_2X2 : D3D12_SHADING_RATE_1X1;
        } else if (what < 94) {
            VrsTrack(cl, 0, cmdlist::slot::ClearState, (uintptr_t)&g_psos[r() % 40]);
            l.rate = D3D12_SHADING_RATE_1X1;
        } else if (what < 97) {
            VrsTrack(cl, 0, cmdlist::slot::Close, 0);
            VrsReset<0>(cl, nullptr, reinterpret_cast<ID3D12PipelineState*>(&g_psos[r() % 40]));
        } else if (what < 98) {  // a pipeline is destroyed, the next one gets its address (and is bound before it is used)
            Pso& p = g_psos[r() % 40];
            p.meta = RandomMeta(r);
            InterlockedIncrement(&vrsselect::g_psoCreates);
        } else if (r() % 4 == 0) {  // the menu
            const unsigned m = r() % 5;
            g_vrsMode = m < 2 ? 3 : m == 3 ? 2 : 1;
            g_vrsWideExclude = m == 4 ? 70u : 0u;
            g_vrsKeepCharacters = r() % 2 != 0;
            g_vrsRate = (int)(r() % 3);
        }
    }
    return drawn;
}
}  // namespace

int main() {
    SetSeam([](const char*, ...) {}, g_vtSlots);
    dv[2] = (void*)&Release; dv[13] = (void*)&Feature; lv[7] = (void*)&Device; lv[8] = (void*)&Type; pv[3] = (void*)&Private;
    gpuopt_orig0[77] = (void*)&Rate; gpuopt_thunks0[10] = (void*)&Reset;
    long sent[Arms]{}, reads[Arms]{};
    size_t draws = 0, coarse = 0;
    for (unsigned seed = 1; seed <= 30; ++seed) {
        std::vector<int> a[Arms];
        for (int arm = 0; arm < Arms; ++arm) {
            g_sent = g_reads = 0;
            a[arm] = Run(seed, (Arm)arm);
            sent[arm] += g_sent; reads[arm] += g_reads;
        }
        for (int arm = 1; arm < Arms; ++arm) {
            if (a[0].size() != a[arm].size()) return printf("FAIL seed %u: draw counts\n", seed), 1;
            for (size_t i = 0; i < a[0].size(); ++i)
                if (a[0][i] != a[arm][i]) return printf("FAIL seed %u arm %d draw %zu: rate %d with VrsReport, %d here\n", seed, arm, i, a[0][i], a[arm][i]), 1;
        }
        draws += a[0].size();
        for (int v : a[0]) coarse += v != 0;
    }
    if (!coarse || coarse == draws) return printf("FAIL the recordings test nothing (%zu of %zu coarse)\n", coarse, draws), 1;
    // a bundle at the end of one recording costs the next one a call, so at most one per recording
    if (sent[Normal] >= sent[Report] || labs(sent[Light] - sent[Normal]) > 30 || reads[Normal] != reads[Report] || reads[Light] >= reads[Normal]) return printf("FAIL no work saved: calls %ld %ld %ld, reads %ld %ld %ld\n", sent[Report], sent[Normal], sent[Light], reads[Report], reads[Normal], reads[Light]), 1;
    // the usual case: many draws in a row at one rate, a pipeline seen before
    Set("VrsReport", false); Set("VrsLight", true);
    g_vrsMode = 1; g_vrsWideExclude = 0;
    auto* cl = CL(g_lists[3]);
    VrsReset<0>(cl, nullptr, nullptr);
    VrsTrack(cl, 0, cmdlist::slot::SetPipelineState, (uintptr_t)&g_psos[0]);
    g_sent = g_reads = 0;
    for (int i = 0; i < 1000; ++i) { VrsTrack(cl, 0, cmdlist::slot::SetPipelineState, (uintptr_t)&g_psos[0]); VrsApply(cl, 0, false, true); }
    if (g_sent > 1 || g_reads) return printf("FAIL steady: %ld rate calls, %ld reads for 1000 draws\n", g_sent, g_reads), 1;
    // VrsShadowBlur: only the pipeline that blurs the sun's shadow mask, the next draw is back at full rate, both ways of telling the driver
    {
        alignas(8) unsigned char dx[32 + 8 + 8 + 4 + 8 + 236]{};
        const unsigned head[] = {0x43425844u, 0, 0, 0, 0, 1, sizeof dx, 2, 40, 52, 0x4F464653u, 4};  // two parts: SFI0 (4 bytes), then PSV0
        const unsigned part[] = {0x30565350u, 236};
        memcpy(dx, head, sizeof head); memcpy(dx + 52, part, sizeof part); memcpy(dx + 60, vrsselect::kShadowBlurPsv, 236);
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
        d.NumRenderTargets = 1; d.SampleDesc.Count = 1; d.PS = {dx, sizeof dx};
        auto read = [&](void* to, const void* from, size_t n) {  // never outside the shader
            const auto* f = static_cast<const unsigned char*>(from);
            if (f < dx || f + n > dx + sizeof dx) { printf("FAIL read outside the shader\n"); exit(1); }
            memcpy(to, from, n); return true;
        };
        auto found = [&] { return vrsselect::ShadowBlurKind(d, read); };
        bool ok = found() == 1;
        for (size_t i = 60; i < sizeof dx; ++i) { dx[i] ^= 1; ok = ok && !found(); dx[i] ^= 1; }
        d.PS.BytecodeLength -= 1; ok = ok && !found(); d.PS.BytecodeLength += 1;
        d.PS.BytecodeLength = 20; ok = ok && !found(); d.PS.BytecodeLength = sizeof dx;
        dx[36] = 0xFF; dx[39] = 0xFF; ok = ok && !found(); dx[36] = 52; dx[39] = 0;
        dx[28] = 200; ok = ok && !found(); dx[28] = 2;
        d.NumRenderTargets = 2; ok = ok && !found(); d.NumRenderTargets = 1;
        ok = ok && found() == 1;
        for (int i : {88, 92, 120, 124}) dx[60 + i] = 2;  // the mask in the other slot: the sideways blur
        ok = ok && found() == 2;
        dx[60 + 120] = 3; ok = ok && !found();
        d.PS = {}; ok = ok && !found();
        if (!ok) return printf("FAIL finding the shadow blur\n"), 1;
        Pso blur{pv, {}}, side{pv, {}}, other{pv, {}};
        for (Pso* p : {&blur, &side, &other}) { p->meta.reject = vrsselect::Shader; p->meta.count = 1; }
        blur.meta.shadowBlur = 1; side.meta.shadowBlur = 2;
        InterlockedIncrement(&vrsselect::g_psoCreates);
        g_vrsBootMode = 3; g_vrsBootTracking = true;
        char reply[96];
        if (gpuopt::SetVrsTuning("VrsShadowBlur", "1", reply, sizeof reply)) return printf("FAIL the shadow blur was taken without a pipeline\n"), 1;
        vrsselect::g_shadowBlurPsos = 1;
        const D3D12_SHADING_RATE want[] = {D3D12_SHADING_RATE_1X1, D3D12_SHADING_RATE_1X2, D3D12_SHADING_RATE_2X2};
        const struct { int mode; unsigned wide; } modes[] = {{3, 0}, {1, 70}, {0, 0}};
        for (int report = 0; report < 2; ++report) for (auto& m : modes) for (int level = 0; level <= 2; ++level) {
            Set("VrsReport", report != 0);
            g_vrsMode = m.mode; g_vrsWideExclude = m.wide;
            const char v[] = {(char)('0' + level), 0};
            if (!gpuopt::SetVrsTuning("VrsShadowBlur", v, reply, sizeof reply)) return printf("FAIL shadow blur %s: %s\n", v, reply), 1;
            VrsReset<0>(cl, nullptr, nullptr);
            VrsTrack(cl, 0, cmdlist::slot::OMSetRenderTargets, 1);
            for (Pso* p : {&other, &side, &blur, &other}) {
                VrsTrack(cl, 0, cmdlist::slot::SetPipelineState, (uintptr_t)p);
                VrsApply(cl, 0, false, false);
                const auto w = p == &other || !m.mode ? D3D12_SHADING_RATE_1X1 : p == &side && level == 1 ? D3D12_SHADING_RATE_2X1 : want[level];
                if (g_lists[3].rate != w) return printf("FAIL shadow blur %d mode %d report %d: rate %d, not %d\n", level, m.mode, report, g_lists[3].rate, w), 1;
            }
        }
        if (gpuopt::SetVrsTuning("VrsShadowBlur", "3", reply, sizeof reply)) return printf("FAIL shadow blur 3 was taken\n"), 1;
        gpuopt::SetVrsTuning("VrsShadowBlur", "0", reply, sizeof reply); Set("VrsReport", false);
    }
    printf("World shading: %zu draws, the same rates every way (%zu coarse); rate calls %ld -> %ld, pipeline reads %ld -> %ld PASS\n",
           draws, coarse, sent[Report], sent[Normal], reads[Normal], reads[Light]);
    return 0;
}
