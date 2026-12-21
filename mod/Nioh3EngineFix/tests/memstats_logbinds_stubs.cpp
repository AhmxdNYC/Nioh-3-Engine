// link stubs for the memstats driver; MarkerName / DescribeSet are deterministic fakes (LogBinds prints them)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <cstdint>
#include "../../perf/upmirror.h"
#include "../../perf/scenemirror.h"
#include "../../perf/gpuprof.h"
#include "../../perf/psoswap.h"
namespace gp { const char* MarkerName(uint16_t id) { static char b[8][32]; static int k; char* s = b[k++ & 7]; snprintf(s, 32, "mk%u", id); return s; } }
namespace psoswap { int DescribeSet(uint32_t id, char* buf, size_t n) { if (id % 5 == 0) return 0; return snprintf(buf, n, "vs=%08x ps=%08x", id * 7, id * 13); } }
namespace upmirror {
bool Start(const StartInfo&) { return false; }
bool Wanted() { return false; }
void OnHeap(ID3D12Device*, ID3D12Heap*, const D3D12_HEAP_DESC&) {}
void OnHeapType(int) {}
bool RedirectCbv(ID3D12Device*, const D3D12_CONSTANT_BUFFER_VIEW_DESC*, D3D12_CONSTANT_BUFFER_VIEW_DESC*, void*) { return false; }
void SetAuto(double, bool, bool) {}
void LogLine() {}
}
namespace scenemirror {
void Configure(const wchar_t*, void (*)(const char*, ...)) {}
bool Wanted() { return false; }
void OnSrv(ID3D12Device*, ID3D12Resource*, const D3D12_SHADER_RESOURCE_VIEW_DESC*, D3D12_CPU_DESCRIPTOR_HANDLE, ID3D12Resource**) {}
void SetSrvOriginal(SrvFn) {}
void SetSysVaTest(bool (*)(uint64_t)) {}
}
