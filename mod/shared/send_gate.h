#pragma once
// No test may reach the real report site. Every sender in the suite asks SendAllowed(host) right before it connects.
// This PC (loopback) is always fine. Any other address needs all three, and anything unclear means no:
//   1. the process really is the game: Nioh3.exe with the game's size in memory (every test program and fake game is far smaller);
//   2. N3_NO_REAL_SEND is not set (the test runners set it, and child processes inherit it);
//   3. no Nioh3NoRealSend.txt beside Nioh3.exe (for test runs of the real game, which Steam starts without our environment).
// So an address that a test forgot to set, or that a mod did not read, ends here and not at the site.
#include <windows.h>
#include <cwchar>

namespace send_gate {

inline bool Loopback(const wchar_t* host) {
    if (!host || !*host) return false;
    if (!_wcsicmp(host, L"localhost") || !wcscmp(host, L"::1") || !wcscmp(host, L"[::1]")) return true;
    int dots = 0;  // 127.a.b.c in digits only: "127.0.0.1.example.com" is somebody else's PC
    for (const wchar_t* p = host; *p; ++p) {
        if (*p == L'.') ++dots;
        else if (*p < L'0' || *p > L'9') return false;
    }
    return dots == 3 && !wcsncmp(host, L"127.", 4);
}

// The pure part: `exe` = full path of the running program, `image` = its SizeOfImage.
inline bool Decide(const wchar_t* host, const wchar_t* exe, unsigned long image, bool envSet, bool markerThere) {
    if (Loopback(host)) return true;
    if (!host || !*host || !exe) return false;
    const wchar_t* base = wcsrchr(exe, L'\\');
    base = base ? base + 1 : exe;
    return !_wcsicmp(base, L"Nioh3.exe") && image >= 0x2000000 && !envSet && !markerThere;
}

inline bool SendAllowed(const wchar_t* host) {
    if (Loopback(host)) return true;
    wchar_t exe[1024];
    const DWORD n = GetModuleFileNameW(nullptr, exe, 1024);
    if (!n || n >= 1000) return false;
    const auto* base = reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const unsigned long image = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
    SetLastError(ERROR_SUCCESS);
    const bool env = GetEnvironmentVariableW(L"N3_NO_REAL_SEND", nullptr, 0) != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND;
    wchar_t mark[1100];
    wcscpy_s(mark, exe);
    wchar_t* cut = wcsrchr(mark, L'\\');
    if (!cut) return false;
    wcscpy_s(cut + 1, 1100 - (size_t)(cut + 1 - mark), L"Nioh3NoRealSend.txt");
    const bool marker = GetFileAttributesW(mark) != INVALID_FILE_ATTRIBUTES;
    return Decide(host, exe, image, env, marker);
}

}  // namespace send_gate
