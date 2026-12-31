// gpuopt_trace.cpp - GpuOpt: records command-list calls and writes them as CSV ([GpuOpt] TraceRecords; off by default).
#include "gpuopt_internal.h"

namespace gpuopt {

TraceRec* g_trace = nullptr;
LONG g_traceCap = 0;

namespace {
volatile LONG g_traceN = 0;

// First two return addresses inside Nioh3.exe (unwound via .pdata by RtlCaptureStackBackTrace). Only called while tracing.
void CallerRvas(uint32_t& c1, uint32_t& c2) {
    void* fr[16] = {};
    USHORT n = RtlCaptureStackBackTrace(1, 16, fr, nullptr);
    c1 = c2 = 0;
    for (USHORT i = 0; i < n; ++i) {
        const uintptr_t a = (uintptr_t)fr[i];
        if (a < g_exeLo || a >= g_exeHi) continue;
        if (!c1) c1 = (uint32_t)(a - g_exeLo);
        else { c2 = (uint32_t)(a - g_exeLo); break; }
    }
}

}  // namespace

void TraceAdd(void* list, int set, int slot, int action, uint64_t a1, uint64_t a2, uint64_t a3, bool caller,
              ID3D12Resource* res) {
    if (!gpuopt_trace || !g_trace) return;
    const LONG i = InterlockedIncrement(&g_traceN) - 1;
    if (i >= g_traceCap) {
        gpuopt_trace = 0;
        return;
    }
    TraceRec& r = g_trace[i];
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    r.qpc = q.QuadPart;
    r.list = list;
    r.tid = GetCurrentThreadId();
    r.slot = (uint16_t)slot;
    r.action = (uint8_t)action;
    r.set = (uint8_t)set;
    r.callerRva = r.caller2Rva = 0;
    if (caller) CallerRvas(r.callerRva, r.caller2Rva);
    r.a1 = a1;
    r.a2 = a2;
    r.a3 = a3;
    r.resDim = r.resFlags = 0;
    if (res) {
        AcquireSRWLockExclusive(&g_resLock);
        const ResEnt* e = ResFind(res);
        r.resDim = e->dim;
        r.resFlags = e->flags;
        ReleaseSRWLockExclusive(&g_resLock);
    }
}

void TraceBarrier(void* list, int set, int action, const D3D12_RESOURCE_BARRIER& b, bool caller) {
    if (!gpuopt_trace) return;
    uint64_t res = 0, states = 0, sub = 0;
    ID3D12Resource* dres = nullptr;
    if (b.Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION) {
        res = (uint64_t)b.Transition.pResource;
        dres = b.Transition.pResource;
        states = ((uint64_t)(uint32_t)b.Transition.StateBefore << 32) | (uint32_t)b.Transition.StateAfter;
        sub = b.Transition.Subresource;
    } else if (b.Type == D3D12_RESOURCE_BARRIER_TYPE_UAV) {
        res = (uint64_t)b.UAV.pResource;
        dres = b.UAV.pResource;
    } else {
        res = (uint64_t)b.Aliasing.pResourceBefore;
        dres = b.Aliasing.pResourceBefore;
        states = (uint64_t)b.Aliasing.pResourceAfter;
    }
    TraceAdd(list, set, kSlotResourceBarrier, action, res, states,
             ((uint64_t)b.Type << 56) | ((uint64_t)b.Flags << 48) | (sub & 0xFFFFFFFFull), caller, dres);
}

DWORD WINAPI TraceThread(LPVOID) {
    Sleep((DWORD)g_cfg.traceDelaySec * 1000);
    LOG("trace on (%d records)", g_traceCap);
    gpuopt_trace = 1;
    const DWORD t0 = GetTickCount();
    while (g_traceN < g_traceCap && GetTickCount() - t0 < 120000) Sleep(200);
    gpuopt_trace = 0;
    Sleep(500);  // let in-flight recorders finish their record
    const LONG n = g_traceN < g_traceCap ? g_traceN : g_traceCap;
    std::wstring path = g_iniPath;
    const size_t cut = path.find_last_of(L"\\/");
    path = (cut == std::wstring::npos ? std::wstring() : path.substr(0, cut + 1)) + L"Nioh3EngineFix.gpuopt-trace.csv";
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") || !f) {
        LOG("trace: cannot write the CSV");
        return 0;
    }
    LARGE_INTEGER fq;
    QueryPerformanceFrequency(&fq);
    const int64_t q0 = n ? g_trace[0].qpc : 0;
    fprintf(f, "seq,us,tid,list,set,slot,method,action,caller_rva,a1,a2,a3,caller2_rva,res_dim,res_flags\n");
    static const char* kAct[] = {"call", "deferred", "pass", "drop_dup_uav", "drop_undo", "emit"};
    for (LONG i = 0; i < n; ++i) {
        const TraceRec& r = g_trace[i];
        const char* m = r.slot < kSlots ? kSlotInfo[r.slot].name : (r.slot == 200 ? "EMIT" : "?");
        fprintf(f, "%ld,%.3f,%u,%p,%u,%u,%s,%s,0x%X,0x%llX,0x%llX,0x%llX,0x%X,%u,0x%X\n", i, (r.qpc - q0) * 1e6 / (double)fq.QuadPart,
                r.tid, r.list, r.set, r.slot, m, r.action < 6 ? kAct[r.action] : "?", r.callerRva,
                (unsigned long long)r.a1, (unsigned long long)r.a2, (unsigned long long)r.a3, r.caller2Rva, r.resDim, r.resFlags);
    }
    fclose(f);
    LOG("trace: %ld records written to Nioh3EngineFix.gpuopt-trace.csv (analyse: re\\scripts_d3d12\\gpuopt_trace.py)", n);
    return 0;
}

}  // namespace gpuopt
