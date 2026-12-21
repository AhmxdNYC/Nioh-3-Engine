// shellopen.h - open a web page or folder from the game WITHOUT handing the new program Steam's game identity.
//
// Why: the game runs with SteamAppId/SteamGameId/SteamOverlayGameId = 3681010 in its environment. ShellExecute from the
// game starts the browser (when none is running) or Explorer as a child that inherits those variables, and Steam treats
// every process carrying them as the game still running. After the player quits, Steam refuses the next launch
// ("Game already running", console_log AppError_16 / WaitingPrevProcess) until that browser window is closed.
// Main PC 12-13: Brave started by the Report row's website link at 7:52 pm blocked every Nioh 3 launch until 9 pm.
//
// Fix: start %WINDIR%\explorer.exe with an environment block that has those variables removed. Explorer hands the URL or
// folder to the shell; whatever it starts carries a clean environment.
#pragma once
#include <windows.h>
#include <cwchar>
#include <string>

namespace shellopen {

// Variables Steam uses to tie a process to a running app. Matched case-insensitively (Windows names are).
inline bool IsSteamGameVar(const wchar_t* entry, size_t nameLen) {
    static const wchar_t* const kNames[] = {L"SteamAppId", L"SteamGameId", L"SteamOverlayGameId"};
    for (const wchar_t* n : kNames) {
        const size_t len = wcslen(n);
        if (len == nameLen && _wcsnicmp(entry, n, len) == 0) return true;
    }
    return false;
}

// Copy a double-NUL-terminated environment block, dropping the Steam game variables. Entries whose name starts with '='
// (per-drive current directories like "=C:=C:\x") are kept as they are. Returns a block ending in two NULs.
inline std::wstring FilterEnvBlock(const wchar_t* block) {
    std::wstring out;
    if (block) {
        for (const wchar_t* e = block; *e; e += wcslen(e) + 1) {
            const wchar_t* eq = (e[0] == L'=') ? wcschr(e + 1, L'=') : wcschr(e, L'=');
            const size_t nameLen = eq ? (size_t)(eq - e) : wcslen(e);
            if (IsSteamGameVar(e, nameLen)) continue;
            out.append(e);
            out.push_back(L'\0');
        }
    }
    if (out.empty()) out.push_back(L'\0');  // an empty block is still "\0\0"
    out.push_back(L'\0');
    return out;
}

// Explorer command line for a target: a URL or folder is passed quoted; selectFile=true opens the parent folder with the
// file selected. A trailing backslash before the closing quote would escape it, so callers pass folders as "dir\.".
inline std::wstring ExplorerArgs(const std::wstring& target, bool selectFile) {
    return (selectFile ? L"/select,\"" : L"\"") + target + L"\"";
}

// Start explorer.exe <args> with the Steam game variables removed. Returns false when it could not start (the caller
// may then fall back to its own message; never to ShellExecute, which brings the Steam variables back).
inline bool Open(const std::wstring& target, bool selectFile = false) {
    if (target.empty()) return false;
    wchar_t windows[MAX_PATH]{};
    const UINT count = GetWindowsDirectoryW(windows, MAX_PATH);
    if (!count || count >= MAX_PATH) return false;
    const std::wstring exe = std::wstring(windows, count) + L"\\explorer.exe";  // fully qualified: no local shadowing
    std::wstring cmd = L"\"" + exe + L"\" " + ExplorerArgs(target, selectFile);
    LPWCH env = GetEnvironmentStringsW();
    std::wstring clean = FilterEnvBlock(env);
    if (env) FreeEnvironmentStringsW(env);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT, clean.data(),
                        nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

// Start an arbitrary local executable with Steam's game variables removed so Steam never treats it as the game still
// running. Used by the opt-out Mod Forge auto-update launcher hook.
inline bool LaunchExe(const std::wstring& exePath, const std::wstring& args, const std::wstring& workDir = L"") {
    if (exePath.empty()) return false;
    std::wstring cmd = L"\"" + exePath + L"\"";
    if (!args.empty()) {
        cmd.push_back(L' ');
        cmd.append(args);
    }
    LPWCH env = GetEnvironmentStringsW();
    std::wstring clean = FilterEnvBlock(env);
    if (env) FreeEnvironmentStringsW(env);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exePath.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT, clean.data(),
                        workDir.empty() ? nullptr : workDir.c_str(), &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace shellopen
