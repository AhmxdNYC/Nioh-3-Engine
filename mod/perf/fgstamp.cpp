// fgstamp.cpp - FGS (#168393): see fgstamp.h
#include <windows.h>
#include <d3d12.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>
#include "fgstamp.h"
#include "pso_client.h"
#include "../shared/gamerva.h"
#include "fgvo_calc.h"

namespace fgstamp {
volatile long g_on = 0;
namespace {
void (*g_log)(const char*, ...) = nullptr;
uintptr_t g_exeLo = 0, g_exeHi = 0;
uint32_t g_lo = 0x3770000, g_hi = 0x3790000;
int g_mode = 0;
uint32_t g_site = 0x4F9114;   // FgStamp = 3: ECL return RVA whose calls are split per list (#168566)
#define FLOG(fmt, ...) do { if (g_log) g_log("FGS: " fmt, __VA_ARGS__); } while (0)
#define F3LOG(fmt, ...) do { if (g_log) g_log("FGS3: " fmt, __VA_ARGS__); } while (0)

constexpr int kEnt = 256, kQ = 8;
struct Ent {
    ID3D12CommandAllocator* alloc = nullptr;
    ID3D12GraphicsCommandList* pre = nullptr;
    ID3D12GraphicsCommandList* post = nullptr;
    uint64_t fval = 0;   // != 0: in flight / not harvested
    uint32_t ra0 = 0, ra1 = 0;
};
// FgStamp = 3 split ring entry: n caller lists -> n + 1 timestamp lists (one EndQuery each, the last also resolves)
constexpr int kEnt3 = 64, kQ3 = 65;
struct Ent3 {
    ID3D12CommandAllocator* alloc = nullptr;
    ID3D12GraphicsCommandList* l[kQ3] = {};
    uint64_t fval = 0;   // != 0: in flight / not harvested
    uint32_t ra0 = 0, ra1 = 0;
    int n = 0;
    uint16_t ord = 0;
    uint32_t tag[64] = {};
};
struct QState {
    ID3D12CommandQueue* q = nullptr;
    D3D12_COMMAND_LIST_TYPE type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ID3D12Device* dev = nullptr;
    ID3D12Fence* fence = nullptr;
    uint64_t fenceVal = 0;
    double usPerTick = 0;
    ID3D12QueryHeap* heap = nullptr;
    ID3D12Resource* rb = nullptr;
    const uint64_t* rbMap = nullptr;
    int next = 0;
    bool bad = false;
    SRWLOCK lock = SRWLOCK_INIT;
    Ent ent[kEnt];
    ID3D12QueryHeap* heap3 = nullptr;   // FgStamp = 3 (DIRECT / COMPUTE queues whose setup worked)
    ID3D12Resource* rb3 = nullptr;
    const uint64_t* rbMap3 = nullptr;
    Ent3* ent3 = nullptr;
    int next3 = 0;
};
QState g_q[kQ];
SRWLOCK g_qLock = SRWLOCK_INIT;

struct Agg { uint64_t calls = 0, stamped = 0, drops = 0; double sumUs = 0; std::vector<float> us; };
using Key = std::tuple<int, uint32_t, uint32_t>;   // queue index, ECL site RVA, parent RVA
std::map<Key, Agg>* g_agg = nullptr;
SRWLOCK g_aggLock = SRWLOCK_INIT;
ULONGLONG g_winT0 = 0;

// ---- FgStamp = 3: first PSO of each command list (gpuopt slots Reset 10 / ClearState 11 / SetPipelineState 25) ----
constexpr uint32_t kLT = 16384;   // open addressing, never deleted (a list object is reused across frames; Reset re-tags it)
struct LSlot { void* volatile list; volatile uintptr_t pso; };
LSlot* g_lt = nullptr;
volatile long g_ltFull = 0;
thread_local bool t_own = false;   // our own timestamp lists are recording on this thread: not tagged
volatile long g_ord = 0;           // calls from g_site since the last Present
volatile long g_frames = 0;        // Presents in this log window
using Key3 = std::tuple<int, uint16_t, uint8_t, uint32_t>;   // queue, call ordinal in frame, list index, tag
std::map<Key3, Agg>* g_agg3 = nullptr;
std::map<uint32_t, Agg>* g_aggT = nullptr;                   // per tag (all ordinals / indices)
constexpr uint32_t kTagNone = 0, kTagRaw = 0x80000000u;     // no PSO bound / PSO unknown to the Pso tool (raw pointer bits)

LSlot* LFind(void* list, bool insert) {
    const uint32_t h = (uint32_t)((((uintptr_t)list >> 4) * 0x9E3779B97F4A7C15ull) >> 50);   // 14 bits
    for (uint32_t k = 0; k < 64; ++k) {
        LSlot& e = g_lt[(h + k) & (kLT - 1)];
        void* cur = e.list;
        if (cur == list) return &e;
        if (!cur) {
            if (!insert) return nullptr;
            void* prev = InterlockedCompareExchangePointer((PVOID volatile*)&e.list, list, nullptr);
            if (!prev || prev == list) return &e;
        }
    }
    return nullptr;
}
uint32_t TagOf(ID3D12CommandList* l) {
    LSlot* e = g_lt ? LFind(l, false) : nullptr;
    const uintptr_t pso = e ? e->pso : 0;
    if (!pso) return kTagNone;
    const uint32_t id = psotool::Tracking() ? psotool::PsoSetId((const void*)pso) : 0;
    return id ? id : (kTagRaw | (uint32_t)((pso >> 4) & 0x7FFFFFFF));
}

const char* TypeName(D3D12_COMMAND_LIST_TYPE t) {
    return t == D3D12_COMMAND_LIST_TYPE_DIRECT ? "DIRECT" : t == D3D12_COMMAND_LIST_TYPE_COMPUTE ? "COMPUTE" : t == D3D12_COMMAND_LIST_TYPE_COPY ? "COPY" : "OTHER";
}
uint32_t Rva(const void* p) {
    const uintptr_t a = (uintptr_t)p;
    return (a >= g_exeLo && a < g_exeHi) ? (uint32_t)(a - g_exeLo) : 1u;   // 1 = outside Nioh3.exe
}

int QueueIndex(ID3D12CommandQueue* q) {
    for (int i = 0; i < kQ; ++i) if (g_q[i].q == q) return i;
    AcquireSRWLockExclusive(&g_qLock);
    int r = -1;
    for (int i = 0; i < kQ && r < 0; ++i) if (g_q[i].q == q) r = i;
    for (int i = 0; i < kQ && r < 0; ++i) {
        if (g_q[i].q) continue;
        QState& s = g_q[i];
        s.type = q->GetDesc().Type;
        if (s.type == D3D12_COMMAND_LIST_TYPE_DIRECT || s.type == D3D12_COMMAND_LIST_TYPE_COMPUTE) {
            UINT64 f = 0;
            bool ok = SUCCEEDED(q->GetDevice(IID_PPV_ARGS(&s.dev))) && SUCCEEDED(q->GetTimestampFrequency(&f)) && f;
            ok = ok && SUCCEEDED(s.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&s.fence)));
            D3D12_QUERY_HEAP_DESC hd = {D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 2 * kEnt, 0};
            ok = ok && SUCCEEDED(s.dev->CreateQueryHeap(&hd, IID_PPV_ARGS(&s.heap)));
            D3D12_HEAP_PROPERTIES hp = {D3D12_HEAP_TYPE_READBACK};
            D3D12_RESOURCE_DESC rd = {};
            rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            rd.Width = 16ull * kEnt;
            rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
            rd.SampleDesc.Count = 1;
            rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            ok = ok && SUCCEEDED(s.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.rb)));
            void* m = nullptr;
            ok = ok && SUCCEEDED(s.rb->Map(0, nullptr, &m)) && m;
            s.rbMap = (const uint64_t*)m;
            s.usPerTick = f ? 1e6 / (double)f : 0;
            if (ok && g_mode >= 3) {   // #168566 split ring: kEnt3 x kQ3 timestamps
                D3D12_QUERY_HEAP_DESC hd3 = {D3D12_QUERY_HEAP_TYPE_TIMESTAMP, (UINT)(kEnt3 * kQ3), 0};
                D3D12_RESOURCE_DESC rd3 = rd;
                rd3.Width = 8ull * kEnt3 * kQ3;
                void* m3 = nullptr;
                const bool ok3 = SUCCEEDED(s.dev->CreateQueryHeap(&hd3, IID_PPV_ARGS(&s.heap3))) &&
                                 SUCCEEDED(s.dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd3, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&s.rb3))) &&
                                 SUCCEEDED(s.rb3->Map(0, nullptr, &m3)) && m3;
                if (ok3) {
                    s.rbMap3 = (const uint64_t*)m3;
                    s.ent3 = new Ent3[kEnt3];
                }
                FLOG("queue q%d: per-list split (FgStamp 3) %s", i, ok3 ? "ready" : "setup FAILED, whole calls only");
            }
            s.bad = !ok;
            FLOG("queue q%d %s %p: %s (timestamp %llu Hz)", i, TypeName(s.type), (void*)q, ok ? "stamped" : "setup FAILED, counted only", (unsigned long long)f);
        } else {
            s.bad = true;
            FLOG("queue q%d %s %p: counted only", i, TypeName(s.type), (void*)q);
        }
        s.q = q;
        r = i;
    }
    ReleaseSRWLockExclusive(&g_qLock);
    return r;
}

// s.lock held: harvest finished entries into the aggregate
void Harvest(QState& s, int qi) {
    const uint64_t done = s.fence->GetCompletedValue();
    for (Ent& e : s.ent) {
        if (!e.fval || e.fval > done) continue;
        const size_t i = (size_t)(&e - s.ent);
        const uint64_t t0 = s.rbMap[2 * i], t1 = s.rbMap[2 * i + 1];
        e.fval = 0;
        if (!t0 || t1 < t0) continue;
        const float us = (float)((double)(t1 - t0) * s.usPerTick);
        AcquireSRWLockExclusive(&g_aggLock);
        Agg& a = (*g_agg)[Key{qi, e.ra0, e.ra1}];
        ++a.stamped;
        a.sumUs += us;
        if (a.us.size() < 20000) a.us.push_back(us);
        ReleaseSRWLockExclusive(&g_aggLock);
    }
    if (!s.ent3) return;
    for (int i = 0; i < kEnt3; ++i) {
        Ent3& e = s.ent3[i];
        if (!e.fval || e.fval > done) continue;
        e.fval = 0;
        const uint64_t* t = s.rbMap3 + (size_t)i * kQ3;
        if (!t[0] || t[e.n] < t[0]) continue;
        AcquireSRWLockExclusive(&g_aggLock);
        Agg& whole = (*g_agg)[Key{qi, e.ra0, e.ra1}];   // the site's row keeps its whole-call time
        const float wus = (float)((double)(t[e.n] - t[0]) * s.usPerTick);
        ++whole.stamped;
        whole.sumUs += wus;
        if (whole.us.size() < 20000) whole.us.push_back(wus);
        for (int j = 0; j < e.n; ++j) {
            if (!t[j] || t[j + 1] < t[j]) continue;
            const float us = (float)((double)(t[j + 1] - t[j]) * s.usPerTick);
            Agg& a = (*g_agg3)[Key3{qi, e.ord, (uint8_t)j, e.tag[j]}];
            ++a.stamped;
            a.sumUs += us;
            if (a.us.size() < 4000) a.us.push_back(us);
            Agg& b = (*g_aggT)[e.tag[j]];
            ++b.stamped;
            b.sumUs += us;
            if (b.us.size() < 20000) b.us.push_back(us);
        }
        ReleaseSRWLockExclusive(&g_aggLock);
    }
}

// s.lock held: [T0] L0 [T1] ... [Tn] for n caller lists; e.l[n] also resolves the n + 1 stamps
bool Record3(QState& s, Ent3& e, int i, int n) {
    t_own = true;
    bool ok = e.alloc || SUCCEEDED(s.dev->CreateCommandAllocator(s.type, IID_PPV_ARGS(&e.alloc)));
    ok = ok && SUCCEEDED(e.alloc->Reset());
    const UINT base = (UINT)(i * kQ3);
    for (int j = 0; ok && j <= n; ++j) {
        if (!e.l[j]) ok = SUCCEEDED(s.dev->CreateCommandList(0, s.type, e.alloc, nullptr, IID_PPV_ARGS(&e.l[j])));   // created open
        else ok = SUCCEEDED(e.l[j]->Reset(e.alloc, nullptr));
        if (!ok) break;
        e.l[j]->EndQuery(s.heap3, D3D12_QUERY_TYPE_TIMESTAMP, base + (UINT)j);
        if (j == n) e.l[j]->ResolveQueryData(s.heap3, D3D12_QUERY_TYPE_TIMESTAMP, base, (UINT)(n + 1), s.rb3, 8ull * base);
        ok = SUCCEEDED(e.l[j]->Close());
    }
    t_own = false;
    return ok;
}

bool RecordLists(QState& s, Ent& e, int i);
bool Record(QState& s, Ent& e, int i) {   // #169103 m5: our lists stay out of the PSO table, like Record3
    t_own = true;
    const bool ok = RecordLists(s, e, i);
    t_own = false;
    return ok;
}
bool RecordLists(QState& s, Ent& e, int i) {
    if (!e.alloc) {
        if (FAILED(s.dev->CreateCommandAllocator(s.type, IID_PPV_ARGS(&e.alloc)))) return false;
        if (FAILED(s.dev->CreateCommandList(0, s.type, e.alloc, nullptr, IID_PPV_ARGS(&e.pre)))) return false;
        e.pre->Close();
        if (FAILED(s.dev->CreateCommandList(0, s.type, e.alloc, nullptr, IID_PPV_ARGS(&e.post)))) return false;
        e.post->Close();
    }
    if (FAILED(e.alloc->Reset()) || FAILED(e.pre->Reset(e.alloc, nullptr))) return false;
    e.pre->EndQuery(s.heap, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(2 * i));
    if (FAILED(e.pre->Close()) || FAILED(e.post->Reset(e.alloc, nullptr))) return false;
    e.post->EndQuery(s.heap, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(2 * i + 1));
    e.post->ResolveQueryData(s.heap, D3D12_QUERY_TYPE_TIMESTAMP, (UINT)(2 * i), 2, s.rb, 16ull * (UINT64)i);
    return SUCCEEDED(e.post->Close());
}
// ---- FGVO (#168806): CPU time of VideoOut 10F17E0 per drawing-swapchain Present (FgStamp != 0) ----
// cx-pc #168758: VideoOut 0x10F17E0 has one caller, `call 10F17E0` at 6D7A82 inside the pointer-called wrapper 6D7A68
// (rcx = [global], rdx, r8 = rdx, r9, [rsp+20h] = r9; 5 integer args, integer return). That call goes through a 14-byte
// `jmp [rip]` stub near the image (no stack change, so no unwind data is needed) to VoHook, which times the original with
// QPC. Bytes of the call and of the callee head are checked first; anything else = not installed, logged.
constexpr uint32_t kVoCall = 0x6D7A82;   // call 10F17E0 (E8 59 9D A1 00) in wrapper 6D7A68
constexpr uint32_t kVoFn = 0x10F17E0;    // VideoOut
const uint8_t kVoHead[] = {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x70};  // push rbx..r14 ; sub rsp,70h
const uint8_t kVoPre[] = {0x4C, 0x8B, 0xC2, 0x4C, 0x89, 0x4C, 0x24, 0x20};  // mov r8,rdx ; mov [rsp+20h],r9 (right before the call)
using VoFnT = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
VoFnT g_voOrig = nullptr;
fgvo::Acc g_vo;
SRWLOCK g_voLock = SRWLOCK_INIT;
volatile long g_voFrames = 0;
double g_qpcUs = 0;   // microseconds per QPC tick
bool g_voOn = false;

uint64_t VoHook(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) {
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    const uint64_t r = g_voOrig(a, b, c, d, e);
    QueryPerformanceCounter(&t1);
    AcquireSRWLockExclusive(&g_voLock);
    fgvo::AddCall(g_vo, (double)(t1.QuadPart - t0.QuadPart) * g_qpcUs);
    ReleaseSRWLockExclusive(&g_voLock);
    return r;
}

uint8_t* VoAllocIn(uintptr_t from, uintptr_t to, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gr = si.dwAllocationGranularity;
    MEMORY_BASIC_INFORMATION mbi;
    for (uintptr_t a = (from + gr - 1) & ~(gr - 1); a < to;) {
        if (!VirtualQuery((void*)a, &mbi, sizeof(mbi))) break;
        const uintptr_t rb = (uintptr_t)mbi.BaseAddress, re = rb + mbi.RegionSize;
        if (mbi.State == MEM_FREE) {
            const uintptr_t c = (rb + gr - 1) & ~(gr - 1);
            if (c >= from && c + size <= re && c + size <= to)
                if (void* p = VirtualAlloc((void*)c, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return (uint8_t*)p;
        }
        if (re <= a) break;
        a = re;
    }
    return nullptr;
}

// 5-byte call rel32 in one interlocked compare-exchange (8 or 16 bytes wide), like groupthink120::Retarget
bool VoRetarget(uintptr_t site, uintptr_t to) {
    const intptr_t dlt = (intptr_t)to - (intptr_t)(site + 5);
    if (dlt < INT32_MIN || dlt > INT32_MAX) return false;
    uint8_t nb[5] = {0xE8, 0, 0, 0, 0};
    const int32_t rel = (int32_t)dlt;
    memcpy(nb + 1, &rel, 4);
    const uintptr_t w8 = site & ~uintptr_t(7), w16 = site & ~uintptr_t(15);
    const bool fit8 = site + 5 <= w8 + 8;
    if (!fit8 && site + 5 > w16 + 16) return false;
    void* win = fit8 ? (void*)w8 : (void*)w16;
    const size_t wlen = fit8 ? 8 : 16;
    DWORD old = 0;
    if (!VirtualProtect(win, wlen, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok;
    if (fit8) {
        volatile LONG64* q = (volatile LONG64*)w8;
        const LONG64 cur = *q;
        LONG64 nw = cur;
        memcpy((uint8_t*)&nw + (site - w8), nb, 5);
        ok = InterlockedCompareExchange64(q, nw, cur) == cur;
    } else {
        volatile LONG64* q = (volatile LONG64*)w16;
        alignas(16) LONG64 cur[2] = {q[0], q[1]};
        LONG64 nw[2] = {cur[0], cur[1]};
        memcpy((uint8_t*)nw + (site - w16), nb, 5);
        ok = _InterlockedCompareExchange128(q, nw[1], nw[0], cur) != 0;
    }
    VirtualProtect(win, wlen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), win, wlen);
    return ok;
}

void VoInstall(uintptr_t base, uintptr_t hi) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpcUs = 1e6 / (double)f.QuadPart;
    const uint32_t callR = Grva(kVoCall), fnR = Grva(kVoFn);
    if (!callR || !fnR) {
        g_log("FGVO: not installed (VideoOut call site / function not found on this build)");
        return;
    }
    const uintptr_t site = base + Grva(kVoCall), fn = base + Grva(kVoFn);
    if (site < base + sizeof kVoPre || site + 5 > hi || fn + sizeof kVoHead > hi) {   // #169103: never read outside the image
        g_log("FGVO: not installed (VideoOut call site +%X / function +%X outside the image)", callR, fnR);
        return;
    }
    int32_t rel;
    memcpy(&rel, (const void*)(site + 1), 4);
    const bool ok = *(const uint8_t*)site == 0xE8 && site + 5 + (intptr_t)rel == fn &&
                    memcmp((const void*)(site - sizeof kVoPre), kVoPre, sizeof kVoPre) == 0 &&
                    memcmp((const void*)fn, kVoHead, sizeof kVoHead) == 0;
    if (!ok) {
        g_log("FGVO: not installed (VideoOut call bytes at +%X differ - another patch or build)", callR);
        return;
    }
    const uintptr_t reach = 0x7FF00000ull - (hi - base);
    uint8_t* stub = VoAllocIn(hi, hi + reach, 4096);
    if (!stub) stub = VoAllocIn(base > reach + 0x10000 ? base - reach : 0x10000, base, 4096);
    if (!stub) {
        g_log("FGVO: not installed (no executable page within 2 GB of the image)");
        return;
    }
    const uint8_t jmp[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};  // jmp qword ptr [rip+0]
    const uintptr_t to = (uintptr_t)&VoHook;
    memcpy(stub, jmp, sizeof jmp);
    memcpy(stub + sizeof jmp, &to, 8);
    FlushInstructionCache(GetCurrentProcess(), stub, 14);
    g_voOrig = (VoFnT)fn;
    if (!VoRetarget(site, (uintptr_t)stub)) {
        g_log("FGVO: not installed (call write failed)");
        return;
    }
    g_voOn = true;
    g_log("FGVO: installed - VideoOut +%X timed at its only call +%X (wrapper +6D7A68); every 30 s 'FGVO: ...' = calls and CPU us "
          "per drawing-swapchain Present (#168806)", fnR, callR);
}
}  // namespace

void Start(void (*log)(const char*, ...), const wchar_t* ini, const unsigned char* exe) {
    g_log = log;
    g_mode = (int)GetPrivateProfileIntW(L"Profiler", L"FgStamp", 0, ini);
    if (g_mode <= 0) return;
    wchar_t b[32];
    const wchar_t* defLo = gamerva::IsDlc2() ? L"3A80000" : L"3770000";
    const wchar_t* defHi = gamerva::IsDlc2() ? L"3AA8000" : L"3790000";
    GetPrivateProfileStringW(L"Profiler", L"FgStamp_Lo", defLo, b, 32, ini);
    g_lo = (uint32_t)wcstoul(b, nullptr, 16);
    GetPrivateProfileStringW(L"Profiler", L"FgStamp_Hi", defHi, b, 32, ini);
    g_hi = (uint32_t)wcstoul(b, nullptr, 16);
    GetPrivateProfileStringW(L"Profiler", L"FgStamp_Site", L"4F9114", b, 32, ini);
    g_site = (uint32_t)wcstoul(b, nullptr, 16);
    if (g_mode >= 3) {
        g_lt = (LSlot*)VirtualAlloc(nullptr, sizeof(LSlot) * kLT, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        g_agg3 = new std::map<Key3, Agg>();
        g_aggT = new std::map<uint32_t, Agg>();
    }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(exe);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(exe + dos->e_lfanew);
    g_exeLo = (uintptr_t)exe;
    g_exeHi = g_exeLo + nt->OptionalHeader.SizeOfImage;
    VoInstall(g_exeLo, g_exeHi);   // #168806 FGVO: VideoOut CPU time per Present (any FgStamp mode)
    g_agg = new std::map<Key, Agg>();
    g_winT0 = GetTickCount64();
    InterlockedExchange(&g_on, 1);
    FLOG("on, mode %d (%s), sites %X-%X, split site %X", g_mode,
         g_mode == 2 ? "every ECL call" : g_mode >= 3 ? "FFX range + per-list split of the split site (#168566)" : "ECL calls from the FFX range",
         g_lo, g_hi, g_site);
}

bool Before(ID3D12CommandQueue* q, UINT& n, ID3D12CommandList* const*& lists, void* retAddr, Call& c) {
    if (!g_on || !q) return false;
    SRWLOCK* held = nullptr;   // #169103 M1: s.lock while Before holds it; the __except releases it (no waiter hangs)
    __try {
        const int qi = QueueIndex(q);
        if (qi < 0) return false;
        QState& s = g_q[qi];
        // Site = the first Nioh3.exe frame at or above the ECL return address. A module that wraps the queue between the
        // game and this hook (Main PC in the field: "1 < 4F9114", #168722) would otherwise hide the game's call site, so
        // the split site / FFX range never matched there. ra1 = the frame above that site.
        uint32_t ra0 = Rva(retAddr);
        uint32_t ra1 = 0;
        void* fr[16];
        const USHORT nfr = RtlCaptureStackBackTrace(0, 16, fr, nullptr);
        bool seen = false;
        for (USHORT k = 0; k < nfr; ++k) {
            if (!seen) { seen = fr[k] == retAddr; continue; }
            const uint32_t r = Rva(fr[k]);
            if (ra0 == 1u) { if (r != 1u) ra0 = r; continue; }
            ra1 = r;
            break;
        }
        const bool split = g_mode >= 3 && ra0 == g_site && !s.bad && s.ent3 && n >= 1 && n <= 64;
        const bool want = split || (!s.bad && n <= 64 && (g_mode == 2 || (ra0 >= g_lo && ra0 < g_hi)));
        AcquireSRWLockExclusive(&g_aggLock);
        Agg& a = (*g_agg)[Key{qi, ra0, ra1}];
        ++a.calls;
        ReleaseSRWLockExclusive(&g_aggLock);
        if (!want) return false;
        AcquireSRWLockExclusive(&s.lock);
        held = &s.lock;
        if (split && !s.ent3) {   // #169103 M2: another thread's Record3 failed since `split` was read (s.ent3 = nullptr)
            held = nullptr;
            ReleaseSRWLockExclusive(&s.lock);
            return false;
        }
        Harvest(s, qi);
        if (split) {
            const long ord = InterlockedIncrement(&g_ord) - 1;
            const int i3 = s.next3;
            Ent3& e3 = s.ent3[i3];
            if (e3.fval) {   // split ring full
                held = nullptr;
                ReleaseSRWLockExclusive(&s.lock);
                AcquireSRWLockExclusive(&g_aggLock);
                ++(*g_agg)[Key{qi, ra0, ra1}].drops;
                ReleaseSRWLockExclusive(&g_aggLock);
                return false;
            }
            if (!Record3(s, e3, i3, (int)n)) {
                s.ent3 = nullptr;   // leaked on purpose (GPU may still reference earlier lists); whole calls stay stamped
                held = nullptr;
                ReleaseSRWLockExclusive(&s.lock);
                FLOG("q%d: recording the per-list timestamp lists failed - split off on this queue", qi);
                return false;
            }
            s.next3 = (i3 + 1) % kEnt3;
            e3.ra0 = ra0;
            e3.ra1 = ra1;
            e3.n = (int)n;
            e3.ord = (uint16_t)(ord < 0xFFFF ? ord : 0xFFFF);
            UINT k = 0;
            for (UINT j = 0; j < n; ++j) {
                e3.tag[j] = TagOf(lists[j]);
                c.arr[k++] = e3.l[j];
                c.arr[k++] = lists[j];
            }
            c.arr[k++] = e3.l[n];
            c.q = q;
            c.qi = qi;
            c.ent = i3;
            c.split = true;
            n = k;
            lists = c.arr;
            return true;   // s.lock stays held until After
        }
        const int i = s.next;
        Ent& e = s.ent[i];
        if (e.fval) {   // ring full (GPU > kEnt calls behind): skip this call
            held = nullptr;
            ReleaseSRWLockExclusive(&s.lock);
            AcquireSRWLockExclusive(&g_aggLock);
            ++(*g_agg)[Key{qi, ra0, ra1}].drops;
            ReleaseSRWLockExclusive(&g_aggLock);
            return false;
        }
        if (!Record(s, e, i)) {
            s.bad = true;
            held = nullptr;
            ReleaseSRWLockExclusive(&s.lock);
            FLOG("q%d: recording our timestamp lists failed - this queue is counted only from now", qi);
            return false;
        }
        s.next = (i + 1) % kEnt;
        e.ra0 = ra0;
        e.ra1 = ra1;
        c.arr[0] = e.pre;
        for (UINT k = 0; k < n; ++k) c.arr[k + 1] = lists[k];
        c.arr[n + 1] = e.post;
        c.q = q;
        c.qi = qi;
        c.ent = i;
        n += 2;
        lists = c.arr;
        return true;   // s.lock stays held until After
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_on, 0);
        if (held) ReleaseSRWLockExclusive(held);   // #169103 M1
        FLOG("exception 0x%08lX - FGS off", GetExceptionCode());
        return false;
    }
}

void After(Call& c) {
    if (c.qi < 0) return;
    QState& s = g_q[c.qi];
    if (SUCCEEDED(c.q->Signal(s.fence, s.fenceVal + 1))) {
        ++s.fenceVal;
        if (c.split) {
            if (s.ent3) s.ent3[c.ent].fval = s.fenceVal;
        } else {
            s.ent[c.ent].fval = s.fenceVal;
        }
        ReleaseSRWLockExclusive(&s.lock);
        return;
    }
    // #169103 m3: no fence value covers this submission, so its slot (allocator + lists) may still be in flight: never
    // reuse it (fval = max, Harvest never reaches it) and stop stamping this queue (s.bad: Before skips it from now)
    if (c.split) {
        if (s.ent3) s.ent3[c.ent].fval = ~0ull;
    } else {
        s.ent[c.ent].fval = ~0ull;
    }
    s.bad = true;
    ReleaseSRWLockExclusive(&s.lock);
    FLOG("q%d: Signal after a stamped call failed - this queue is counted only from now", c.qi);
}

void LogLine() {
    if (!g_on || !g_agg) return;
    if (g_voOn) {   // #168806 FGVO
        AcquireSRWLockExclusive(&g_voLock);
        const fgvo::Acc v = g_vo;
        g_vo = fgvo::Acc{};
        ReleaseSRWLockExclusive(&g_voLock);
        const long fr = InterlockedExchange(&g_voFrames, 0);
        const double sec = (double)(GetTickCount64() - g_winT0) / 1000.0;
        const fgvo::Row r = fgvo::Summ(v, fr, sec);
        g_log("FGVO: window %.1f s, %ld Presents (%.1f/s) | VideoOut 10F17E0: %llu calls, %.2f per Present | CPU us per call mean %.1f "
              "max %.1f | CPU us per Present %.1f | CPU ms/s %.3f", sec, fr, r.presentsPerSec, (unsigned long long)v.calls,
              r.callsPerPresent, r.usPerCall, v.maxUs, r.usPerPresent, r.msPerSec);
    }
    auto* w = new std::map<Key, Agg>();
    AcquireSRWLockExclusive(&g_aggLock);
    std::swap(w, g_agg);
    ReleaseSRWLockExclusive(&g_aggLock);
    const ULONGLONG now = GetTickCount64();
    const double sec = (double)(now - g_winT0) / 1000.0;
    g_winT0 = now;
    struct Row { Key k; Agg* a; double msps; };
    std::vector<Row> rows;
    for (auto& kv : *w) rows.push_back(Row{kv.first, &kv.second, kv.second.sumUs / 1000.0 / (sec > 0 ? sec : 1)});
    std::sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) { return x.msps != y.msps ? x.msps > y.msps : x.a->calls > y.a->calls; });
    FLOG("window %.1f s, %zu (queue, site) rows | queue | ECL site < parent | calls/s | stamped/s | drops | GPU us mean p50 p90 max | GPU ms/s", sec, rows.size());
    int shown = 0;
    for (Row& r : rows) {
        if (++shown > 40) break;
        Agg& a = *r.a;
        const int qi = std::get<0>(r.k);
        std::sort(a.us.begin(), a.us.end());
        auto pct = [&](double p) { return a.us.empty() ? 0.0 : (double)a.us[(std::min)(a.us.size() - 1, (size_t)(p * (double)(a.us.size() - 1) + 0.5))]; };
        FLOG("  q%d %s | %X < %X | %.1f | %.1f | %llu | %.1f %.1f %.1f %.1f | %.3f", qi, TypeName(g_q[qi].type), std::get<1>(r.k), std::get<2>(r.k),
             (double)a.calls / sec, (double)a.stamped / sec, (unsigned long long)a.drops, a.stamped ? a.sumUs / (double)a.stamped : 0.0,
             pct(0.5), pct(0.9), a.us.empty() ? 0.0 : (double)a.us.back(), r.msps);
    }
    delete w;
    if (g_mode < 3 || !g_agg3) return;
    auto* w3 = new std::map<Key3, Agg>();
    auto* wt = new std::map<uint32_t, Agg>();
    AcquireSRWLockExclusive(&g_aggLock);
    std::swap(w3, g_agg3);
    std::swap(wt, g_aggT);
    ReleaseSRWLockExclusive(&g_aggLock);
    const double fps = (double)InterlockedExchange(&g_frames, 0) / (sec > 0 ? sec : 1);
    const double div = sec > 0 ? sec : 1;
    auto pct = [](std::vector<float>& v, double p) {
        return v.empty() ? 0.0 : (double)v[(std::min)(v.size() - 1, (size_t)(p * (double)(v.size() - 1) + 0.5))];
    };
    auto tagStr = [](uint32_t t, char* buf, size_t n) {
        if (t == kTagNone) snprintf(buf, n, "none (no PSO bound)");
        else if (t & kTagRaw) snprintf(buf, n, "raw %08X (PSO unknown to the Pso tool)", t & 0x7FFFFFFF);
        else {
            int len = snprintf(buf, n, "set %u ", t);
            if (len > 0 && (size_t)len < n) psotool::DescribeSet(t, buf + len, n - (size_t)len);
        }
        return buf;
    };
    F3LOG("window %.1f s, %.1f presented frames/s, site %X, list table full %ld | by tag: tag | lists/s | GPU us p50 p90 | GPU ms/s | ms/frame",
         sec, fps, g_site, (long)g_ltFull);
    struct TRow { uint32_t t; Agg* a; double msps; };
    std::vector<TRow> tr;
    for (auto& kv : *wt) tr.push_back(TRow{kv.first, &kv.second, kv.second.sumUs / 1000.0 / div});
    std::sort(tr.begin(), tr.end(), [](const TRow& x, const TRow& y) { return x.msps > y.msps; });
    char tb[200];
    shown = 0;
    for (TRow& r : tr) {
        if (++shown > 30) break;
        std::sort(r.a->us.begin(), r.a->us.end());
        F3LOG("T %s | %.1f | %.1f %.1f | %.3f | %.3f", tagStr(r.t, tb, sizeof tb), (double)r.a->stamped / div, pct(r.a->us, 0.5),
             pct(r.a->us, 0.9), r.msps, fps > 0 ? r.msps / fps : 0.0);
    }
    F3LOG("by list: q | call# in frame . list# | tag | lists/s | GPU us p50 p90 | GPU ms/s | ms/frame (%zu rows, top 40)", w3->size());
    struct LRow { Key3 k; Agg* a; double msps; };
    std::vector<LRow> lr;
    for (auto& kv : *w3) lr.push_back(LRow{kv.first, &kv.second, kv.second.sumUs / 1000.0 / div});
    std::sort(lr.begin(), lr.end(), [](const LRow& x, const LRow& y) { return x.msps > y.msps; });
    shown = 0;
    for (LRow& r : lr) {
        if (++shown > 40) break;
        std::sort(r.a->us.begin(), r.a->us.end());
        F3LOG("L q%d | %u.%u | %s | %.1f | %.1f %.1f | %.3f | %.3f", std::get<0>(r.k), (unsigned)std::get<1>(r.k), (unsigned)std::get<2>(r.k),
             tagStr(std::get<3>(r.k), tb, sizeof tb), (double)r.a->stamped / div, pct(r.a->us, 0.5), pct(r.a->us, 0.9), r.msps,
             fps > 0 ? r.msps / fps : 0.0);
    }
    delete w3;
    delete wt;
}

bool WantsHooks() { return g_on && g_mode >= 3 && g_lt; }

void OnListCall(void* list, int slot, uintptr_t a1, uintptr_t a2) {
    if (!g_lt || !list || t_own) return;
    LSlot* e = LFind(list, true);
    if (!e) {
        InterlockedIncrement(&g_ltFull);
        return;
    }
    if (slot == 10) e->pso = a2;          // Reset(allocator, initial PSO): a new recording starts
    else if (!e->pso) e->pso = a1;        // ClearState(pso) 11 / SetPipelineState(pso) 25: first bind of this recording
}

void OnFrame() {
    if (g_voOn) InterlockedIncrement(&g_voFrames);   // #168806 FGVO: Presents of the drawing swapchain
    if (g_mode < 3 || !g_on) return;
    InterlockedExchange(&g_ord, 0);
    InterlockedIncrement(&g_frames);
}
}  // namespace fgstamp
