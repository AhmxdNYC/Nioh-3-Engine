// reports_seh_test.cpp - the filter rules on real Windows behaviour: a fake game that replaces the unhandled-exception filter and calls
// the one it replaced.   reports_seh_test.exe crash <out>: dies in a second thread; what each filter did goes to <out>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "../src/filter_chain_calc.h"


using Filter = LPTOP_LEVEL_EXCEPTION_FILTER;
static filter_chain::Chain<Filter> g_chain;
static Filter g_gamePrev;
static HANDLE g_out;
static void Say(const char* s) { DWORD w; WriteFile(g_out, s, (DWORD)strlen(s), &w, nullptr); }
static LONG WINAPI Ours(EXCEPTION_POINTERS* ep) {
    return g_chain.Run(GetCurrentThreadId(), [] { Say("report "); }, [&](Filter f) { return f(ep); });
}
static LONG WINAPI Before(EXCEPTION_POINTERS*) { Say("before "); return EXCEPTION_EXECUTE_HANDLER; }
static LONG WINAPI Game(EXCEPTION_POINTERS* ep) { Say("game "); return g_gamePrev ? g_gamePrev(ep) : EXCEPTION_CONTINUE_SEARCH; }
static DWORD WINAPI Die(LPVOID) { *(volatile int*)nullptr = 1; return 0; }

int main(int argc, char** argv) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    if (argc == 3 && !strcmp(argv[1], "crash")) {
        g_out = CreateFileA(argv[2], GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        SetUnhandledExceptionFilter(Before);
        g_chain.Arm(Ours, SetUnhandledExceptionFilter);  // Reports loads
        g_gamePrev = SetUnhandledExceptionFilter(Game);  // the game starts
        g_chain.Arm(Ours, SetUnhandledExceptionFilter);  // Reports arms again
        WaitForSingleObject(CreateThread(nullptr, 0, Die, nullptr, 0, nullptr), 5000);
        return 0;  // not reached
    }
    return 2;
}
