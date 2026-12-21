// seh_inline_test.cpp - guards build.bat's C++ flags (tools plan S25). The form code's SEH reads (sc_addon.h Rd, FindRun, the
// __try blocks moved from Boss Rematch, an MSVC build) must catch a fault when built by zig's clang for x86_64-windows-gnu.
// At -O1 / -O2 an __except block reads locals from registers the fault clobbered and an inlined __try resumes at the wrong place,
// so build.bat compiles those TUs at -O0 -fno-exceptions; this test is built with the same flags (%SCX%) and must pass.
#include <windows.h>
#include <cstdint>
#include <cstdio>

template <class T> inline bool Rd(uint64_t a, T& v) {
    if (a < 0x10000) return false;
    __try { v = *(const volatile T*)a; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
int Probe(uint64_t bad, uint64_t good) {
    uint64_t v = 0; int x = 0;
    const bool r = Rd<uint64_t>(bad, v);
    const bool r2 = Rd<int>(good, x);
    return (r ? 1 : 0) | (r2 ? 2 : 0) | (x == 5 ? 4 : 0);
}
int Sum(const uint8_t* p, size_t n, bool* fault) {
    int s = 0;
    __try {
        for (size_t i = 0; i < n; ++i) s += p[i];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *fault = true;
        return -7;
    }
    return s;
}
int main(int argc, char**) {
    int x = 5;
    const int k = Probe(0x123456789000ull + (uint64_t)argc, (uint64_t)&x);
    uint8_t* page = (uint8_t*)VirtualAlloc(nullptr, 8192, MEM_RESERVE, PAGE_NOACCESS);
    if (!page || !VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE)) { std::printf("FAIL no page\n"); return 1; }
    for (int i = 0; i < 4096; ++i) page[i] = 1;
    bool f1 = false, f2 = false;
    const int a = Sum(page, 4096, &f1), b = Sum(page + 4000, 200, &f2);
    const bool ok = k == 6 && a == 4096 && !f1 && b == -7 && f2;
    std::printf("%s seh_inline_test (k=%d a=%d f1=%d b=%d f2=%d)\n", ok ? "ok" : "FAIL", k, a, f1, b, f2);
    return ok ? 0 : 1;
}
