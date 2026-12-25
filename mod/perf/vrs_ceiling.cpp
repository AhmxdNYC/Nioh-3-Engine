// vrs_ceiling.cpp - the VRS ceiling unit (rewrite M5 F6; was vrs_ceiling.inl compiled inside gpuopt.cpp's anonymous
// namespace). Owns the [Perf] Vrs* boot config (vrs_config.h, read once), the live tuning (menu + LiveCtl), the per-draw
// rate (RSSetShadingRate through gpuopt's original vtable slot), the Reset hook and the VRS log reports.
// gpuopt routes the draw/bind slots here (gpuopt_vrs mask) and calls VrsTrack/VrsApply last in GpuOptSlow (SlowVrs).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "vrs_ceiling.h"
#include "vrs_ceiling_test.h"
#include "vrs_config.h"
#include "vrs_menu.h"
#include "gpuopt.h"

extern "C" {
// gpuopt_thunks.asm: original methods, gpuopt's thunks, and the VRS slow-path slot mask
extern void* gpuopt_orig0[cmdlist::kSlots];
extern void* gpuopt_orig1[cmdlist::kSlots];
extern void* gpuopt_thunks0[cmdlist::kSlots];
extern void* gpuopt_thunks1[cmdlist::kSlots];
extern volatile uint8_t gpuopt_vrs[cmdlist::kSlots];
}

namespace vrsceil {

namespace {
LogFn g_log = nullptr;           // dllmain's Log; lines carry gpuopt's "GPUOPT: " prefix as before
const int* g_vtSlots = nullptr;  // gpuopt's per-set list vtable slot count (0 until gpuopt hooked that set)
int VtSlots(int set) { return g_vtSlots ? g_vtSlots[set] : 0; }
void LOG(const char* fmt, ...) {
    if (!g_log) return;
    char b[768];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(b, sizeof b, _TRUNCATE, fmt, ap);
    va_end(ap);
    g_log("GPUOPT: %s", b);
}
}  // namespace

void SetSeam(LogFn log, const int* vtSlots) { g_log = log; g_vtSlots = vtSlots; }

// Ceiling experiment: no pass/UI exclusions. Cache only scalar capability data;
// reset refreshes it from the actual list device, never the dummy install device.
// #79098: the five tuning values are read on every draw, so a menu change reaches the next draw. One aligned write each;
// a frame that sees old and new values mixed is legal, RSSetShadingRate may change between any two draws.
volatile int g_vrsMode = 0;
bool g_vrsMotionGuard = false;
volatile unsigned g_vrsWideExclude=0; volatile LONG64 g_vrsWideCalls[vrsselect::WClassN]{}, g_vrsWideCoarse=0, g_vrsWideFine=0;
volatile unsigned g_vrsLayouts=7; volatile int g_vrsRate=0; volatile bool g_vrsSkipSkinned=true, g_vrsKeepCharacters=true;
// Fixed at startup: which draw hooks exist and whether tracking slots are routed. A later Off must not unhook anything.
int g_vrsBootMode = 0; bool g_vrsBootTracking = false;
volatile bool g_vrsLight = false, g_vrsReport = false;
volatile int g_vrsShadowBlur = 0;
struct VrsSignature {
    vrsselect::Meta meta; volatile LONG64 coarse=0, fine=0, skinEvidence=0, skinRejected=0, characterRejected=0; volatile LONG reasons=0, legacyReasons=0;
};
VrsSignature g_vrsSig[256]; unsigned g_vrsSigN=0; SRWLOCK g_vrsSigLock=SRWLOCK_INIT;
volatile LONG64 g_vrsObserved=0, g_vrsTagged=0;
// Capture the first 200 intercepted draw calls between two Present boundaries,
// once per report interval. Render threads copy scalars; the watch thread logs.
struct VrsDrawSample { vrsselect::Meta meta; unsigned reason=0, bound=0; bool known=false, indirect=false; };
VrsDrawSample g_vrsSamples[248];
volatile LONG g_vrsSurfaceCount=0, g_vrsSurfaceLayouts[3]{};
SRWLOCK g_vrsSampleLock=SRWLOCK_INIT;
volatile LONG g_vrsSampleState=3, g_vrsSampleCount=0; // 3=arm, 1=record, 2=ready
unsigned long long g_vrsFrame=0, g_vrsSampleFrame=0;
void VrsDiagFrame() {
    if (!g_vrsReport || !SelectiveTracking()) return;
    AcquireSRWLockExclusive(&g_vrsSampleLock);
    ++g_vrsFrame;
    if (g_vrsSampleState==1) InterlockedExchange(&g_vrsSampleState,2);
    else if (g_vrsSampleState==3) {
        g_vrsSampleFrame=g_vrsFrame; InterlockedExchange(&g_vrsSampleCount,0);
        g_vrsSurfaceCount=0; for(auto& n:g_vrsSurfaceLayouts) n=0;
        InterlockedExchange(&g_vrsSampleState,1);
    }
    ReleaseSRWLockExclusive(&g_vrsSampleLock);
}
void VrsDiagDraw(const vrsselect::Meta& m,unsigned reason,unsigned bound,bool known,bool indirect) {
    if (InterlockedCompareExchange(&g_vrsSampleState,0,0)!=1) return;
    AcquireSRWLockShared(&g_vrsSampleLock);
    if (g_vrsSampleState==1) {
        LONG n=InterlockedIncrement(&g_vrsSampleCount)-1;
        if (n<200) g_vrsSamples[n]={m,reason,bound,known,indirect};
        // Reserve 16 records per surface layout so shadow passes cannot starve
        // character diagnostics. These are additional samples, not extra draws.
        if(m.shaderPolicy==2 && m.count>=6 && m.count<=8 &&
           InterlockedIncrement(&g_vrsSurfaceLayouts[m.count-6])<=16) {
            LONG surface=InterlockedIncrement(&g_vrsSurfaceCount)-1;
            g_vrsSamples[200+surface]={m,reason,bound,known,indirect};
        }
    }
    ReleaseSRWLockShared(&g_vrsSampleLock);
}
void VrsReportDraws() {
    VrsDrawSample copy[248]; LONG count=0, surfaces=0; unsigned long long frame=0;
    AcquireSRWLockExclusive(&g_vrsSampleLock);
    if (g_vrsSampleState==2) {
        count=g_vrsSampleCount<200 ? g_vrsSampleCount : 200; frame=g_vrsSampleFrame;
        memcpy(copy,g_vrsSamples,count*sizeof copy[0]);
        surfaces=g_vrsSurfaceCount; memcpy(copy+count,g_vrsSamples+200,surfaces*sizeof copy[0]);
        InterlockedExchange(&g_vrsSampleState,3);
    }
    ReleaseSRWLockExclusive(&g_vrsSampleLock);
    if (!count && !surfaces) return;
    LOG("VRS draw capture frame=%llu calls=%ld cap=200 surfaceSamples=%ld cap=16-per-layout; legacyShape bits: layout1 dsv2 depthOff4 cullNone8 GS16; shaderPolicy 0=unverified 1=verified 2=captured-layout",frame,count,surfaces);
    for(LONG i=0;i<count+surfaces;++i) {
        const auto& s=copy[i]; const auto& m=s.meta;
        LOG("VRS draw frame=%llu i=%ld surfaceSample=%u reject=0x%X legacyShape=0x%X shaderPolicy=%u n=%u rt=%u,%u,%u,%u,%u,%u,%u,%u dsv=%u depth=%u cull=%u gs=%u blendMask=0x%X bind=%u/%u indirect=%u skin=0x%X input=%u/%u vs=%08X%08X%08X%08X worldVs=%u",
            frame,i,(unsigned)(i>=count),s.reason,m.legacyShape,m.shaderPolicy,m.count,m.formats[0],m.formats[1],m.formats[2],m.formats[3],m.formats[4],m.formats[5],m.formats[6],m.formats[7],
            m.dsv,m.depth,m.cull,m.geometry,m.blendMask,s.known,s.bound,s.indirect,m.skin,m.inputKnown,m.inputCount,m.vsHash[0],m.vsHash[1],m.vsHash[2],m.vsHash[3],m.worldVs);
    }
}
int VrsSignatureIndex(const vrsselect::Meta& m) {
    AcquireSRWLockExclusive(&g_vrsSigLock);
    int found=-1;
    for (unsigned i=0;i<g_vrsSigN;++i) if (g_vrsSig[i].meta.count==m.count &&
        !memcmp(g_vrsSig[i].meta.formats,m.formats,sizeof m.formats)) { found=(int)i; break; }
    if (found<0 && g_vrsSigN<256) { found=(int)g_vrsSigN++; g_vrsSig[found].meta=m; }
    ReleaseSRWLockExclusive(&g_vrsSigLock); return found;
}
void VrsReportSignatures() {
    if (!SelectiveTracking()) return;
    VrsReportDraws();
    const LONG64 total=InterlockedCompareExchange64(&g_vrsObserved,0,0);
    const LONG64 tagged=InterlockedCompareExchange64(&g_vrsTagged,0,0);
    LOG("VRS coverage mode=%d motion1x1=%d layouts=%u rate=%s skipSkinned=%d keepCharacters=%d tagged_calls=%lld total_calls=%lld (cumulative draw API calls, not expanded indirect draws)",g_vrsMode,g_vrsMotionGuard,g_vrsLayouts,vrsselect::RateName(vrsselect::SelectiveRate(g_vrsRate)),g_vrsSkipSkinned,g_vrsKeepCharacters,tagged,total);
    if (g_vrsWideExclude) {
        LONG64 n[vrsselect::WClassN]; for (unsigned b=0;b<vrsselect::WClassN;++b) n[b]=InterlockedCompareExchange64(&g_vrsWideCalls[b],0,0);
        LOG("VRS wide exclude=0x%X coarse=%lld fine=%lld classCalls unknown=%lld blend=%lld noDepth=%lld depthOnly=%lld forward=%lld motion=%lld skinned=%lld gbuffer=%lld",
            g_vrsWideExclude,InterlockedCompareExchange64(&g_vrsWideCoarse,0,0),InterlockedCompareExchange64(&g_vrsWideFine,0,0),n[0],n[1],n[2],n[3],n[4],n[5],n[6],n[7]);
    }
    // Entries never move and their meta is written once, under the lock that raises the count: only the count needs the lock, which the render
    // thread takes for a new signature. Writing to the log takes long.
    AcquireSRWLockShared(&g_vrsSigLock);
    const unsigned signatures=g_vrsSigN;
    ReleaseSRWLockShared(&g_vrsSigLock);
    for (unsigned i=0;i<signatures;++i) {
        const auto& q=g_vrsSig[i]; if (!q.coarse && !q.fine) continue;
        const auto& m=q.meta;
        const LONG64 coarse=InterlockedCompareExchange64(&g_vrsSig[i].coarse,0,0), fine=InterlockedCompareExchange64(&g_vrsSig[i].fine,0,0);
        LOG("VRS signature n=%u rt=%u,%u,%u,%u,%u,%u,%u,%u taggedCoarse=%lld total=%lld fine1x1=%lld rejectOR=0x%lX legacyShapeOR=0x%lX firstDSV=%u firstDepth=%u firstCull=%u firstGS=%u skinCalls=%lld skinRejected=%lld characterRejected=%lld",
            m.count,m.formats[0],m.formats[1],m.formats[2],m.formats[3],m.formats[4],m.formats[5],m.formats[6],m.formats[7],coarse,coarse+fine,fine,q.reasons,q.legacyReasons,m.dsv,m.depth,m.cull,m.geometry,InterlockedCompareExchange64(&g_vrsSig[i].skinEvidence,0,0),InterlockedCompareExchange64(&g_vrsSig[i].skinRejected,0,0),InterlockedCompareExchange64(&g_vrsSig[i].characterRejected,0,0));
    }
}
volatile LONG64 g_vrsLists = 0, g_vrsDraws = 0, g_vrsIndirect = 0, g_vrsMiss = 0;
struct VrsEntry { void* list = nullptr; bool fourByFour = false; bool supported = false;
    vrsselect::Meta meta; unsigned boundCount=0; bool bindingKnown=false; int signature=-1;
};
thread_local VrsEntry t_vrs[16];
thread_local bool t_vrsBusy = false;
VrsEntry& VrsCaps(void* self, int set, bool refresh) {
    auto& e = t_vrs[((uintptr_t)self >> 4) & 15];
    if (!refresh && e.list == self) return e;
    e = {}; e.list = self;
    auto* list = static_cast<ID3D12GraphicsCommandList*>(self);
    if (VtSlots(set) < 79 || list->GetType() != D3D12_COMMAND_LIST_TYPE_DIRECT) return e;
    ID3D12Device* dev = nullptr;
    D3D12_FEATURE_DATA_D3D12_OPTIONS6 opt{};
    HRESULT hr = list->GetDevice(__uuidof(ID3D12Device), (void**)&dev);
    if (SUCCEEDED(hr) && dev) {
        hr = dev->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6, &opt, sizeof opt);
        dev->Release();
    } else hr = E_NOINTERFACE;
    e.supported = SUCCEEDED(hr) && opt.VariableShadingRateTier >= D3D12_VARIABLE_SHADING_RATE_TIER_1;
    e.fourByFour = opt.VariableShadingRateTier >= D3D12_VARIABLE_SHADING_RATE_TIER_2 && opt.AdditionalShadingRatesSupported;
    static volatile LONG reports = 0;
    if (InterlockedIncrement(&reports) <= 8)
        LOG("VRS ceiling actual-list=%p OPTIONS6=%08lX tier=%d additional=%d mode=%d fourByFour=%d supported=%d",
            self, (unsigned long)hr, (int)opt.VariableShadingRateTier, (int)opt.AdditionalShadingRatesSupported,
            g_vrsMode, e.fourByFour, e.supported);
    return e;
}
inline D3D12_SHADING_RATE VrsRateNow(const VrsEntry& e) {
    const int mode = g_vrsMode;
    return mode == 3 ? vrsselect::SelectiveRate(g_vrsRate) : mode == 2 && e.fourByFour ? D3D12_SHADING_RATE_4X4 :
        mode ? D3D12_SHADING_RATE_2X2 : D3D12_SHADING_RATE_1X1;
}
// ---- Normal play: the driver is told a rate only when it is another one than the list has, and nothing is counted per draw for the log.
// [Perf] VrsReport = 1 (debug) tells it on every draw and collects the counts and samples; every draw gets the same rate either way.
// VrsLight also keeps the pipelines' data, so the driver is not asked for it on every bind.
// The rate a list has. Tagged with the list, so one lookup is right on any thread: a list is recorded by one thread at a time, and
// another list on the same line only costs a repeated call. Forgotten wherever the list's rate can change without us.
struct RateLine { volatile LONG64 v; char pad[56]; };  // a cache line each
RateLine g_rateOf[64];
LONG64 RateTag(void* list, D3D12_SHADING_RATE r) { return (LONG64)(((uint64_t)(uintptr_t)list << 8) | 0x80u | (unsigned)r); }
RateLine& RateAt(void* list) { return g_rateOf[(((uintptr_t)list >> 4) ^ ((uintptr_t)list >> 12)) & 63]; }
void RateForget(void* list) {
    RateLine& l = RateAt(list);
    if (((uint64_t)l.v >> 8) == ((uint64_t)(uintptr_t)list << 8 >> 8)) l.v = 0;
}
// A pipeline's data, kept per thread until any pipeline is created (vrsselect::g_psoCreates).
struct MetaLine { uintptr_t pso; LONG creates; vrsselect::Meta meta; };
constexpr unsigned kMetaLines = 512;
thread_local MetaLine* t_meta = nullptr;
vrsselect::Meta ReadMeta(uintptr_t pso) {
    vrsselect::Meta m; UINT bytes=sizeof m;
    if (FAILED(reinterpret_cast<ID3D12PipelineState*>(pso)->GetPrivateData(vrsselect::kMeta,&bytes,&m)) ||
        bytes!=sizeof m || m.version!=4 || m.count>8) m={};
    return m;
}
const vrsselect::Meta& MetaOf(uintptr_t pso) {
    static const vrsselect::Meta none;
    if (!pso) return none;
    if (!t_meta) t_meta = static_cast<MetaLine*>(VirtualAlloc(nullptr, sizeof(MetaLine) * kMetaLines, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    static thread_local vrsselect::Meta last;
    if (!t_meta) return last = ReadMeta(pso);
    const LONG creates = vrsselect::g_psoCreates;  // before the read: a create in between makes this line old, never wrong
    MetaLine& l = t_meta[((pso >> 5) ^ (pso >> 14)) & (kMetaLines - 1)];
    if (l.pso != pso || l.creates != creates) { l.meta = ReadMeta(pso); l.pso = pso; l.creates = creates; }
    return l.meta;
}
// Per thread, added to the shared counts at a list's Reset.
thread_local void* t_bundle = nullptr;  // the list about to run a bundle: its rate afterwards is not known
struct LightCount { LONG64 draws = 0, coarse = 0, sent = 0, blur = 0; };
thread_local LightCount t_light;
volatile LONG64 g_lightDraws = 0, g_lightCoarse = 0, g_lightSent = 0, g_lightBlur = 0;
void LightFlush() {
    InterlockedAdd64(&g_lightDraws, t_light.draws); InterlockedAdd64(&g_lightCoarse, t_light.coarse); InterlockedAdd64(&g_lightSent, t_light.sent);
    InterlockedAdd64(&g_lightBlur, t_light.blur);
    t_light = {};
}

void VrsBindPso(VrsEntry& e, uintptr_t pso) {
    if (!g_vrsReport) { e.meta = g_vrsLight ? MetaOf(pso) : pso ? ReadMeta(pso) : vrsselect::Meta{}; e.signature = -1; return; }
    const auto previous=e.meta; const int previousSignature=e.signature;
    e.meta = pso ? ReadMeta(pso) : vrsselect::Meta{};
    if (previousSignature>=0 && previous.count==e.meta.count &&
        !memcmp(previous.formats,e.meta.formats,sizeof previous.formats)) e.signature=previousSignature;
    else e.signature=VrsSignatureIndex(e.meta);
}
void VrsTrack(void* self, int set, int slot, uintptr_t a1) {
    // A bundle, another caller's RSSetShadingRate / Image, ClearState and the end of a recording: the list's rate is no longer ours.
    if (!t_vrsBusy && (slot==2 || slot==9 || slot==11 || slot==27 || slot==cmdlist::slot::RSSetShadingRate ||
                       slot==cmdlist::slot::RSSetShadingRateImage)) {
        RateForget(self);
        if (slot==27) t_bundle = self;
    }
    // Keeps running through a live Off or whole-frame mode, so Selective comes back with the true PSO and targets.
    if ((!g_vrsBootTracking && !SelectiveTracking()) || t_vrsBusy) return;
    if (slot==2 || slot==9) {
        auto& e=t_vrs[((uintptr_t)self>>4)&15]; if (e.list==self) e={}; return;
    }
    if (slot!=11 && slot!=25 && slot!=46 && slot!=68 && slot!=69 && slot!=27 && slot!=75) return;
    auto& e=VrsCaps(self,set,false);
    if (slot==25) VrsBindPso(e,a1);
    else if (slot==11) { e.bindingKnown=false; VrsBindPso(e,a1); }
    else if (slot==46 || slot==68) { e.boundCount=(unsigned)a1; e.bindingKnown=a1<=8; }
    else { e.bindingKnown=false; e.meta={}; e.signature=g_vrsReport ? VrsSignatureIndex(e.meta) : -1; }
}
unsigned VrsWideWhy(const vrsselect::Meta& m) {
    const unsigned c=vrsselect::WideClasses(m);
    for (unsigned b=0;b<vrsselect::WClassN;++b) if (c & (1u<<b)) InterlockedIncrement64(&g_vrsWideCalls[b]);
    const unsigned why=(c & g_vrsWideExclude) << 16;
    InterlockedIncrement64(why ? &g_vrsWideFine : &g_vrsWideCoarse);
    return why;
}
using RateFn = void(STDMETHODCALLTYPE*)(void*, D3D12_SHADING_RATE, const D3D12_SHADING_RATE_COMBINER*);
const D3D12_SHADING_RATE_COMBINER kPass[2] = {D3D12_SHADING_RATE_COMBINER_PASSTHROUGH, D3D12_SHADING_RATE_COMBINER_PASSTHROUGH};
void SendRate(void* self, int set, D3D12_SHADING_RATE rate) {
    reinterpret_cast<RateFn>((set ? gpuopt_orig1 : gpuopt_orig0)[cmdlist::slot::RSSetShadingRate])(self, rate, kPass);
}
unsigned WhyFine(const VrsEntry& e, bool indirect) {  // 0 = this draw may be coarse
    if (g_vrsMode == 3) return vrsselect::RejectDraw(e.meta,e.bindingKnown,e.boundCount,g_vrsMotionGuard,g_vrsLayouts,g_vrsSkipSkinned,g_vrsKeepCharacters,indirect);
    if (g_vrsWideExclude) return vrsselect::WideReject(e.meta, g_vrsWideExclude);
    return (e.meta.reject & vrsselect::Unknown) || !e.bindingKnown ? vrsselect::Unknown : e.meta.count>=3 && e.meta.motion ? vrsselect::Motion : 0u;
}
// The blur of the sun's shadow mask: only where World shading itself keeps it at full rate, never finer than that
D3D12_SHADING_RATE WithShadowBlur(const VrsEntry& e, D3D12_SHADING_RATE rate) {
    const int level = g_vrsShadowBlur;
    if (!level || !e.meta.shadowBlur || rate != D3D12_SHADING_RATE_1X1) return rate;
    ++t_light.blur;
    return vrsselect::ShadowBlurRate(level, e.meta.shadowBlur);
}
void ApplyQuick(void* self, int set, bool indirect) {
    ++t_light.draws;
    VrsEntry& e = VrsCaps(self, set, false);
    if (!e.supported) return;
    const D3D12_SHADING_RATE rate = WithShadowBlur(e, SelectiveTracking() && WhyFine(e, indirect) ? D3D12_SHADING_RATE_1X1 : VrsRateNow(e));
    t_light.coarse += rate != D3D12_SHADING_RATE_1X1;
    RateLine& l = RateAt(self);
    const LONG64 tag = RateTag(self, rate);
    const bool bundle = t_bundle == self;
    if (l.v == tag) return;
    SendRate(self, set, rate);
    if (bundle) t_bundle = nullptr;
    else l.v = tag;
    ++t_light.sent;
}
void VrsApply(void* self, int set, bool reset, bool indirect) {
    // A live Off still answers Reset with an explicit 1x1, so the next recording cannot keep a coarse rate.
    if ((!g_vrsMode && !(reset && g_vrsBootMode)) || t_vrsBusy) return;
    t_vrsBusy = true;
    if (!g_vrsReport && !reset) { ApplyQuick(self, set, indirect); t_vrsBusy = false; return; }
    if (reset) { LightFlush(); RateForget(self); }  // this Reset sends its rate below, the first draw once more
    if (SelectiveTracking() && !reset) InterlockedIncrement64(&g_vrsObserved);
    auto& e = VrsCaps(self, set, reset);
    if (e.supported) {
        const D3D12_SHADING_RATE coarse=VrsRateNow(e); D3D12_SHADING_RATE rate=coarse; unsigned why=0;
        if (SelectiveTracking()) {
            if (reset) rate=D3D12_SHADING_RATE_1X1;
            else {
                why = g_vrsMode!=3 && g_vrsWideExclude ? VrsWideWhy(e.meta) : WhyFine(e, indirect);
                rate=WithShadowBlur(e,why ? D3D12_SHADING_RATE_1X1 : coarse);
                VrsDiagDraw(e.meta,why,e.boundCount,e.bindingKnown,indirect);
                if (e.signature<0) e.signature=VrsSignatureIndex(e.meta);
                if (e.signature>=0) {
                    auto& q=g_vrsSig[e.signature];
                    InterlockedIncrement64(why ? &q.fine : &q.coarse);
                    if(e.meta.skin) InterlockedIncrement64(&q.skinEvidence);
                    if(why & vrsselect::Skinned) InterlockedIncrement64(&q.skinRejected);
                    if(why & vrsselect::Character) InterlockedIncrement64(&q.characterRejected);
                    InterlockedOr(&q.reasons,(LONG)why);
                    InterlockedOr(&q.legacyReasons,(LONG)e.meta.legacyShape);
                }
            }
        }
        SendRate(self, set, rate);
        if (SelectiveTracking() && !reset && rate!=D3D12_SHADING_RATE_1X1) InterlockedIncrement64(&g_vrsTagged);
        if (reset || rate != D3D12_SHADING_RATE_1X1) InterlockedIncrement64(reset ? &g_vrsLists : indirect ? &g_vrsIndirect : &g_vrsDraws);
    } else {
        InterlockedIncrement64(&g_vrsMiss);
        if (SelectiveTracking() && !reset) VrsDiagDraw(e.meta,vrsselect::Unknown,e.boundCount,e.bindingKnown,indirect);
    }
    t_vrsBusy = false;
}
template<int S> HRESULT STDMETHODCALLTYPE VrsReset(ID3D12GraphicsCommandList* list,
        ID3D12CommandAllocator* allocator, ID3D12PipelineState* pso) {
    // Use the normal thunk so flushing, the profiler and the Pso tool still run; preserve HRESULT.
    using Fn = HRESULT(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, ID3D12CommandAllocator*, ID3D12PipelineState*);
    HRESULT hr = reinterpret_cast<Fn>((S ? gpuopt_thunks1 : gpuopt_thunks0)[cmdlist::slot::Reset])(list, allocator, pso);
    if (SUCCEEDED(hr)) {
        VrsApply(list, S, true);
        if (g_vrsBootTracking || SelectiveTracking()) VrsBindPso(VrsCaps(list,S,false),reinterpret_cast<uintptr_t>(pso));
    }
    return hr;
}

void* ResetHook(int set) { return set ? (void*)&VrsReset<1> : (void*)&VrsReset<0>; }

void ReportTick(unsigned tick) {
    if (!g_vrsReport) {
        if (tick % 15 == 0 && g_vrsMode)
            LOG("VRS mode=%d light=%d: draws=%lld coarse=%lld rate calls sent=%lld (the rest had the rate already)", g_vrsMode, (int)g_vrsLight, g_lightDraws, g_lightCoarse, g_lightSent);
        if (tick % 15 == 0 && g_vrsMode && g_vrsShadowBlur)
            LOG("VRS shadow blur=%d: %lld draws, %ld pipelines found", g_vrsShadowBlur, g_lightBlur, vrsselect::g_shadowBlurPsos);
        return;
    }
    if (tick % 5 == 0) VrsReportSignatures();
    if (g_vrsMode) LOG("VRS ceiling mode=%d list_resets_tagged=%lld direct_draw_calls_tagged=%lld indirect_or_bundle_calls_tagged=%lld unsupported_calls=%lld",
        g_vrsMode, g_vrsLists, g_vrsDraws, g_vrsIndirect, g_vrsMiss);
}

void Start(const wchar_t* iniPath) {
    const vrscfg::Ini vrsIni = vrscfg::Read(iniPath);   // [Perf] Vrs* + the Handheld preset rule (vrs_config.h)
    g_vrsMode = vrscfg::Mode(vrsIni.mode);
    const bool vrsFromPreset = vrscfg::PresetTurnsOn(vrsIni);
    if (vrsFromPreset) g_vrsMode = vrscfg::kPresetMode;
    g_vrsMotionGuard = vrsIni.motion;
    g_vrsWideExclude = (g_vrsMode == 1 || g_vrsMode == 2) ? vrscfg::WideBoot((unsigned)vrsIni.wide) : 0;
    if (vrsFromPreset) { g_vrsWideExclude = (unsigned)vrscfg::kPresetWide; LOG("VRS: World shading on from [ExtraPerf] Preset %d (mode 1, glitter guard + sharp chars, wide exclude 0x%X) (#150301/#151155)", vrsIni.preset, g_vrsWideExclude); }
    LOG("VRS wide exclude=0x%X (#119730; modes 1/2 only; 0=plain whole frame; bits unknown1 blend2 noDepth4 depthOnly8 forward16 motion32 skinned64 gbuffer128)", g_vrsWideExclude);
    g_vrsLayouts = vrscfg::Layouts(vrsIni.layouts);
    g_vrsRate = vrscfg::Rate(vrsIni.rate);
    g_vrsSkipSkinned = vrsIni.skip;
    g_vrsKeepCharacters = vrsIni.keep;
    g_vrsLight = vrsIni.light;
    g_vrsReport = vrsIni.report;
    g_vrsShadowBlur = vrscfg::ShadowBlur(vrsIni.shadowBlur);
    LOG("VRS KeepCharacters=%d (mode3; conservative: only audited world VS + empty readable input layout + indirect calls can be coarse; direct/IA/unknown stay1x1; reject2048)",g_vrsKeepCharacters);
    LOG("VRS v4 layouts=%u rate=%s skipSkinned=%d (mode3 only; skin bits weight1 indices2; reject bits layout512 skinned1024; unknown/generic skin identity not inferred)",g_vrsLayouts,vrsselect::RateName(vrsselect::SelectiveRate(g_vrsRate)),g_vrsSkipSkinned);
    LOG("VRS selective=%d GBufferMotion1x1=%d (captured 6/7/8RT surface layouts use blend-only material policy; other layouts/alpha-blend/particles/post/UI remain 1x1; guard1 excludes whole motion MRT draw)",g_vrsMode==3,g_vrsMotionGuard);
    g_vrsBootMode = g_vrsMode; g_vrsBootTracking = SelectiveTracking();
    if (SelectiveTracking()) for (int i : {cmdlist::slot::Release,cmdlist::slot::Close,cmdlist::slot::ClearState,cmdlist::slot::SetPipelineState,cmdlist::slot::OMSetRenderTargets,cmdlist::slot::BeginRenderPass,cmdlist::slot::EndRenderPass,cmdlist::slot::SetPipelineState1}) gpuopt_vrs[i]=1;
    LOG("VRS ceiling mode=%d (0=off 1=2x2 2=4x4 with Tier2+additional else 2x2 3=selective VrsRate; started off = restart to turn on, started on = menu changes it live)", g_vrsMode);
    if (g_vrsMode) {
        gpuopt_vrs[cmdlist::slot::DrawInstanced] = gpuopt_vrs[cmdlist::slot::DrawIndexedInstanced] = gpuopt_vrs[cmdlist::slot::ExecuteBundle] =
            gpuopt_vrs[cmdlist::slot::ExecuteIndirect] = gpuopt_vrs[cmdlist::slot::DispatchMesh] = 1;
        // everything that can change a list's rate behind our back
        for (int i : {cmdlist::slot::Release, cmdlist::slot::Close, cmdlist::slot::ClearState, cmdlist::slot::RSSetShadingRate,
                      cmdlist::slot::RSSetShadingRateImage}) gpuopt_vrs[i] = 1;
        LOG("VRS light=%d (pipeline data is kept) report=%d (debug: counts and samples of the draws in this log)", (int)g_vrsLight, (int)g_vrsReport);
    }
}

}  // namespace vrsceil

// The gpuopt:: VRS API (gpuopt.h; menu, osd and LiveCtl call it) lives with the unit.
namespace gpuopt {
using namespace vrsceil;
static volatile LONG g_vrsMenuSupport = 0;
static volatile LONG g_vrs4x4 = -1;
void ObserveVrsDevice(ID3D12Device* device) {
    D3D12_FEATURE_DATA_D3D12_OPTIONS6 options{};
    const bool ok = device && SUCCEEDED(device->CheckFeatureSupport(
        D3D12_FEATURE_D3D12_OPTIONS6, &options, sizeof options));
    InterlockedExchange(&g_vrsMenuSupport,
        vrsmenu::Supported(ok, (unsigned)options.VariableShadingRateTier) ? 1 : -1);
    // #150941 menu strength 6 label: same test as the draw hook's fourByFour (vrs_ceiling.inl)
    InterlockedExchange(&g_vrs4x4, ok && options.VariableShadingRateTier >= D3D12_VARIABLE_SHADING_RATE_TIER_2 && options.AdditionalShadingRatesSupported ? 1 : 0);
}
int VrsSupport() { return (int)InterlockedCompareExchange(&g_vrsMenuSupport, 0, 0); }
int Vrs4x4() { return (int)InterlockedCompareExchange(&g_vrs4x4, 0, 0); }

// #79098: called by the menu on the Present thread. Plain value writes only, nothing is hooked or rebuilt here.
// #119730 LiveCtl 'Tuning.VrsMode' (0/1/2, needs a VRS boot) and 'Tuning.VrsWideExclude' (0-255, needs PSO data from a
// boot with VrsWideExclude != 0). One-launch A/B arms: off, plain whole frame (exclude 0) and each exclusion mask.
bool SetVrsTuning(const char* key, const char* val, char* reply, size_t n) {
    const bool light = !_stricmp(key, "VrsLight");
    if (light || !_stricmp(key, "VrsReport")) {  // A/B in one launch. VrsReport = 1 is also the old way: every draw tells the driver
        if (!g_vrsBootMode) { snprintf(reply, n, "%s needs a start with World shading on", key); return false; }
        const bool on = atoi(val) != 0;
        if (!light && !on && g_vrsReport) for (auto& l : g_rateOf) InterlockedExchange64(&l.v, 0);  // rates sent meanwhile are not in the table
        (light ? g_vrsLight : g_vrsReport) = on;
        snprintf(reply, n, "%s = %d", light ? "VrsLight" : "VrsReport", (int)on);
        LOG("LIVE tuning: %s", reply);
        return true;
    }
    if (!_stricmp(key, "VrsShadowBlur")) {
        const int v = atoi(val);
        if (!g_vrsBootMode || !g_vrsBootTracking) { snprintf(reply, n, "%s needs a start with World shading on", key); return false; }
        if (v < 0 || v > 2) { snprintf(reply, n, "%s out of range (got %s)", key, val); return false; }
        if (v && !vrsselect::g_shadowBlurPsos) {
            snprintf(reply, n, "%s: the shadow blur was not found in this game", key);
            LOG("LIVE tuning: %s", reply);
            return false;
        }
        g_vrsShadowBlur = v;
        snprintf(reply, n, "VrsShadowBlur = %d", v);
        LOG("LIVE tuning: %s (%ld pipelines found)", reply, vrsselect::g_shadowBlurPsos);
        return true;
    }
    const bool mode = !_stricmp(key, "VrsMode"), wide = !_stricmp(key, "VrsWideExclude");
    if (!mode && !wide) return false;
    const int v = atoi(val);
    if (!g_vrsBootMode || (wide && !g_vrsBootTracking)) {
        snprintf(reply, n, "%s needs a boot with VrsCeiling 1/2%s", key, wide ? " and VrsWideExclude != 0" : ""); return false;
    }
    if (mode ? (v < 0 || v > 2) : (v < 0 || v > 255)) { snprintf(reply, n, "%s out of range (got %s)", key, val); return false; }
    if (mode) g_vrsMode = v; else g_vrsWideExclude = (unsigned)v;
    snprintf(reply, n, "VrsMode = %d VrsWideExclude = 0x%X", g_vrsMode, g_vrsWideExclude);
    LOG("LIVE tuning: %s", reply);
    return true;
}
int VrsBootMode() { return g_vrsBootMode; }
bool VrsBootTracking() { return g_vrsBootTracking; }
void VrsSetLive(const vrsmenu::Values& raw) {
    if (!g_vrsBootMode) return;
    const vrsmenu::Values v = vrsmenu::Clamped(raw);
    g_vrsLayouts = (unsigned)v.layouts; g_vrsRate = v.rate;
    g_vrsSkipSkinned = v.skip; g_vrsKeepCharacters = v.keep;
    if (g_vrsBootTracking) g_vrsWideExclude = (unsigned)v.wide;  // classes were captured this boot; otherwise the ini applies next launch
    g_vrsMode = vrsmenu::LiveMode(v.mode, g_vrsMode, g_vrsBootMode, g_vrsBootTracking);
    LOG("VRS live: mode=%d (asked %d) layouts=%d rate=%s skipSkinned=%d keepCharacters=%d wide=0x%X", g_vrsMode, v.mode, v.layouts, vrsmenu::RateName(v.rate), v.skip, v.keep, g_vrsWideExclude);
}
}  // namespace gpuopt
