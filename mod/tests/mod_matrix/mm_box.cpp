// mm_box.cpp - runs one mod-matrix case (the stand-in game, mm_game.cpp) in a closed box and says how it ended.
//   mm_box.exe <exe> <timeout ms>      prints: end=<exit|timeout> code=<hex> ms=<run time> cpu=<processor time>
// The box is enforced by Windows, not by the mods' good manners:
//   * low integrity level: the case can write only into its own staged folder (labelled low by run_mod_matrix.py). The game install,
//     saves, settings of other programs, the registry and every running process are out of its reach.
//   * its own desktop, never shown: no window, no global keyboard hook, no mouse on the player's desktop.
//   * a job of one process: no helper programs or browser, and nothing is left running when the case ends or this program is stopped.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <sddl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

static int Fail(const char* what) {
    printf("end=box code=%08lX ms=0 %s\n", GetLastError(), what);
    return 2;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return Fail("usage: mm_box <exe> <timeout ms>");
    const DWORD timeout = wcstoul(argv[2], nullptr, 10);
    HANDLE self = nullptr, tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_DUPLICATE | TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY | TOKEN_ADJUST_DEFAULT, &self) ||
        !DuplicateTokenEx(self, MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary, &tok))
        return Fail("token");
    TOKEN_MANDATORY_LABEL tl = {};
    if (!ConvertStringSidToSidW(L"S-1-16-4096", &tl.Label.Sid)) return Fail("sid");  // low integrity
    tl.Label.Attributes = SE_GROUP_INTEGRITY;
    if (!SetTokenInformation(tok, TokenIntegrityLevel, &tl, sizeof tl + GetLengthSid(tl.Label.Sid))) return Fail("low integrity");

    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, FALSE};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;GA;;;WD)S:(ML;;NW;;;LW)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr))
        return Fail("desktop rights");
    wchar_t desk[64];
    swprintf_s(desk, L"n3_mod_matrix_%lu", GetCurrentProcessId());
    HDESK hd = CreateDesktopW(desk, nullptr, nullptr, 0, GENERIC_ALL, &sa);
    if (!hd) return Fail("desktop");

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim = {};
    lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    lim.BasicLimitInformation.ActiveProcessLimit = 1;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &lim, sizeof lim)) return Fail("job");

    std::wstring exe = argv[1], cmd = L"\"" + exe + L"\"", dir = exe.substr(0, exe.find_last_of(L"\\/"));
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.lpDesktop = desk;
    PROCESS_INFORMATION pi = {};
    const ULONGLONG t0 = GetTickCount64();
    if (!CreateProcessAsUserW(tok, exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, dir.c_str(), &si, &pi))
        return Fail("start");
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
        const DWORD e = GetLastError();
        TerminateProcess(pi.hProcess, 1);
        SetLastError(e);
        return Fail("job assign");
    }
    ResumeThread(pi.hThread);
    const bool ended = WaitForSingleObject(pi.hProcess, timeout) == WAIT_OBJECT_0;
    if (!ended) {
        TerminateJobObject(job, 0xDEAD);
        WaitForSingleObject(pi.hProcess, 5000);
    }
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    FILETIME a, b, k = {}, u = {};
    GetProcessTimes(pi.hProcess, &a, &b, &k, &u);
    const auto ms = [](const FILETIME& f) { return (((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime) / 10000; };
    printf("end=%s code=%08lX ms=%llu cpu=%llu\n", ended ? "exit" : "timeout", code, GetTickCount64() - t0, ms(k) + ms(u));
    return 0;
}
