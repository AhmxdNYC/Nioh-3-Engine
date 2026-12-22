// present_core.h - the Present tool's client records (part of present.c): add, publish, fault guard, slow calls.
#pragma once

static const Nioh3CoreApi* g_core;
static SRWLOCK g_lock = SRWLOCK_INIT;  // adding only; never held while a client runs
static volatile LONG g_faults, g_slow;
static int64_t g_freq = 1, g_qpc0;
static uint64_t g_tsc0;

static void Log(int lvl, const char* fmt, const char* a, const char* b) {
    if (g_core && g_core->log) g_core->log("Present", lvl, fmt, a ? a : "?", b ? b : "");
}
#define SLOG(...) do { if (g_core && g_core->log) g_core->log("Present", N3_LOG_INFO, __VA_ARGS__); } while (0)
static int64_t Qpc(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
// "dxgi.dll+1A2B0": the module an address is in, for the log
#define WHERE(p) Where((const void*)(p), (char[100]){0}, 100)
static const char* Where(const void* p, char* b, size_t n) {
    char path[MAX_PATH] = "?";
    const char* name;
    HMODULE m = NULL;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)p, &m))
        GetModuleFileNameA(m, path, MAX_PATH);
    name = strrchr(path, '\\');
    snprintf(b, n, "%.70s+%llX", name ? name + 1 : path, (unsigned long long)((uintptr_t)p - (uintptr_t)m));
    return b;
}
static void LogAdded(int32_t h, const char* what, const char* owner) {
    if (h) Log(N3_LOG_INFO, "PRESENT: %s of %s added", what, owner);
    else Log(N3_LOG_WARN, "PRESENT: %s of %s refused (table full)", what, owner);
}

typedef struct PrClient {
    volatile LONG off;
    volatile long* gate;
    void* ctx;
    N3PrOffFn on_off;
    uint32_t flags;  // N3PR_CF_*
    volatile LONG slow;
    const char* what;
    char owner[24];
} PrClient;
static void ClientInit(PrClient* c, const char* what, const char* owner, N3PrOffFn off, void* ctx, volatile long* gate, uint32_t flags) {
    c->gate = gate;
    c->ctx = ctx;
    c->on_off = off;
    c->flags = flags;
    c->what = what;
    snprintf(c->owner, sizeof c->owner, "%s", owner ? owner : "?");
}
static __forceinline int ClientOn(const PrClient* c) { return !c->off && (!c->gate || *c->gate); }
static int ClientWantsHook(const PrClient* c) { return (c->flags & N3PR_CF_HOOK) && ClientOn(c); }

// The run order in use. Each add writes the next list and publishes it; a reader keeps the one it started with.
typedef struct { const PrRun* volatile now; PrRun list[PR_SLOTS + 1]; } PrRuns;
static void Publish(PrRuns* r, const PrTable* t) {
    PrRun* n = &r->list[t->n];
    n->n = PrRunOrder(t, n->h);
    InterlockedExchangePointer((PVOID volatile*)&r->now, n);
}

// ---- faults ----
typedef struct { DWORD code; const void* at; int32_t kind; uintptr_t addr; } PrFault;  // kind: 0 read, 1 write, 8 execute, -1 other
static int Guard(EXCEPTION_POINTERS* ep, PrFault* f) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW || code == EXCEPTION_BREAKPOINT || code == EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    f->code = code ? code : 1;
    f->at = ep->ExceptionRecord->ExceptionAddress;
    f->kind = -1;
    if (code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2) {
        f->kind = (int32_t)ep->ExceptionRecord->ExceptionInformation[0];
        f->addr = ep->ExceptionRecord->ExceptionInformation[1];
    }
    return EXCEPTION_EXECUTE_HANDLER;
}
static void FaultText(const PrFault* f, char* b, size_t n) {
    char what[40] = "";
    if (f->kind >= 0) snprintf(what, sizeof what, ", %s %llX", f->kind == 0 ? "read" : f->kind == 1 ? "write" : "execute", (unsigned long long)f->addr);
    snprintf(b, n, "faulted (%08lX at %s%s)", (unsigned long)f->code, WHERE(f->at), what);
}
// The client is off for the session: one log line with the place, then its off callback.
static void ClientFault(PrClient* c, const PrFault* f) {
    char where[200], txt[260];
    PrFault again = {0};
    if (InterlockedExchange(&c->off, 1)) return;  // another thread was first
    InterlockedIncrement(&g_faults);
    FaultText(f, where, sizeof where);
    snprintf(txt, sizeof txt, "%s %s: off for this session", c->what, where);
    Log(N3_LOG_ERROR, "PRESENT: %s's %s", c->owner, txt);
    if (!c->on_off) return;
    __try { c->on_off(c->ctx, N3PR_OFF_FAULT); }
    __except (Guard(GetExceptionInformation(), &again)) { }
}

// ---- slow calls: named and counted, the client stays on ----
static void ClockInit(void) {
    LARGE_INTEGER t;
    QueryPerformanceFrequency(&t);
    g_freq = t.QuadPart;
    QueryPerformanceCounter(&t);
    g_qpc0 = t.QuadPart;
    g_tsc0 = __rdtsc();
}
static void ClientSlow(PrClient* c, uint64_t cycles, double limit_ms) {
    LARGE_INTEGER t;
    double ms;
    char txt[64];
    QueryPerformanceCounter(&t);
    if (t.QuadPart <= g_qpc0) return;
    ms = (double)cycles * ((double)(t.QuadPart - g_qpc0) * 1000.0 / (double)g_freq) / (double)(__rdtsc() - g_tsc0);
    if (ms < limit_ms) return;
    InterlockedIncrement(&g_slow);
    if (!PrLogNth((uint32_t)InterlockedIncrement(&c->slow))) return;
    snprintf(txt, sizeof txt, "%s took %.1f ms (%ld such calls)", c->what, ms, (long)c->slow);
    Log(N3_LOG_WARN, "PRESENT: %s's %s", c->owner, txt);
}
// cycles below 2 million are under 1 ms on any PC that runs the game: one compare in the normal case.
// Signed: rdtsc is not ordered with the code around it, so a difference near zero can come out negative.
#define SLOW_CHECK(c, cycles, limit_ms) do { if ((int64_t)(cycles) > 2000000) ClientSlow(c, cycles, limit_ms); } while (0)
