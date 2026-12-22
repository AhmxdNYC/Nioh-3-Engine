// fcap.h WriterThread differential driver (M6 P5b, #160123): gA = base fcap.h copied to fcap_base.h, gB = new copied to fcap_new.h (+ cmdlist_slots.h) in a scratch dir;
// zig c++ -target x86_64-windows-gnu -std=c++17 -fms-extensions, run under wine. 60 cases: CSV bytes, log lines, s_writing/s_tag/s_ev/s_lastFile after.
#include <windows.h>
#include <d3d12.h>
#include <intrin.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <string>
#include <vector>
#include "cmdlist_slots.h"
namespace slot = cmdlist::slot;
namespace psotool {
uint32_t PsoSetId(const void* p) { return (uint32_t)(uintptr_t)p; }
void DescribeSet(uint32_t id, char* o, size_t n) { snprintf(o, n, "set%u vs%x ps%x", id, id * 7, id * 13); }
}
static FILE* g_out;
static void LogF(const char* fmt, ...) { va_list a; va_start(a, fmt); vfprintf(g_out, fmt, a); va_end(a); fputc('\n', g_out); }
#define GLOG(fmt, ...) do { if (g_log) g_log("GP: " fmt, __VA_ARGS__); } while (0)
namespace gA { void (*g_log)(const char*, ...) = LogF; uint8_t* g_base = nullptr; volatile LONG g_fcCap = 0, g_fcEcl = 0;
#include "fcap_base.h"
}
namespace gB { void (*g_log)(const char*, ...) = LogF; uint8_t* g_base = nullptr; volatile LONG g_fcCap = 0, g_fcEcl = 0;
#include "fcap_new.h"
}
static uint64_t rs = 0x1234567;
static uint64_t R() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
template <class NS_Ev> void Fill(NS_Ev* ev, int n, uint64_t seed) {
    rs = seed;
    for (int i = 0; i < n; ++i) {
        NS_Ev& e = ev[i];
        memset(&e, 0, sizeof e);
        e.qpc = 1000000 + i * 37 + (R() % 50);
        e.list = R();
        for (auto& a : e.a) a = (R() & 1) ? R() : 0;
        e.ra = (uint32_t)R(); e.tid = (uint32_t)R() % 9000;
        e.kind = (uint8_t)(R() % 10);   // 8,9 = out of range -> "?"
        if (R() % 3 == 0) e.kind = 0;
        e.slot = (uint16_t)(R() % 100); // includes >= kNamedSlots
        static const uint16_t hot[] = {25, 10, 56, 57, 46, 48, 50, 21, 47, 35, 36, 12, 13, 14, 59, 76};
        if (R() & 1) e.slot = hot[R() % 16];
        e.set = (uint8_t)R();
        e.x = (R() & 3) ? (uint32_t)R() : 0;
        int pm = R() % 4;
        for (auto& p : e.p) p = pm == 0 ? 0 : R();
        if (pm == 1) { e.p[0] = e.p[1] = e.p[2] = e.p[3] = 0; }
        if (e.slot == 56 || e.slot == 57) { const char* t = "Marker,Pass_Shadow-0123456789abcdefghijklmnopqrstuvwxyz"; memcpy(e.p, t, 47); ((char*)e.p)[R() % 48] = 0; }
        if (e.slot == 48 || e.slot == 50 || e.slot == 21 || e.slot == 47) { float* f = (float*)e.p; for (int k = 0; k < 12; ++k) f[k] = (float)((int)(R() % 20000) - 10000) / 7.0f; float d = (float)(R() % 1000) / 999.0f; memcpy(&e.x, &d, 4); }
    }
}
template <class F> std::string Slurp(const wchar_t* p) { std::string s; FILE* f = _wfopen(p, L"rb"); if (!f) return "<nofile>"; char b[65536]; size_t k; while ((k = fread(b, 1, sizeof b, f))) s.append(b, k); fclose(f); return s; }
int main() {
    int bad = 0, cases = 0;
    wchar_t cwd[MAX_PATH]; GetCurrentDirectoryW(MAX_PATH, cwd);
    std::wstring dir = std::wstring(cwd) + L"\\";
    const int ns[] = {0, 1, 7, 500, 20000};
    for (int ci = 0; ci < 60; ++ci) {
        const int n = ns[ci % 5];
        const int maxEv = (ci % 7 == 3) ? (n ? n / 2 + 1 : 10) : 400000;
        const bool tag = ci % 3 == 1, badDir = ci % 11 == 10;
        const int idx = 1 + ci % 12;
        std::string out[2], csv[2];
        for (int arm = 0; arm < 2; ++arm) {
            char lf[64]; sprintf(lf, "log%d.txt", arm); g_out = fopen(lf, "wb");
            std::wstring d = badDir ? dir + L"nope\\" : dir + (arm ? L"B_" : L"A_");
            wchar_t path[MAX_PATH]; swprintf_s(path, L"%sNioh3EngineFix_fcap_%d%hs.csv", d.c_str(), idx, tag ? "_tour-x_1" : "");
            DeleteFileW(path);
#define RUN(NS) { using namespace NS::fc; c.maxEvents = maxEv; c.frames = 1 + ci % 8; s_dir = d; s_lo = 0x140000000ull; s_capQpc0 = 999000; \
                s_ev = (Ev*)VirtualAlloc(nullptr, (size_t)(n ? n : 1) * sizeof(Ev), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); Fill(s_ev, n, 77 + ci); \
                s_n = n + (ci % 4 == 2 ? 5 : 0); if (s_n > n && maxEv > n) s_n = n; s_dropped = ci * 3; s_writing = 1; s_lastFile = L"old"; \
                if (tag) strcpy(s_tag, "tour-x_1"); else s_tag[0] = 0; \
                WriterThread((void*)(intptr_t)idx); \
                fprintf(g_out, "after: writing=%ld tag=[%s] ev=%p last=%ls\n", (long)s_writing, s_tag, (void*)s_ev, s_lastFile.substr(s_lastFile.find_last_of(L"\\") + 1).c_str()); \
                if (s_ev) VirtualFree(s_ev, 0, MEM_RELEASE), s_ev = nullptr; }
            if (arm == 0) RUN(gA) else RUN(gB)
            fclose(g_out);
            out[arm] = Slurp<int>(arm ? L"log1.txt" : L"log0.txt");
            csv[arm] = Slurp<int>(path);
            DeleteFileW(path);
        }
        // log lines contain the path: normalise the arm prefix
        for (auto& s : out) { size_t p; while ((p = s.find("A_Nioh3")) != std::string::npos) s.replace(p, 2, ""); while ((p = s.find("B_Nioh3")) != std::string::npos) s.replace(p, 2, ""); }
        ++cases;
        if (out[0] != out[1] || csv[0] != csv[1]) { ++bad; printf("MISMATCH case %d\n", ci); }
        if (ci < 3 || ci == 10 || ci == 22) printf("case %d n=%d csv %zu bytes; log: %s", ci, n, csv[0].size(), out[0].c_str());
    }
    printf("%d cases, %d mismatches\n", cases, bad);
    return bad != 0;
}
