// gpuopt.cpp - D3D12 barrier batching for Nioh 3's command lists (see gpuopt.h and notes\gpu-barriers.md).
// This file: settings, install into the command-list vtables, watch, hook clients, live switches. The other units: gpuopt_internal.h.
#include "gpuopt_internal.h"
#include "gpuclass.h"

namespace gpuopt {

Cfg g_cfg;
void (*g_log)(const char*, ...) = nullptr;
std::wstring g_iniPath;
std::string g_wine;
volatile LONG g_state = (LONG)State::Off;
volatile LONG g_batching = 0;
volatile LONG g_dropUndo = 0;
volatile LONG g_r2a = 0, g_r2b = 0, g_r1 = 0;  // live switches (Start copies the ini)
bool g_giHooks = false;  // 1.7.29: gimerge (GIProbe / GIMerge) needs them too
uintptr_t g_exeLo = 0, g_exeHi = 0;
volatile uintptr_t g_slLo = 0, g_slHi = 0;
RBFn g_origRB[2] = {};
Counters g_c{};

namespace {
// IIDs newer than the 10.0.22621 SDK headers (from the Agility SDK d3d12.h)
const GUID kIID_List8 = {0xee936ef9, 0x599d, 0x4d28, {0x93, 0x8e, 0x23, 0xc4, 0xad, 0x05, 0xce, 0x51}};
const GUID kIID_List9 = {0x34ed2808, 0xffe6, 0x4c2b, {0xb1, 0x1a, 0xca, 0xbd, 0x2b, 0x0c, 0x59, 0xe1}};
const GUID kIID_List10 = {0x7013c015, 0xd161, 0x4b63, {0xa0, 0x8c, 0x23, 0x85, 0x52, 0xdd, 0x8a, 0xcc}};

bool g_gpuProf = false;  // the GP profiler needs the hooks even with Barriers = 0 (batching then stays off)
bool g_skipFx = false;   // skipfx ([Debug] SkipFx diagnostic) needs them too
bool g_fgStamp = false;    // #168566 FGS FgStamp = 3 needs the PSO-bind slots (first PSO of each list)
SRWLOCK g_installLock = SRWLOCK_INIT;
void** g_vt[2] = {};
int g_vtSlots[2] = {};
// World shading alone hooks only the methods it needs (gpuopt_vrs). Batching, the rewrites and the diagnostics need all of them:
// a barrier may only be held back when every method that must see it first is hooked.
volatile LONG g_wantAll = 0;  // somebody needs all (set before the switch it is for; never taken back)
volatile LONG g_all = 0;      // all are hooked
bool g_ours[2][kSlots] = {};  // hooked by us (g_installLock)
}  // namespace

void LOG(const char* fmt, ...) {
    if (!g_log) return;
    char b[768];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(b, sizeof b, _TRUNCATE, fmt, ap);
    va_end(ap);
    g_log("GPUOPT: %s", b);
}

std::string ModuleOf(const void* p) {
    HMODULE m = nullptr;
    if (!p || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                  (LPCWSTR)p, &m))
        return "?";
    wchar_t w[MAX_PATH] = {};
    GetModuleFileNameW(m, w, MAX_PATH);
    const wchar_t* f = wcsrchr(w, L'\\');
    f = f ? f + 1 : w;
    char a[MAX_PATH] = {};
    WideCharToMultiByte(CP_UTF8, 0, f, -1, a, MAX_PATH, nullptr, nullptr);
    char r[MAX_PATH + 32];
    _snprintf_s(r, sizeof r, _TRUNCATE, "%s+0x%llX", a, (unsigned long long)((uintptr_t)p - (uintptr_t)m));
    return r;
}

namespace {
bool ImageRange(HMODULE m, uintptr_t& lo, uintptr_t& hi) {
    if (!m) return false;
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>((const uint8_t*)m + dos->e_lfanew);
    lo = (uintptr_t)m;
    hi = lo + nt->OptionalHeader.SizeOfImage;
    return true;
}

}  // namespace

void ResolveStreamline() {
    if (g_slLo) return;
    uintptr_t lo, hi;
    if (ImageRange(GetModuleHandleW(L"sl.interposer.dll"), lo, hi)) {
        g_slHi = hi;
        MemoryBarrier();
        g_slLo = lo;
    }
}

namespace {
// ---- install -------------------------------------------------------------------------------------------------------------
int SlotCount(IUnknown* list) {
    struct { const GUID* iid; int slots; } tab[] = {
        {&kIID_List10, 86}, {&kIID_List9, 84}, {&kIID_List8, 82},
        {&__uuidof(ID3D12GraphicsCommandList7), 81}, {&__uuidof(ID3D12GraphicsCommandList6), 80},
        {&__uuidof(ID3D12GraphicsCommandList5), 79}, {&__uuidof(ID3D12GraphicsCommandList4), 77},
        {&__uuidof(ID3D12GraphicsCommandList3), 68}, {&__uuidof(ID3D12GraphicsCommandList2), 67},
        {&__uuidof(ID3D12GraphicsCommandList1), 66}, {&__uuidof(ID3D12GraphicsCommandList), 60},
    };
    for (auto& t : tab) {
        IUnknown* q = nullptr;
        if (SUCCEEDED(list->QueryInterface(*t.iid, (void**)&q)) && q) {
            const bool same = *(void***)q == *(void***)list;  // single-inheritance chain: same vtable
            q->Release();
            if (same) return t.slots;
        }
    }
    return 0;
}

void ApplyFlushMask() {
    for (int i = 0; i < kSlots; ++i) {
        const Kind k = kSlotInfo[i].kind;
        gpuopt_flush[i] = (uint8_t)(k == kFlush || (k == kBind && !g_cfg.mergeAcrossBinds));
    }
}

bool PatchVtable(void** vt, int slots, int S, bool all) {
    void** orig = S ? gpuopt_orig1 : gpuopt_orig0;
    void** thunks = S ? gpuopt_thunks1 : gpuopt_thunks0;
    codepatch::PageUnlock page(vt, slots * sizeof(void*), PAGE_READWRITE);
    if (!page) {
        LOG("VirtualProtect(vtable %p) failed (%lu)", (void*)vt, GetLastError());
        return false;
    }
    bool* const ours = g_ours[S];
    for (int i = 0; i < slots; ++i)
        if (!ours[i]) orig[i] = vt[i];
    if (!ours[kSlotResourceBarrier]) g_origRB[S] = reinterpret_cast<RBFn>(vt[kSlotResourceBarrier]);
    MemoryBarrier();
    int n = 0;
    // every flush / bind slot first, ResourceBarrier last: a barrier is never deferred before all flush points exist
    for (int i = 0; i < slots; ++i) {
        const Kind k = kSlotInfo[i].kind;
        if ((k != kFlush && k != kBind) || ours[i] || (!all && !gpuopt_vrs[i] && i != cmdlist::slot::Reset)) continue;
        InterlockedExchangePointer(&vt[i], vrsceil::g_vrsBootMode && i == cmdlist::slot::Reset ?
            vrsceil::ResetHook(S) : thunks[i]);
        ours[i] = true;
        ++n;
    }
    if (all && !ours[kSlotResourceBarrier]) {
        InterlockedExchangePointer(&vt[kSlotResourceBarrier], S ? (void*)&HkResourceBarrier<1> : (void*)&HkResourceBarrier<0>);
        ours[kSlotResourceBarrier] = true;
    }
    page.Close();
    LOG("vtable set %d at %s: %d slots, %d thunks%s hooked (original %s)", S, ModuleOf(vt).c_str(), slots,
        n, all ? " + ResourceBarrier" : " (only what World shading needs)", ModuleOf((void*)g_origRB[S]).c_str());
    return true;
}

bool DoInstall(bool all) {
    wchar_t sys[MAX_PATH] = {};
    UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return false;
    HMODULE d3d12 = LoadLibraryW((std::wstring(sys) + L"\\d3d12.dll").c_str());
    if (!d3d12) {
        LOG("loading the system d3d12.dll failed (%lu)", GetLastError());
        return false;
    }
    auto create = reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice"));
    if (!create) return false;
    ID3D12Device* dev = nullptr;
    HRESULT hr = create(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), (void**)&dev);
    if (FAILED(hr) || !dev) {
        LOG("D3D12CreateDevice failed (hr %08lX)", (unsigned long)hr);
        return false;
    }
    void** vts[2] = {};
    int slots[2] = {};
    const D3D12_COMMAND_LIST_TYPE types[2] = {D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_TYPE_COMPUTE};
    for (int t = 0; t < 2; ++t) {
        ID3D12CommandAllocator* a = nullptr;
        ID3D12GraphicsCommandList* l = nullptr;
        if (SUCCEEDED(dev->CreateCommandAllocator(types[t], __uuidof(ID3D12CommandAllocator), (void**)&a)) &&
            SUCCEEDED(dev->CreateCommandList(0, types[t], a, nullptr, __uuidof(ID3D12GraphicsCommandList), (void**)&l))) {
            l->Close();
            vts[t] = *reinterpret_cast<void***>(l);
            slots[t] = SlotCount(l);
        }
        if (l) l->Release();
        if (a) a->Release();
    }
    dev->Release();  // dummies released before patching: none of their calls go through the hooks
    if (!vts[0] || slots[0] < 60) {
        LOG("could not create a dummy DIRECT command list (vtable %p, %d slots)", (void*)vts[0], slots[0]);
        return false;
    }
    if (!g_cfg.allowProxyLists && (!listowner::InD3D12Runtime(vts[0]) || (vts[1] && !listowner::InD3D12Runtime(vts[1])))) {
        LOG("command lists are wrapped by %s (not the D3D12 runtime) - hooks skipped for safety (GH #152; [GpuOpt] "
            "AllowProxyLists = 1 overrides)", ModuleOf(vts[0]).c_str());
        return false;
    }
    ApplyFlushMask();
    // the Pso tool patches three of these slots from its own thread: one installer at a time (it takes the same guard)
    const codepatch::FreezeGuard guard;
    if (!guard) {
        LOG("another hook installer did not finish - not installed");
        return false;
    }
    g_vt[0] = vts[0];
    g_vtSlots[0] = slots[0];
    if (!PatchVtable(vts[0], slots[0], 0, all)) return false;
    if (vts[1] && vts[1] != vts[0] && slots[1] >= 60) {
        g_vt[1] = vts[1];
        g_vtSlots[1] = slots[1];
        if (!PatchVtable(vts[1], slots[1], 1, all)) LOG("COMPUTE list vtable not hooked - compute lists pass through");
    } else {
        LOG("COMPUTE lists share the DIRECT vtable");
    }
    if (all) InterlockedExchange(&g_all, 1);
    return true;
}

// The rest of the methods, when batching or a rewrite is switched on in a game that World shading alone had hooked. g_installLock held.
bool HookTheRest() {
    const codepatch::FreezeGuard guard;
    if (!guard) return false;
    for (int s = 0; s < 2; ++s)
        if (g_vt[s] && g_ours[s][cmdlist::slot::Reset] && !PatchVtable(g_vt[s], g_vtSlots[s], s, true)) return false;
    InterlockedExchange(&g_all, 1);
    return true;
}

// 2.0.28: the Pso tool (pso_client.h) patches SetPipelineState / Reset / ClearState after this install when a user routes PSO
// binds (ColorFilters, FpsShaders ShaderHot, EngineFix particle twins); its hook calls on to ours, so that is a chain, not a replacement.
bool PsoForwards(void* slotValue, const void* want) {
    for (int hop = 0; hop < 4 && slotValue; ++hop) {
        void* next = psotool::ForwardsTo(slotValue);
        if (!next) return false;
        if (next == want) return true;
        slotValue = next;
    }
    return false;
}

DWORD WINAPI WatchThread(LPVOID) {
    unsigned vrsTicks=0;
    // someone restoring a slot we patched would let a deferred barrier slip past a flush point: stop deferring then
    for (;;) {
        Sleep(2000);
        vrsceil::ReportTick(++vrsTicks);
        if (!g_slLo) ResolveStreamline();
        for (int s = 0; s < 2; ++s) {
            if (!g_vt[s] || !g_all) continue;
            void** thunks = s ? gpuopt_thunks1 : gpuopt_thunks0;
            for (int i = 0; i < g_vtSlots[s]; ++i) {
                const Kind k = kSlotInfo[i].kind;
                const void* want = k == kBarrier ? (s ? (void*)&HkResourceBarrier<1> : (void*)&HkResourceBarrier<0>)
                                   : (vrsceil::g_vrsBootMode && i == cmdlist::slot::Reset) ? vrsceil::ResetHook(s)
                                   : (k == kFlush || k == kBind) ? thunks[i]
                                                                 : nullptr;
                if (want && g_vt[s][i] != want && !diag::SlotForwards(g_vt[s][i], want) && !PsoForwards(g_vt[s][i], want) && g_batching) {
                    InterlockedExchange(&g_batching, 0);
                    InterlockedExchange(&g_state, (LONG)State::Paused);
                    LOG("vtable set %d slot %d (%s) was replaced by %s - batching switched OFF for safety", s, i,
                        kSlotInfo[i].name, ModuleOf(g_vt[s][i]).c_str());
                }
            }
        }
    }
}

DWORD WINAPI AutoInstallThread(LPVOID) {
    const DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < 300000 && !(GetModuleHandleW(L"d3d12.dll") && GetModuleHandleW(L"dxgi.dll"))) Sleep(250);
    Sleep((DWORD)g_cfg.installDelaySec * 1000);
    if (g_state == (LONG)State::Waiting) {
        LOG("auto-install %lu ms after start", GetTickCount() - t0);
        InstallNow();
    }
    return 0;
}

int IniInt(const wchar_t* key, int def, int lo, int hi) {
    int v = (int)GetPrivateProfileIntW(L"GpuOpt", key, def, g_iniPath.c_str());
    return v < lo ? lo : v > hi ? hi : v;
}

}  // namespace

int DefaultAdapterUma(void (*log)(const char* fmt, ...)) { return gpuclass::OfDefault(log); }

void Start(const StartInfo& info) {
    g_log = info.log;
    g_iniPath = info.iniPath ? info.iniPath : L"";
    g_wine = info.wine ? info.wine : "";
    g_cfg.barriers = IniInt(L"Barriers", 0, 0, 2);
    g_cfg.mergeAcrossBinds = IniInt(L"MergeAcrossBinds", 1, 0, 1);
    g_cfg.dropDupUav = IniInt(L"DropDuplicateUav", 1, 0, 1);
    g_cfg.dropUndoPairs = IniInt(L"DropUndoPairs", 0, 0, 1);
    g_cfg.anyCaller = IniInt(L"AnyCaller", 0, 0, 1);
    g_cfg.maxBatch = IniInt(L"MaxBatch", 64, 2, kBatchCap);
    g_cfg.r2a = IniInt(L"R2a", 0, 0, 1);
    g_cfg.r2b = IniInt(L"R2b", 0, 0, 1);
    g_cfg.r1 = IniInt(L"R1", 0, 0, 1);
    g_cfg.traceRecords = IniInt(L"TraceRecords", 0, 0, 4000000);
    g_cfg.traceDelaySec = IniInt(L"TraceDelaySec", 30, 0, 3600);
    g_cfg.installDelaySec = IniInt(L"InstallDelaySec", 20, 0, 600);
    g_cfg.allowProxyLists = IniInt(L"AllowProxyLists", 0, 0, 1);
    if (HMODULE core = GetModuleHandleW(L"Core.dll"))  // the Pso tool hooks command lists too and follows this setting
        if (auto get = reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(core, "Nioh3Core_GetApi")))
            listowner::PublishOverride(get(NIOH3_CORE_API_VERSION), g_cfg.allowProxyLists != 0);
    GetPrivateProfileStringW(L"GpuOpt", L"DeferThreads", L"SynergisticDispatcher", g_cfg.deferThreads,
                             (DWORD)(sizeof g_cfg.deferThreads / sizeof(wchar_t)), g_iniPath.c_str());
    g_gpuProf = info.gpuProf;
    g_giHooks = info.giMerge;
    g_skipFx = info.skipFx;
    g_fgStamp = info.fgStamp;
    vrsceil::SetSeam(g_log, g_vtSlots);
    vrsceil::Start(g_iniPath.c_str());  // [Perf] Vrs* read once + VRS slot routing (vrs_ceiling.cpp)
    if (!info.wine) g_cfg.r2a = g_cfg.r2b = g_cfg.r1 = 0;  // the rewrites are designed for vkd3d-proton only
    // #180459: 1.8.2-1.8.90 forced Barriers 0 -> 2 so the menu row stayed live. That hooked every command-list method of the
    // game's D3D12 replay thread for nothing: thunk checks on every call plus 4 locked counters and a flush scan per
    // ResourceBarrier, with batching off (Main PC profile 169578: ~1.7 % of the replay thread, which sets PC2's frame).
    // Now Barriers = 0 with no other user of the hooks = Standby: nothing installed; the menu row (SetBatching) installs live.
    const bool others = g_cfg.traceRecords || g_gpuProf || g_giHooks || g_skipFx || g_fgStamp || g_cfg.r2a ||
                        g_cfg.r2b || g_cfg.r1;
    // World shading hooks only its own methods (draws, pipeline and target binds, list start and end), so with it on everything else
    // the game records, barriers above all, still goes straight to D3D12.
    const bool shading = vrsceil::g_vrsMode || vrsceil::SelectiveTracking();
    if (g_cfg.barriers || others) g_wantAll = 1;
    for (auto& p : g_pend) InitializeSRWLock(&p.lock);
    uintptr_t lo, hi;
    if (ImageRange(GetModuleHandleW(nullptr), lo, hi)) g_exeLo = lo, g_exeHi = hi;
    g_dropUndo = g_cfg.dropUndoPairs;
    g_r2a = g_cfg.r2a;
    g_r2b = g_cfg.r2b;
    g_r1 = g_cfg.r1;
    if (!g_wantAll && !shading) {
        g_batching = 0;
        g_state = (LONG)State::Standby;
        LOG("Barriers=0: command-list hooks NOT installed (no per-call cost on the replay thread, #180459); the GPU barrier "
            "batching menu row installs them when switched on");
        return;
    }
    g_batching = g_cfg.barriers == 1;
    g_state = (LONG)State::Waiting;
    LOG("Barriers=%d MergeAcrossBinds=%d DropDuplicateUav=%d DropUndoPairs=%d MaxBatch=%d DeferThreads=\"%ls\" "
        "AnyCaller=%d TraceRecords=%d R2a=%d R2b=%d R1=%d%s%s",
        g_cfg.barriers, g_cfg.mergeAcrossBinds, g_cfg.dropDupUav, g_cfg.dropUndoPairs, g_cfg.maxBatch,
        g_cfg.deferThreads, g_cfg.anyCaller, g_cfg.traceRecords, g_cfg.r2a, g_cfg.r2b, g_cfg.r1, g_wine.empty() ? "" : ", wine ", g_wine.c_str());
    if (HANDLE h = CreateThread(nullptr, 0, AutoInstallThread, nullptr, 0, nullptr)) CloseHandle(h);
}

// #168566 FgStamp = 3: Reset 10, ClearState 11, SetPipelineState 25 -> fgstamp::OnListCall (GpuOptSlow SlowFgStamp, observe only)
static void EnableFgStamp(const HookCtx& h) {
    h.mask[cmdlist::slot::Reset] = h.mask[cmdlist::slot::ClearState] = h.mask[cmdlist::slot::SetPipelineState] = 1;
    LOG("FGS: PSO-bind slots (SetPipelineState, Reset, ClearState) observed for FgStamp = 3");
}

// The GPU profiler (whoever set the Probe tool's sink) marks its own slots in its mask.
static void EnableGpuProf(const HookCtx& h) {
    static N3PbHooks hooks{};
    hooks.mask = h.mask;
    hooks.slots = h.slots;
    hooks.orig0 = h.orig0;
    hooks.orig1 = h.orig1;
    hooks.hold = h.hold;
    hooks.batching = []() -> int32_t { return g_batching != 0; };
    diag::Sink().hooks_ready(&hooks);
}

// The command-list hook clients (M5 F5): who needs the thunks (StartInfo flag), its own slot mask in gpuopt_thunks.asm (one
// cmp/jne per mask in THUNK), and how it marks its slots. InstallNow enables them in this order; GpuOptSlow runs them in
// kSlowOrder (RunSlow). A new client adds: a mask in gpuopt_thunks.asm (+ its cmp in THUNK), a row here, a Slow* step.
struct HookClient {
    const char* name;
    volatile uint8_t* mask;
    const bool* wanted;
    void (*enable)(const HookCtx&);
};
static const HookClient kHookClients[] = {
    {"GP", gpuopt_hook, &g_gpuProf, EnableGpuProf},                 // GP profiler + FC frame capture
    {"GIMERGE", gpuopt_hook2, &g_giHooks, gimerge::EnableHooks},    // GIProbe / GIMerge (also uses gpuopt_hold)
    {"SkipFx", gpuopt_hook3, &g_skipFx, skipfx::EnableHooks},       // [Debug] SkipFx diagnostic
    {"FgStamp", gpuopt_hook5, &g_fgStamp, EnableFgStamp},           // #168566 FGS FgStamp = 3 (first PSO per list, observe only)
};

bool InstallNow() {
    if (g_state == (LONG)State::Standby) return true;  // #180459: nothing wants the hooks (the osd install thread asks anyway)
    AcquireSRWLockExclusive(&g_installLock);
    bool ok = g_state == (LONG)State::Active || g_state == (LONG)State::Paused;
    if (g_state == (LONG)State::Waiting) {
        __try {
            ok = DoInstall(g_wantAll != 0);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ok = false;
            LOG("exception 0x%08lX during install", GetExceptionCode());
        }
        if (ok) {
            if (g_cfg.traceRecords) {
                g_trace = (TraceRec*)VirtualAlloc(nullptr, (SIZE_T)g_cfg.traceRecords * sizeof(TraceRec),
                                                  MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
                if (g_trace) {
                    g_traceCap = g_cfg.traceRecords;
                    if (HANDLE h = CreateThread(nullptr, 0, TraceThread, nullptr, 0, nullptr)) CloseHandle(h);
                }
            }
            if (HANDLE h = CreateThread(nullptr, 0, WatchThread, nullptr, 0, nullptr)) CloseHandle(h);
            for (const HookClient& k : kHookClients)
                if (*k.wanted) k.enable(HookCtx{k.mask, kSlots, gpuopt_orig0, g_vt[1] ? gpuopt_orig1 : nullptr, &gpuopt_hold});
            g_state = (LONG)(g_batching ? State::Active : State::Paused);
            LOG("installed - batching %s", g_batching ? "ON" : "off (counters only)");
        } else {
            g_state = (LONG)State::Failed;
            LOG("NOT installed - the game's command lists are untouched");
        }
    } else if (ok && g_wantAll && !g_all && !HookTheRest()) {
        ok = false;
        InterlockedExchange(&g_batching, 0);
        InterlockedExchange(&g_state, (LONG)State::Paused);
        LOG("the other command-list methods could not be hooked - batching stays off");
    }
    ReleaseSRWLockExclusive(&g_installLock);
    return ok;
}

State GetState() { return (State)g_state; }
const char* StateName(State s) {
    switch (s) {
        case State::Off: return "off";
        case State::Waiting: return "waiting for the renderer";
        case State::Active: return "on";
        case State::Paused: return "hooked, batching off";
        case State::Failed: return "failed (see log)";
        case State::Standby: return "off (not hooked)";
    }
    return "?";
}

DWORD WINAPI LateInstallThread(LPVOID) {  // #180459: batching switched on from Standby (DoInstall makes a throw-away device)
    const bool ok = InstallNow();
    LOG("live install for batching: %s", ok ? "hooks installed" : "FAILED - batching stays off");
    return 0;
}
// World shading alone is hooked, or about to be: all the methods are needed from now on.
static void NeedAll() {
    InterlockedExchange(&g_wantAll, 1);
    if (g_all || g_state == (LONG)State::Standby || g_state == (LONG)State::Off || g_state == (LONG)State::Failed) return;
    if (HANDLE h = CreateThread(nullptr, 0, [](void*) -> DWORD {
            if (g_state != (LONG)State::Waiting) InstallNow();  // while waiting, the install itself sees g_wantAll
            return 0;
        }, nullptr, 0, nullptr)) CloseHandle(h);
}

void SetBatching(bool on) {
    InterlockedExchange(&g_batching, on ? 1 : 0);
    if (on) NeedAll();
    if (on && InterlockedCompareExchange(&g_state, (LONG)State::Waiting, (LONG)State::Standby) == (LONG)State::Standby) {
        if (HANDLE h = CreateThread(nullptr, 0, LateInstallThread, nullptr, 0, nullptr)) CloseHandle(h);
        else InterlockedExchange(&g_state, (LONG)State::Failed), InterlockedExchange(&g_batching, 0);
        return;
    }
    if (g_state == (LONG)State::Active || g_state == (LONG)State::Paused)
        InterlockedExchange(&g_state, (LONG)(on ? State::Active : State::Paused));
}
bool Batching() { return g_batching != 0; }
int BarriersIni() { return g_cfg.barriers; }
void SetRewrite(int which, bool on) {
    volatile LONG* v = which == 0 ? &g_r2a : which == 1 ? &g_r2b : &g_r1;
    if (g_wine.empty()) return;  // no effect off Wine
    InterlockedExchange(v, on ? 1 : 0);
    if (on) NeedAll();
}
bool Rewrite(int which) { return (which == 0 ? g_r2a : which == 1 ? g_r2b : g_r1) != 0; }

void OnFrame() { Add(g_c.frames); vrsceil::VrsDiagFrame(); }

}  // namespace gpuopt
