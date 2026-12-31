// dll_game.cpp - a stand-in for the game (run_reports_dll_test.py, built as Nioh3.exe): it loads the real Nioh3Engine.asi from its own
// folder, which starts the real Core and the real Nioh3Reports.dll, and then does what argv[1] says. None of the game's code.
//   calls     Share data read, a snapshot, a report sent from the Report box
//   ask       the question about data: asked before, may it be asked, asked now; then a no (Mod Forge writes the file meanwhile)
//   crash     a fault nobody handles, on another thread, some time after every mod is loaded
//   filter    the same, but the game puts its own crash filter in place after ours (as a late start-up would)
//   abort     a mod ends the process through its own C runtime (shared/n3abort.h): its place in the code, no exception
//   closed    the game has closed and Engine Fix ends the process (Nioh3EngineFix/src/exitguard.h); no DLL is told
//   killed    the same end, but nobody said the game has closed
//   leave     nothing for a few seconds, then an ordinary end
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/reports_abi.h"
#include "../../../shared/loader_ctx.h"

static LONG WINAPI GameFilter(EXCEPTION_POINTERS*) {
    printf("game filter ran\n");
    fflush(stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}
static DWORD WINAPI Fault(LPVOID p) {
    Sleep(300);
    *static_cast<volatile int*>(p) = 1;
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
    if (!LoadLibraryW(L"Nioh3Engine.asi")) return 3;
    const Nioh3CoreApi* core = nullptr;
    for (int i = 0; i < 600 && !(core && core->ctx_get(N3CTX_LOADER_DONE, 0)); ++i, Sleep(50))
        if (HMODULE m = core ? nullptr : GetModuleHandleW(L"Core.dll"))
            if (const auto get = reinterpret_cast<Nioh3Core_GetApi_t>(GetProcAddress(m, "Nioh3Core_GetApi"))) core = get(NIOH3_CORE_API_VERSION);
    if (!core || !core->ctx_get(N3CTX_LOADER_DONE, 0)) return 4;
    const auto* rp = static_cast<const N3ReportsApi*>(N3SvcGet(core, N3_REPORTS_SVC, 2));
    printf("service %d\nengine fix %d\n", rp ? 1 : 0, GetModuleHandleW(L"Nioh3EngineFix.dll") ? 1 : 0);
    if (!rp) return 5;
    if (!strcmp(argv[1], "calls")) {
        char path[520] = "", msg[300] = "";
        rp->note_log("Game", "a line only this test writes");
        printf("share %d\n", rp->share_get());
        printf("snapshot %d %s\n", rp->snapshot(path, sizeof path), path);
        const N3ReportMessage m = {sizeof m, 1, "the camera shakes", "keyboard", 0};
        printf("send %d %s\n", rp->send(&m, msg, sizeof msg), msg);
        for (int i = 0; i < 300 && rp->status(msg, sizeof msg) == N3RP_SENDING; ++i) Sleep(100);
        printf("status %d %s\n", rp->status(msg, sizeof msg), msg);
    } else if (!strcmp(argv[1], "ask")) {
        const bool v3 = N3_SVC_HAS(rp, N3ReportsApi, reports_open);
        printf("v3 %d share %d asked %d", v3, rp->share_get(), rp->share_asked());
        printf(" ask %d", rp->share_ask());
        printf(" asked %d ask %d share %d\n", rp->share_asked(), rp->share_ask(), rp->share_get());
        const wchar_t* ini = L".\\Mods\\Tools\\Reports\\Nioh3Reports.ini";
        const wchar_t* const values[] = {L"1", L"0"};
        for (const wchar_t* v : values) {  // the switch in Mod Forge while the game runs
            WritePrivateProfileStringW(L"Report", L"ShareData", v, ini);
            Sleep(1200);
            printf("file %ls share %d\n", v, rp->share_get());
        }
        const N3ReportMessage m = {sizeof m, 1, "the camera shakes", "keyboard", 0};
        char msg[300] = "";
        printf("send %d\n", rp->send(&m, msg, sizeof msg));
    } else if (!strcmp(argv[1], "abort")) {
        char exe[1200] = "", line[1500];
        wchar_t w[400];
        GetModuleFileNameW(nullptr, w, 400);
        WideCharToMultiByte(CP_UTF8, 0, w, -1, exe, sizeof exe, nullptr, nullptr);
        snprintf(line, sizeof line, "[12:00:00.000] %s %s", "a long line whose end is cut behind the start of the game folder, which nothing then knows", exe);
        rp->note_log("Game", line);
        CONTEXT c;
        RtlCaptureContext(&c);
        const N3ReportCrash r = {sizeof r, 8000, "AbortMod", "abort() / SIGABRT (CRT abort path)", nullptr, &c};
        printf("submit %d\n", rp->submit(&r));
    } else if (!strcmp(argv[1], "crash") || !strcmp(argv[1], "filter")) {
        Sleep(2500);
        if (argv[1][0] == 'f') {
            SetUnhandledExceptionFilter(&GameFilter);
            Sleep(64000);  // Reports looks once a minute whether its filter is still the first
        }
        fflush(stdout);
        CreateThread(nullptr, 0, Fault, reinterpret_cast<void*>(0x5150), 0, nullptr);
        Sleep(30000);
        return 6;  // the fault did not end the game
    } else if (!strcmp(argv[1], "closed") || !strcmp(argv[1], "killed")) {
        Sleep(2500);  // the heartbeat runs
        if (argv[1][0] == 'c') rp->state_set("game", "closed");
        fflush(stdout);
        TerminateProcess(GetCurrentProcess(), 0);
    } else Sleep(6000);
    fflush(stdout);
    return 0;
}
