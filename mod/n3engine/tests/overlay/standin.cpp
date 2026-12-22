// standin.cpp - opens data files the way Nioh 3 does (3.00.01 / 3.00.02: FindFirstFileW on the full path first and the size from
// it, then CreateFileA overlapped + ReadFileEx; other files through CreateFileW), plus the ways a later version might. Imports
// DINPUT8.dll like the game, so the ASI loader beside it starts the same way. Console only.
//   standin.exe <file>...   one line per file: rel|find size|attributes|size|six crc32 of the content|listed    ("-" = not there)
#define DIRECTINPUT_VERSION 0x0800
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <dinput.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "../../../shared/overlay_list_calc.h"

static const DWORD kChunk = 1 << 20;
struct Ex { OVERLAPPED o; DWORD got, err; bool done; };
static void CALLBACK OnRead(DWORD err, DWORD got, OVERLAPPED* o) { Ex* x = (Ex*)o; x->err = err; x->got = got; x->done = true; }

// how: 0 = ReadFileEx, 1 = overlapped ReadFile + event, several in flight, 2 = the same unbuffered
static std::string Overlapped(HANDLE f, unsigned long long size, int how) {
    if (f == INVALID_HANDLE_VALUE) return "-";
    const size_t parts = (size_t)((size + kChunk - 1) / kChunk);
    std::vector<uint32_t> part(parts);
    std::string all((size_t)size, 0);
    bool ok = true;
    const size_t kInFlight = 8;
    for (size_t base = 0; base < parts && ok; base += kInFlight) {
        const size_t n = parts - base < kInFlight ? parts - base : kInFlight;
        std::vector<Ex> x(n);
        std::vector<char*> buf(n);
        for (size_t k = n; k-- > 0;) {  // back to front: no read continues the one before it
            const unsigned long long at = (unsigned long long)(base + k) * kChunk;
            memset(&x[k], 0, sizeof(Ex));
            x[k].o.Offset = (DWORD)at;
            x[k].o.OffsetHigh = (DWORD)(at >> 32);
            buf[k] = (char*)_aligned_malloc(kChunk, 4096);
            if (how == 0) { ok = ReadFileEx(f, buf[k], kChunk, &x[k].o, OnRead) && ok; continue; }
            x[k].o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!ReadFile(f, buf[k], kChunk, nullptr, &x[k].o) && GetLastError() != ERROR_IO_PENDING) ok = false;
        }
        for (size_t k = 0; k < n; ++k) {
            if (how == 0) { for (int t = 0; ok && !x[k].done && t < 1000; ++t) SleepEx(10, TRUE); if (!x[k].done || x[k].err) ok = false; }
            else { if (ok && !GetOverlappedResult(f, &x[k].o, &x[k].got, TRUE)) ok = false; CloseHandle(x[k].o.hEvent); }
            const unsigned long long at = (unsigned long long)(base + k) * kChunk, want = size - at < kChunk ? size - at : kChunk;
            if (ok && x[k].got != want) ok = false;
            if (ok) memcpy(&all[(size_t)at], buf[k], (size_t)want);
            _aligned_free(buf[k]);
        }
    }
    CloseHandle(f);
    char b[16];
    sprintf(b, "%08x", ok ? n3ovl::Crc32(0, all.data(), all.size()) : 0u);
    return ok ? b : "readfail";
}
static std::string Sync(HANDLE f, bool map) {
    if (f == INVALID_HANDLE_VALUE) return "-";
    LARGE_INTEGER sz{};
    GetFileSizeEx(f, &sz);
    uint32_t c = 0;
    bool ok = true;
    if (map) {
        HANDLE m = CreateFileMappingW(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
        const void* v = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : nullptr;
        ok = v != nullptr;
        if (v) { c = n3ovl::Crc32(0, v, (size_t)sz.QuadPart); UnmapViewOfFile(v); }
        if (m) CloseHandle(m);
    } else {
        std::vector<char> b(300007);
        for (DWORD got = 0; (ok = ReadFile(f, b.data(), (DWORD)b.size(), &got, nullptr) != 0) && got;) c = n3ovl::Crc32(c, b.data(), got);
    }
    CloseHandle(f);
    char s[16];
    sprintf(s, "%08x", c);
    return ok ? s : "readfail";
}

int main(int argc, char** argv) {
    FILETIME cr, ex, k, u, now;
    GetProcessTimes(GetCurrentProcess(), &cr, &ex, &k, &u);
    GetSystemTimeAsFileTime(&now);
    const double ms = (double)((((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime) - (((ULONGLONG)cr.dwHighDateTime << 32) | cr.dwLowDateTime)) / 10000.0;
    printf("main|%.1f\n", ms);
    if (argc > 9000) DirectInput8Create(nullptr, 0, IID_IDirectInput8W, nullptr, nullptr);  // keeps the import
    LARGE_INTEGER q0, q1, fq;
    QueryPerformanceFrequency(&fq);
    wchar_t cwd[1024];
    GetCurrentDirectoryW(1024, cwd);
    for (int i = 1; i < argc; ++i) {
        const std::string rel = argv[i];                               // package\0x....fdata
        const std::string game = [&] { std::string s = rel; const size_t b = s.find('\\'); return s.substr(0, b + 1) + "/" + s.substr(b + 1); }();
        const std::wstring wrel(rel.begin(), rel.end()), full = std::wstring(cwd) + L"\\" + wrel, wgame(game.begin(), game.end());  // "%s/0x%08x.fdata" of "package\"
        std::wstring upper = full;
        CharUpperW(&upper[0]);
        printf("%s|", rel.c_str());
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(wgame.c_str(), &fd);
        unsigned long long size = 0;
        if (h == INVALID_HANDLE_VALUE) printf("-|");
        else { FindClose(h); size = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; printf("%llu|", size); }
        printf("%s|", GetFileAttributesW(full.c_str()) == INVALID_FILE_ATTRIBUTES ? "-" : "there");
        QueryPerformanceCounter(&q0);
        HANDLE f = CreateFileW(full.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        QueryPerformanceCounter(&q1);
        LARGE_INTEGER sz{};
        if (f != INVALID_HANDLE_VALUE && GetFileSizeEx(f, &sz)) printf("%lld|", sz.QuadPart); else printf("-|");
        printf("%s|", Sync(f, false).c_str());
        if (h == INVALID_HANDLE_VALUE) printf("-|");  // the game stops here: no size, no open
        else printf("%s|", Overlapped(CreateFileA(game.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | FILE_ATTRIBUTE_NORMAL, nullptr), size, 0).c_str());
        const unsigned long long s2 = (unsigned long long)sz.QuadPart;
        printf("%s|", Overlapped(CreateFileW(upper.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr), s2, 1).c_str());
        printf("%s|", Overlapped(CreateFileW(wrel.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | FILE_FLAG_NO_BUFFERING, nullptr), s2, 2).c_str());
        printf("%s|", Sync(CreateFileW(full.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr), true).c_str());
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (GetFileAttributesExW(wrel.c_str(), GetFileExInfoStandard, &a)) printf("%llu|", ((unsigned long long)a.nFileSizeHigh << 32) | a.nFileSizeLow); else printf("-|");
        int listed = 0;  // is it in the folder's listing, once?
        h = FindFirstFileW((full.substr(0, full.rfind(L'\\')) + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do listed += _wcsicmp(fd.cFileName, full.c_str() + full.rfind(L'\\') + 1) == 0; while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        printf("%d|%.0f\n", listed, (double)(q1.QuadPart - q0.QuadPart) * 1e6 / (double)fq.QuadPart);
    }
    printf("end\n");
    fflush(stdout);
    const char* w = getenv("OVL_WAIT_LOG");
    Sleep(w ? (DWORD)atoi(w) : 0);  // time for our loader's thread to finish its log
    return 0;
}
