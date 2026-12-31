// Stub modules for loader_smoke "faults"; the DLL's own file name says what it does. Reports.dll stands in for the Reports tool and
// logs what the loader tells it. DllFault / DllProbe / DllRefuse fault in DllMain (Probe and Refuse under their own __try);
// InitFault / InitOver fault in Nioh3Mod_Init (a bad pointer, a stack overflow). InitRefuse says it cannot work.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include "../src/core_api.h"
#include "../../shared/abi/reports_abi.h"

static HMODULE g_self;
static const Nioh3CoreApi* g_api;
static bool Is(const char* what) {
    char me[MAX_PATH] = "";
    GetModuleFileNameA(g_self, me, MAX_PATH);
    const char* base = strrchr(me, '\\');
    return base && !_stricmp(base + 1, what);
}
static int32_t LoadFault(const N3ReportFault* f) {
    const auto* r = (const EXCEPTION_RECORD*)f->record;
    const auto* c = (const CONTEXT*)f->context;
    g_api->log("StubReports", N3_LOG_INFO, "fault %s phase %d code %08X place %s", f->module, (int)f->phase, (unsigned)f->code,
               !r ? "unknown" : r->ExceptionCode == f->code && c && c->Rip == (DWORD64)r->ExceptionAddress ? "known" : "WRONG");
    if (strstr(f->module, "InitFault")) *(volatile int*)nullptr = 1;  // a broken Reports must not take the loader down
    return 1;
}
static const N3ReportsApi* Table() {
    static N3ReportsApi t = {N3_SVC_HDR(N3ReportsApi, N3_REPORTS_VERSION)};
    t.load_fault = LoadFault;
    return &t;
}
#pragma warning(push)
#pragma warning(disable : 4717)  // endless recursion on purpose
static __declspec(noinline) int Deep(volatile char* p) { volatile char b[4096]; b[0] = p ? p[0] : 0; return Deep(b) + b[0]; }
#pragma warning(pop)

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    g_api = api;
    if (Is("Reports.dll")) return api->svc_publish(N3_REPORTS_SVC, N3_REPORTS_VERSION, Table(), sizeof(N3ReportsApi), "Reports");
    if (Is("InitFault.dll")) *(volatile int*)nullptr = 1;
    if (Is("InitOver.dll")) return Deep(nullptr);
    if (Is("InitRefuse.dll")) return 0;  // N3_CANNOT_WORK
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    g_self = h;
    if (Is("DllFault.dll")) *(volatile int*)nullptr = 1;
    if (Is("DllProbe.dll") || Is("DllRefuse.dll"))
        __try { *(volatile int*)nullptr = 1; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return !Is("DllRefuse.dll");
}
