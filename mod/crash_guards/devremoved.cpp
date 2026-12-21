// devremoved.cpp - see devremoved.h.
#include "devremoved.h"

#include <windows.h>
#include <d3d12.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace devremoved {
namespace {
ID3D12Device* volatile g_dev = nullptr;
volatile LONG g_dredOn = 0;  // DRED mode actually set (0 off, 1 page fault, 2 + breadcrumbs)
}  // namespace

void NoteDevice(ID3D12Device* dev) { g_dev = dev; }
void Forget(ID3D12Device* dev) { if (g_dev == dev) g_dev = nullptr; }

void Start(const wchar_t* iniPath, bool wine) {
    if (!wine)
        if (HMODULE nt = GetModuleHandleW(L"ntdll.dll")) wine = GetProcAddress(nt, "wine_get_version") != nullptr;
    // #192866: 1 (default) = page-fault data only (cheap), 2 = + auto-breadcrumbs (GPU time on every command list), 0 = off
    const int mode = iniPath ? (int)GetPrivateProfileIntW(L"Debug", L"Dred", kDredDefault, iniPath) : 0;
    if (wine || mode <= 0) return;
    HMODULE d3d = LoadLibraryW(L"d3d12.dll");
    if (!d3d) return;
    using GetDbg = HRESULT(WINAPI*)(REFIID, void**);
    auto get = reinterpret_cast<GetDbg>(GetProcAddress(d3d, "D3D12GetDebugInterface"));
    if (!get) return;
    ID3D12DeviceRemovedExtendedDataSettings* s = nullptr;
    if (SUCCEEDED(get(IID_PPV_ARGS(&s))) && s) {
        if (mode >= 2) s->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
        s->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
        InterlockedExchange(&g_dredOn, mode >= 2 ? 2 : 1);
        s->Release();
    }
}

int Mode() { return (int)g_dredOn; }

const char* ModeName(int mode) {
    switch (mode) {
        case 0: return "off";
        case 1: return "page-fault data";
        default: return "page-fault data + auto-breadcrumbs";
    }
}

const char* ReasonName(long hr) {
    switch ((unsigned long)hr) {
        case 0x00000000: return "S_OK (device not removed)";
        case 0x887A0005: return "DXGI_ERROR_DEVICE_REMOVED";
        case 0x887A0006: return "DXGI_ERROR_DEVICE_HUNG (GPU timeout / TDR)";
        case 0x887A0007: return "DXGI_ERROR_DEVICE_RESET";
        case 0x887A0020: return "DXGI_ERROR_DRIVER_INTERNAL_ERROR";
        case 0x887A0001: return "DXGI_ERROR_INVALID_CALL";
        case 0x887A002B: return "DXGI_ERROR_ACCESS_DENIED (runtime removal: the GPU used memory it must not; no TDR)";
        case 0x887A0022: return "DXGI_ERROR_NOT_CURRENTLY_AVAILABLE";
        case 0x8007000E: return "E_OUTOFMEMORY";
        default: return "?";
    }
}

// D3D12_AUTO_BREADCRUMB_OP names (d3d12.h order); the number is always printed too.
const char* OpName(int op) {
    static const char* const k[] = {
        "SetMarker", "BeginEvent", "EndEvent", "DrawInstanced", "DrawIndexedInstanced", "ExecuteIndirect", "Dispatch",
        "CopyBufferRegion", "CopyTextureRegion", "CopyResource", "CopyTiles", "ResolveSubresource", "ClearRenderTargetView",
        "ClearUnorderedAccessView", "ClearDepthStencilView", "ResourceBarrier", "ExecuteBundle", "Present", "ResolveQueryData",
        "BeginSubmission", "EndSubmission", "DecodeFrame", "ProcessFrames", "AtomicCopyBufferUint", "AtomicCopyBufferUint64",
        "ResolveSubresourceRegion", "WriteBufferImmediate", "DecodeFrame1", "SetProtectedResourceSession", "DecodeFrame2",
        "ProcessFrames1", "BuildRaytracingAccelerationStructure", "EmitRaytracingAccelerationStructurePostbuildInfo",
        "CopyRaytracingAccelerationStructure", "DispatchRays", "InitializeMetaCommand", "ExecuteMetaCommand", "EstimateMotion",
        "ResolveMotionVectorHeap", "SetPipelineState1", "InitializeExtensionCommand", "ExecuteExtensionCommand", "DispatchMesh",
        "EncodeFrame", "ResolveEncoderOutputMetadata", "Barrier", "BeginCommandList", "DispatchGraph", "SetProgram"};
    return op >= 0 && op < (int)(sizeof k / sizeof k[0]) ? k[op] : "?";
}

namespace {
void Cat(char* out, size_t cap, const char* fmt, ...) {
    char b[320];
    va_list a;
    va_start(a, fmt);
    _vsnprintf_s(b, sizeof b, _TRUNCATE, fmt, a);
    va_end(a);
    strncat_s(out, cap, b, _TRUNCATE);
}

void Allocs(const D3D12_DRED_ALLOCATION_NODE* n, const char* what, char* out, size_t cap) {
    int i = 0;
    for (; n && i < 64; n = n->pNext, ++i)
        if (i < 4) Cat(out, cap, ";   %s: type %d '%ls'\n", what, (int)n->AllocationType, n->ObjectNameW ? n->ObjectNameW : L"");
    if (i > 4) Cat(out, cap, ";   (+%d more %s)\n", i - 4, what);
}
}  // namespace

static void Dred(ID3D12Device* dev, char* out, size_t cap) {
    const int mode = (int)g_dredOn;
    Cat(out, cap, "; DRED mode %d ([Debug] Dred): %s\n", mode, ModeName(mode));
    ID3D12DeviceRemovedExtendedData* d = nullptr;
    if (FAILED(dev->QueryInterface(IID_PPV_ARGS(&d))) || !d) { strncat_s(out, cap, "; DRED data not available\n", _TRUNCATE); return; }
    D3D12_DRED_PAGE_FAULT_OUTPUT po{};
    const HRESULT phr = d->GetPageFaultAllocationOutput(&po);
    if (FAILED(phr)) {
        // DRED was requested, but the game's device existed before Start ran, so DRED is not active on it.
        Cat(out, cap, "; DRED requested but not active on this device (page fault %08lX)\n", (unsigned long)phr);
    } else if (!po.PageFaultVA) {
        strncat_s(out, cap, "; DRED page fault: none recorded (removal was not a GPU page fault)\n", _TRUNCATE);
    } else {
        Cat(out, cap, "; DRED page fault at GPU VA 0x%llX\n", (unsigned long long)po.PageFaultVA);
        Allocs(po.pHeadExistingAllocationNode, "live allocation at that VA", out, cap);
        Allocs(po.pHeadRecentFreedAllocationNode, "recently freed allocation at that VA", out, cap);
    }
    if (mode < 2) {
        strncat_s(out, cap, "; DRED breadcrumbs off (set [Debug] Dred = 2 to record which GPU work did not finish)\n", _TRUNCATE);
        d->Release();
        return;
    }
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT bo{};
    const HRESULT bhr = d->GetAutoBreadcrumbsOutput(&bo);
    if (FAILED(bhr)) {
        Cat(out, cap, "; DRED breadcrumbs requested but not active on this device (%08lX)\n", (unsigned long)bhr);
    } else {
        int total = 0, incomplete = 0;
        for (const D3D12_AUTO_BREADCRUMB_NODE* n = bo.pHeadAutoBreadcrumbNode; n && total < 4096; n = n->pNext, ++total) {
            const UINT last = n->pLastBreadcrumbValue ? *n->pLastBreadcrumbValue : 0;
            if (last >= n->BreadcrumbCount) continue;
            if (++incomplete > 4) continue;  // detail for the first 4 unfinished lists only (fixed-size report section)
            Cat(out, cap, ";   list '%ls' on queue '%ls': %u of %u ops done", n->pCommandListDebugNameW ? n->pCommandListDebugNameW : L"",
                n->pCommandQueueDebugNameW ? n->pCommandQueueDebugNameW : L"", last, n->BreadcrumbCount);
            if (n->pCommandHistory && last < n->BreadcrumbCount) {
                const int op = (int)n->pCommandHistory[last];
                Cat(out, cap, ", next op %d %s", op, OpName(op));
                if (last) Cat(out, cap, " (after %s)", OpName((int)n->pCommandHistory[last - 1]));
            }
            strncat_s(out, cap, "\n", _TRUNCATE);
        }
        Cat(out, cap, "; DRED breadcrumbs: %d command list(s), %d not completed by the GPU\n", total, incomplete);
    }
    d->Release();
}

void DescribeDevice(void* devp, char* out, size_t cap) {
    ID3D12Device* dev = static_cast<ID3D12Device*>(devp);
    if (!out || !cap) return;
    out[0] = 0;
    if (!dev) { snprintf(out, cap, "no game device captured (overlay not up yet or off)\n"); return; }
    __try {
        const HRESULT hr = dev->GetDeviceRemovedReason();
        snprintf(out, cap, "GetDeviceRemovedReason = %08lX %s\n", (unsigned long)hr, ReasonName(hr));
        if (g_dredOn && hr != S_OK) Dred(dev, out, cap);
        else if (hr != S_OK) strncat_s(out, cap, "; DRED off on this device ([Debug] Dred = 0, or Wine/Proton)\n", _TRUNCATE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        snprintf(out, cap, "GetDeviceRemovedReason faulted (%08lX): device already destroyed\n", GetExceptionCode());
    }
}

void Describe(char* out, size_t cap) { DescribeDevice(const_cast<ID3D12Device*>(g_dev), out, cap); }

}  // namespace devremoved
