// shellopen_test.cpp - the environment filter used when the mod opens a page or folder (common/shellopen.h).
// A browser started from the game with SteamAppId set keeps Steam saying "Game already running" (AppError_16) after the
// game quits; Main PC 12-13 Brave from the Report website row blocked every launch for an hour.
// Unit part: FilterEnvBlock drops exactly the Steam game variables. Live part: a child started with the filtered block
// (the same CreateProcessW call shellopen::Open makes, but cmd.exe instead of Explorer) does not see them.
#include "../../common/shellopen.h"
#include <cstdio>
#include <string>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static std::wstring Block(const std::vector<std::wstring>& entries) {
    std::wstring b;
    for (auto& e : entries) { b += e; b.push_back(L'\0'); }
    b.push_back(L'\0');
    return b;
}
static std::vector<std::wstring> Entries(const std::wstring& b) {
    std::vector<std::wstring> v;
    for (const wchar_t* e = b.c_str(); *e; e += wcslen(e) + 1) v.push_back(e);
    return v;
}

int main() {
    // 1) drops the three Steam game ids (any case), keeps everything else in order, incl. Steam's other vars
    const std::wstring in1 = Block({
        L"=C:=C:\\Games", L"PATH=C:\\Windows", L"SteamAppId=3681010", L"STEAMGAMEID=3681010",
        L"steamoverlaygameid=3681010", L"SteamPath=C:\\Steam", L"SteamAppIdX=1", L"STEAMID=7656"});
    auto out = Entries(shellopen::FilterEnvBlock(in1.c_str()));
    std::vector<std::wstring> want = {L"=C:=C:\\Games", L"PATH=C:\\Windows", L"SteamPath=C:\\Steam", L"SteamAppIdX=1",
                                      L"STEAMID=7656"};
    CHECK(out == want);

    // 2) empty / null / only-Steam blocks still end in two NULs
    std::wstring e1 = shellopen::FilterEnvBlock(nullptr);
    CHECK(e1.size() == 2 && e1[0] == 0 && e1[1] == 0);
    std::wstring e2 = shellopen::FilterEnvBlock(Block({L"SteamAppId=1"}).c_str());
    CHECK(e2.size() == 2 && e2[0] == 0 && e2[1] == 0);
    std::wstring e3 = shellopen::FilterEnvBlock(Block({L"A=1"}).c_str());
    CHECK(e3 == std::wstring(L"A=1\0\0", 5));

    // 3) explorer arguments
    CHECK(shellopen::ExplorerArgs(L"https://x.app", false) == L"\"https://x.app\"");
    CHECK(shellopen::ExplorerArgs(L"C:\\g\\U.exe", true) == L"/select,\"C:\\g\\U.exe\"");

    // 4) live: set the Steam ids in this process, start a child with the filtered block, child must not see them
    SetEnvironmentVariableW(L"SteamAppId", L"3681010");
    SetEnvironmentVariableW(L"SteamGameId", L"3681010");
    SetEnvironmentVariableW(L"SteamOverlayGameId", L"3681010");
    SetEnvironmentVariableW(L"ShellOpenKeep", L"yes");
    LPWCH env = GetEnvironmentStringsW();
    std::wstring clean = shellopen::FilterEnvBlock(env);
    FreeEnvironmentStringsW(env);
    wchar_t sys[MAX_PATH]{};
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring exe = std::wstring(sys) + L"\\cmd.exe";
    wchar_t tmp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tmp);
    std::wstring outFile = std::wstring(tmp) + L"shellopen_test_env.txt";
    DeleteFileW(outFile.c_str());
    std::wstring cmd = L"\"" + exe + L"\" /d /c set > \"" + outFile + L"\"";
    STARTUPINFOW si{}; si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW,
                             clean.data(), nullptr, &si, &pi);
    CHECK(ok);
    if (ok) {
        WaitForSingleObject(pi.hProcess, 10000);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        std::string text;
        FILE* f = nullptr;
        if (_wfopen_s(&f, outFile.c_str(), L"rb") == 0 && f) {
            char buf[4096]; size_t n;
            while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
            fclose(f);
        }
        for (auto& c : text) c = (char)tolower((unsigned char)c);
        CHECK(text.find("shellopenkeep=yes") != std::string::npos);  // the child really got our block
        CHECK(text.find("steamappid=") == std::string::npos);
        CHECK(text.find("steamgameid=") == std::string::npos);
        CHECK(text.find("steamoverlaygameid=") == std::string::npos);
        DeleteFileW(outFile.c_str());
    }

    if (g_fail) { std::printf("shellopen_test: %d FAILED\n", g_fail); return 1; }
    std::printf("shellopen_test: ALL PASSED\n");
    return 0;
}
