// Trampolines from the moved profilers back into EngineFix (TASK #196197).
// The real functions stay in the ASI. These exist so the DLL can link.
#include "dg_state.h"
#include "../overlay/bkstats.h"
#include "../overlay/vfxstats.h"
#include "../loading/loadstats.h"
#include "../Nioh3EngineFix/src/menu.h"
#include "../perf/psojournal.h"
#include "../perf/pso_client.h"
#include "../perf/mlprobe.h"
#include "../perf/mpccheck.h"
#include "../Nioh3EngineFix/src/ktgl_tokens.h"
#include <d3d12.h>
#include "../perf/scenemirror.h"
#include "../perf/upmirror.h"

namespace bkstats {
bool CumWaitsMs(double out[4]) {
    return g_diagHost.bkCumWaitsMs ? g_diagHost.bkCumWaitsMs(out) : false;
}
bool LastFrameWaitsMs(double out[6]) {
    return g_diagHost.bkLastFrameWaitsMs ? g_diagHost.bkLastFrameWaitsMs(out) : false;
}
}  // namespace bkstats

namespace loadstats {
bool LoaderQueues(int act[2], int pend[2]) {
    return g_diagHost.ldLoaderQueues ? g_diagHost.ldLoaderQueues(act, pend) : false;
}
int InflatesNow() { return g_diagHost.ldInflatesNow ? g_diagHost.ldInflatesNow() : -1; }
}  // namespace loadstats

namespace menu {
bool IsOpen() { return g_diagHost.menuIsOpen ? g_diagHost.menuIsOpen() : false; }
int GamePauseReason() { return g_diagHost.menuGamePauseReason ? g_diagHost.menuGamePauseReason() : 0; }
}  // namespace menu

namespace pj {
void GetStats(Stats& out) {
    if (g_diagHost.pjGetStats) g_diagHost.pjGetStats(&out);
    else out = Stats{};
}
}  // namespace pj

namespace psotool {  // EngineFix asks the Pso tool (perf/pso_client.cpp) and hands the answers over
bool Tracking() { return g_diagHost.psTracking ? g_diagHost.psTracking() : false; }
uint32_t PsoSetId(const void* pso) { return g_diagHost.psPsoSetId ? g_diagHost.psPsoSetId(pso) : 0; }
int DescribeSet(uint32_t id, char* buf, size_t n) {
    return g_diagHost.psDescribeSet ? g_diagHost.psDescribeSet(id, buf, n) : 0;
}
}  // namespace psotool

namespace scenemirror {
void Configure(const wchar_t* iniPath, void (*log)(const char*, ...)) {
    if (g_diagHost.smConfigure) g_diagHost.smConfigure(iniPath, log);
}
bool Wanted() { return g_diagHost.smWanted ? g_diagHost.smWanted() : false; }
void OnSrv(ID3D12Device* dev, ID3D12Resource* res, const D3D12_SHADER_RESOURCE_VIEW_DESC* desc,
           D3D12_CPU_DESCRIPTOR_HANDLE h, ID3D12Resource** use) {
    if (g_diagHost.smOnSrv) g_diagHost.smOnSrv(dev, res, desc, (uint64_t)h.ptr, (void**)use);
}
void SetSrvOriginal(SrvFn fn) {
    if (g_diagHost.smSetSrvOriginal) g_diagHost.smSetSrvOriginal((void*)fn);
}
void SetSysVaTest(bool (*fn)(uint64_t va)) {
    if (g_diagHost.smSetSysVaTest) g_diagHost.smSetSysVaTest(fn);
}
}  // namespace scenemirror

namespace upmirror {
bool Start(const StartInfo& info) { return g_diagHost.umStart ? g_diagHost.umStart(&info) : false; }
bool Wanted() { return g_diagHost.umWanted ? g_diagHost.umWanted() : false; }
void OnHeap(ID3D12Device* dev, ID3D12Heap* heap, const D3D12_HEAP_DESC& desc) {
    if (g_diagHost.umOnHeap) g_diagHost.umOnHeap(dev, heap, &desc);
}
void OnHeapType(int type) {
    if (g_diagHost.umOnHeapType) g_diagHost.umOnHeapType(type);
}
bool RedirectCbv(ID3D12Device* dev, const D3D12_CONSTANT_BUFFER_VIEW_DESC* in, D3D12_CONSTANT_BUFFER_VIEW_DESC* out,
                 void* retAddr) {
    return g_diagHost.umRedirectCbv ? g_diagHost.umRedirectCbv(dev, in, out, retAddr) : false;
}
void SetAuto(double nonLocalUsedMB, bool uma, bool gpuUploadHeap) {
    if (g_diagHost.umSetAuto) g_diagHost.umSetAuto(nonLocalUsedMB, uma ? 1 : 0, gpuUploadHeap ? 1 : 0);
}
void LogLine() {
    if (g_diagHost.umLogLine) g_diagHost.umLogLine();
}
}  // namespace upmirror

namespace mlprobe {
bool Active() { return g_diagHost.mlActive ? g_diagHost.mlActive() : false; }
uint32_t CallerOf(Fn fn, int k, const void* res, bool* exact) {
    return g_diagHost.mlCallerOf ? g_diagHost.mlCallerOf((unsigned)fn, k, res, exact) : 0;
}
void OnFrame() {
    if (g_diagHost.mlOnFrame) g_diagHost.mlOnFrame();
}
}  // namespace mlprobe

namespace mpcck {
bool Start(const StartInfo& info) { return g_diagHost.mcStart ? g_diagHost.mcStart(&info) : false; }
bool Wanted() { return g_diagHost.mcWanted ? g_diagHost.mcWanted() : false; }
void OnRegion(void* list, int set, bool begin) {
    if (g_diagHost.mcOnRegion) g_diagHost.mcOnRegion(list, set, begin ? 1 : 0);
}
void OnDispatch(void* list, int set, uint32_t key, uint32_t x, uint32_t y, uint32_t z, bool indirect) {
    if (g_diagHost.mcOnDispatch) g_diagHost.mcOnDispatch(list, set, key, x, y, z, indirect ? 1 : 0);
}
void OnBarrier(void* list, int set, unsigned n, const D3D12_RESOURCE_BARRIER* b) {
    if (g_diagHost.mcOnBarrier) g_diagHost.mcOnBarrier(list, set, n, b);
}
void OnClose(void* list, int set) {
    if (g_diagHost.mcOnClose) g_diagHost.mcOnClose(list, set);
}
void OnFrame() {
    if (g_diagHost.mcOnFrame) g_diagHost.mcOnFrame();
}
void LogLine() {
    if (g_diagHost.mcLogLine) g_diagHost.mcLogLine();
}
}  // namespace mpcck

namespace ktgl {
bool StartWrapper(Wrapper w) {
    return g_diagHost.ktglStartWrapper ? g_diagHost.ktglStartWrapper((int)w) : false;
}
}  // namespace ktgl

namespace vfxstats {
bool ReadSample(Sample& out, bool resetPeaks) {
    return g_diagHost.vfxReadSample ? g_diagHost.vfxReadSample(&out, resetPeaks ? 1 : 0) : false;
}
uint64_t EmitCalls() {
    return g_diagHost.epPamAllCalls ? *g_diagHost.epPamAllCalls : 0;
}
}  // namespace vfxstats
