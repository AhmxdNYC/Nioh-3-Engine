/* pyshim.c - "py.exe" that fastrel puts first on PATH for a module build (tools/fastrel/pyshim.py explains why).
   It runs  "%FASTREL_SHIM_PY%" -I -S "%FASTREL_SHIM_SCRIPT%" <the arguments it got, verbatim>  with the same stdin/stdout/
   stderr and returns its exit code. A .cmd cannot do this: build.bat runs `py ...` without `call`, and a batch file started
   that way never returns to its caller. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

int wmain(void) {
    wchar_t py[4096], script[4096];
    if (!GetEnvironmentVariableW(L"FASTREL_SHIM_PY", py, 4096) || !GetEnvironmentVariableW(L"FASTREL_SHIM_SCRIPT", script, 4096)) {
        fwprintf(stderr, L"fastrel py shim: FASTREL_SHIM_PY / FASTREL_SHIM_SCRIPT not set\n");
        return 9009;
    }
    wchar_t *p = GetCommandLineW();
    if (*p == L'"') { p++; while (*p && *p != L'"') p++; if (*p) p++; }
    else { while (*p && *p != L' ' && *p != L'\t') p++; }
    while (*p == L' ' || *p == L'\t') p++;
    size_t n = wcslen(py) + wcslen(script) + wcslen(p) + 32;
    wchar_t *cmd = (wchar_t *)HeapAlloc(GetProcessHeap(), 0, n * sizeof(wchar_t));
    if (!cmd) return 9009;
    swprintf(cmd, n, L"\"%ls\" -I -S \"%ls\" %ls", py, script, p);
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof si); si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        fwprintf(stderr, L"fastrel py shim: cannot start %ls (%lu)\n", py, GetLastError());
        return 9009;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD rc = 1;
    GetExitCodeProcess(pi.hProcess, &rc);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return (int)rc;
}
