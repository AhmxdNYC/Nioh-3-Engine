// crashlog.h (d87, user 22:22 "another crash"): the mod's own crash recorder. EngineFix's crash report only runs on v2.02 (it is off on this build), so the
// crashes of 12-16 left no address at all: sessions just end, mostly right after a forced move (TagOut / low-Ki punish). A vectored handler logs every
// distinct fault site (access violation, illegal instruction, stack overflow, heap corruption, fail-fast): module+offset, read/write + address, registers
// and the return-address candidates on the stack. The LAST CRASH line in the log before a session ends is the crash. Capped at 40 distinct sites.
static volatile LONG g_cl_n; static uint64_t g_cl_seen[64]; static uint64_t g_cl_asi, g_cl_asiEnd, g_cl_exe, g_cl_exeEnd; static PVOID g_cl_veh;
// last forced move (RxForce, reactions.h): printed with every CRASH? line so a crash after one can be traced to it
#define CL_HAS_LASTFORCE 1
static struct { DWORD t; void* chr; uint32_t id; unsigned from; const char* site; } g_cl_lf;
static const char* ClWhere(uint64_t a, char* buf, size_t n) {
    if (a >= g_cl_exe && a < g_cl_exeEnd) { snprintf(buf, n, "Nioh3.exe+0x%llX", (unsigned long long)(a - g_cl_exe)); return buf; }
    if (a >= g_cl_asi && a < g_cl_asiEnd) { snprintf(buf, n, "Nioh3Training.asi+0x%llX", (unsigned long long)(a - g_cl_asi)); return buf; }
    HMODULE m = 0; if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) && m) { char p[MAX_PATH]; if (GetModuleFileNameA(m, p, sizeof p)) { const char* s = strrchr(p, '\\'); snprintf(buf, n, "%s+0x%llX", s ? s + 1 : p, (unsigned long long)(a - (uint64_t)m)); return buf; } }
    snprintf(buf, n, "0x%llX", (unsigned long long)a); return buf;
}
static LONG WINAPI ClVeh(EXCEPTION_POINTERS* ep) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != 0xC0000005u && code != 0xC000001Du && code != 0xC00000FDu && code != 0xC0000374u && code != 0xC0000409u && code != 0xC0000096u && code != 0xC0000094u) return EXCEPTION_CONTINUE_SEARCH;
    const uint64_t ip = (uint64_t)ep->ExceptionRecord->ExceptionAddress;
    for (int i = 0; i < 64; ++i) if (g_cl_seen[i] == ip) return EXCEPTION_CONTINUE_SEARCH;
    const LONG k = InterlockedIncrement(&g_cl_n); if (k > 40) return EXCEPTION_CONTINUE_SEARCH;
    g_cl_seen[k & 63] = ip;
    char w[160]; ClWhere(ip, w, sizeof w);
    const CONTEXT* c = ep->ContextRecord; const EXCEPTION_RECORD* r = ep->ExceptionRecord;
    Log("CRASH? #%ld code 0x%08lX at %s (thread %lu) %s 0x%llX", (long)k, (unsigned long)code, w, (unsigned long)GetCurrentThreadId(), r->NumberParameters >= 2 ? (r->ExceptionInformation[0] == 0 ? "read of" : r->ExceptionInformation[0] == 1 ? "write to" : "exec of") : "info", r->NumberParameters >= 2 ? (unsigned long long)r->ExceptionInformation[1] : 0ull);
    Log("CRASH? regs rax %llX rbx %llX rcx %llX rdx %llX rsi %llX rdi %llX r8 %llX r9 %llX rsp %llX", (unsigned long long)c->Rax, (unsigned long long)c->Rbx, (unsigned long long)c->Rcx, (unsigned long long)c->Rdx, (unsigned long long)c->Rsi, (unsigned long long)c->Rdi, (unsigned long long)c->R8, (unsigned long long)c->R9, (unsigned long long)c->Rsp);
    char st[900]; int n = 0; st[0] = 0;
    __try { const uint64_t* sp = (const uint64_t*)c->Rsp; int found = 0; for (int q = 0; q < 160 && found < 14; ++q) { const uint64_t v = sp[q]; if ((v >= g_cl_exe && v < g_cl_exeEnd) || (v >= g_cl_asi && v < g_cl_asiEnd)) { char t[80]; ClWhere(v, t, sizeof t); n += snprintf(st + n, sizeof st - n, " %s", t); ++found; } } } __except (EXCEPTION_EXECUTE_HANDLER) {}
    Log("CRASH? stack candidates:%s", st);
    if (g_cl_lf.t) Log("CRASH? last forced move %lu ms earlier: 0x%X into %p out of motion %u (%s)", (unsigned long)(GetTickCount() - g_cl_lf.t), g_cl_lf.id, g_cl_lf.chr, g_cl_lf.from, g_cl_lf.site);
    Sleep(120);   // let the log writer thread flush before the process goes down
    return EXCEPTION_CONTINUE_SEARCH;
}
static void ClInstall(void) {
    HMODULE exe = GetModuleHandleA(0); g_cl_exe = (uint64_t)exe; const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)((const uint8_t*)exe + ((const IMAGE_DOS_HEADER*)exe)->e_lfanew); g_cl_exeEnd = g_cl_exe + nt->OptionalHeader.SizeOfImage;
    HMODULE me = 0; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&ClInstall, &me);
    if (me) { g_cl_asi = (uint64_t)me; const IMAGE_NT_HEADERS64* n2 = (const IMAGE_NT_HEADERS64*)((const uint8_t*)me + ((const IMAGE_DOS_HEADER*)me)->e_lfanew); g_cl_asiEnd = g_cl_asi + n2->OptionalHeader.SizeOfImage; }
    g_cl_veh = AddVectoredExceptionHandler(0, ClVeh);
    Log("CRASHLOG installed: faults are logged as 'CRASH?' lines (exe %p, asi %p)", (void*)g_cl_exe, (void*)g_cl_asi);
}
