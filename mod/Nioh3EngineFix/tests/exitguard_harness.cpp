// exitguard_harness.cpp - ExitGuard offline test (src/exitguard.cpp). Not a game test.
//   exitguard_harness.exe <dump> [dump...]     prints ALL OK, exit 0
// Each case is a process of its own that runs the game's real cleanup function from the dump: its heap object is a stand-in that gives
// a block back to Windows while a "release" thread still reads it, as KTGLGraph.Cache.Release does.
//   stock    without the guard: that process must die of the access violation (the test shows the fault)
//   guard    with it: exit code 0, the block never freed, and what a slow writer thread still had to write is in its file
//   changed  the pattern does not match: nothing is written and the log says so
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "../src/exitguard.h"

namespace {

std::string g_logs;
void Log(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    printf("  log: %s\n", line);
    fflush(stdout);
    g_logs += line;
}

uint8_t* Load(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    _fseeki64(f, 0, SEEK_END);
    const size_t size = (size_t)_ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
    uint8_t* img = (uint8_t*)VirtualAlloc(nullptr, size + 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    const bool ok = img && fread(img, 1, size, f) == size;
    fclose(f);
    return ok ? img : nullptr;
}

volatile uint8_t* g_block = nullptr;
volatile LONG g_freed = 0;
DWORD WINAPI Release(LPVOID) {
    for (volatile uint8_t x = 0;; x = g_block[0x800]) (void)x;
}
void __fastcall FreeHeap(void*, int) {  // the heap object's destructor
    InterlockedExchange(&g_freed, 1);
    VirtualFree((void*)g_block, 0, MEM_RELEASE);
    Sleep(5000);  // the reader faults long before this ends
}
const char* g_out = nullptr;
DWORD WINAPI SlowWriter(LPVOID) {  // four writes, 60 ms apart, that are under way when the game closes
    FILE* f = fopen(g_out, "wb");
    for (int i = 0; f && i < 4; ++i) {
        Sleep(60);
        fputc('0' + i, f);
        fflush(f);
    }
    if (f) fclose(f);
    return 0;
}

int Child(const char* mode, const char* dump, const char* out) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    uint8_t* img = Load(dump);
    if (!img) return 90;
    uint8_t* fn = exitguard::Start((uintptr_t)img, &Log, [] { printf("  onEnd\n"); });
    if (!fn) return 91;
    if (!strcmp(mode, "stock") || !strcmp(mode, "changed")) {
        static const uint8_t kHead[12] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x32, 0x01, 0x00, 0x00};
        FILE* f = fopen(dump, "rb");
        uint8_t was[12];
        if (!f || _fseeki64(f, fn - img, SEEK_SET) || fread(was, 1, 12, f) != 12) return 92;
        fclose(f);
        if (memcmp(was, kHead, 8)) return 93;
        memcpy(fn, was, 12);
    }
    if (!strcmp(mode, "changed")) {
        fn[1] ^= 1;
        uint8_t before[64];
        memcpy(before, fn, 64);
        g_logs.clear();
        if (exitguard::Start((uintptr_t)img, &Log, nullptr)) return 94;
        if (memcmp(before, fn, 64) || g_logs.find("not installed (code pattern not found)") == std::string::npos) return 95;
        return 7;
    }
    // the game's heap object: mov rcx, [rip+rel32] 54 bytes into the function
    if (fn[0x36] != 0x48 || fn[0x37] != 0x8B || fn[0x38] != 0x0D) return 96;
    int32_t rel;
    memcpy(&rel, fn + 0x39, 4);
    static void* vtbl[4] = {(void*)&FreeHeap, (void*)&FreeHeap, (void*)&FreeHeap, (void*)&FreeHeap};
    static void* heap[4] = {vtbl};
    void* const heapObj = heap;
    memcpy(fn + 0x3D + rel, &heapObj, 8);
    g_block = (uint8_t*)VirtualAlloc(nullptr, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    g_out = out;
    CloseHandle(CreateThread(nullptr, 0, Release, nullptr, 0, nullptr));
    CloseHandle(CreateThread(nullptr, 0, SlowWriter, nullptr, 0, nullptr));
    Sleep(20);
    static uint8_t app[0x400] = {};  // no COM, no timer, no handle to close
    ((void (*)(void*))fn)(app);
    return g_freed ? 97 : 98;  // the guard never comes back
}

int g_fail = 0;
void Case(const char* self, const char* mode, const char* dump, DWORD want) {
    const std::string out = std::string(self) + "." + mode + ".txt";
    DeleteFileA(out.c_str());
    std::string cmd = "\"" + std::string(self) + "\" --child " + mode + " \"" + dump + "\" \"" + out + "\"";
    STARTUPINFOA si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    fflush(stdout);
    DWORD rc = 0;
    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) rc = 99;
    else {
        if (WaitForSingleObject(pi.hProcess, 60000) != WAIT_OBJECT_0) {
            printf("FAIL %s: still there after 60 s\n", mode);
            ++g_fail;
            TerminateProcess(pi.hProcess, 89);
            WaitForSingleObject(pi.hProcess, 5000);
        }
        GetExitCodeProcess(pi.hProcess, &rc);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    const bool ok = rc == want;
    printf("%s %s: exit code %lX, wanted %lX\n", ok ? "ok" : "FAIL", mode, rc, want);
    if (!ok) ++g_fail;
    if (!strcmp(mode, "guard")) {
        char got[8] = {};
        if (FILE* f = fopen(out.c_str(), "rb")) {
            (void)!fread(got, 1, 7, f);
            fclose(f);
        }
        if (strcmp(got, "0123")) {
            printf("FAIL guard: the writes under way were cut off: \"%s\"\n", got);
            ++g_fail;
        }
    }
    DeleteFileA(out.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 5 && !strcmp(argv[1], "--child")) return Child(argv[2], argv[3], argv[4]);
    char self[MAX_PATH];
    GetModuleFileNameA(nullptr, self, MAX_PATH);
    for (int i = 1; i < argc; ++i) {
        printf("%s\n", argv[i]);
        Case(self, "stock", argv[i], 0xC0000005);
        Case(self, "guard", argv[i], 0);
        Case(self, "changed", argv[i], 7);
    }
    printf(g_fail || argc < 2 ? "%d FAILED\n" : "ALL OK\n", g_fail);
    return g_fail || argc < 2;
}
