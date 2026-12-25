// sc_remote.cpp - Nioh3SoulCores: \\.\pipe\nioh3soulcores ([Remote] Pipe = 1 in Nioh3SoulCores.ini, default 0 = off). The soul core
// dev / research commands (spirit ..., tenshin ..., sc_commands.cpp rematch::Command) used to come through Boss Rematch's pipe; Boss
// Rematch no longer forwards them (no module looks another up), so Soul Cores has its own. One command per line, one reply line each;
// local only (PIPE_REJECT_REMOTE_CLIENTS). 'ping' answers 'pong Nioh3SoulCores'. Same shape as bossrush/one/remote.cpp.
#include "sc_addon.h"

#include <cstdio>
#include <cstring>

namespace addon {
namespace {

DWORD WINAPI ScPipeClient(void* p) {
    HANDLE h = (HANDLE)p;
    char buf[512];
    size_t have = 0;
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(h, buf + have, (DWORD)(sizeof(buf) - 1 - have), &got, nullptr) || !got) break;
        have += got;
        buf[have] = 0;
        char* nl;
        while ((nl = strchr(buf, '\n')) != nullptr) {
            *nl = 0;
            if (nl > buf && nl[-1] == '\r') nl[-1] = 0;
            char reply[1024];
            if (!strcmp(buf, "ping")) snprintf(reply, sizeof reply - 2, "pong Nioh3SoulCores");
            else rematch::Command(buf, reply, sizeof(reply) - 2);
            strcat_s(reply, "\n");
            DWORD wr = 0;
            WriteFile(h, reply, (DWORD)strlen(reply), &wr, nullptr);
            const size_t used = (size_t)(nl - buf) + 1;
            memmove(buf, nl + 1, have - used + 1);
            have -= used;
        }
        if (have >= sizeof(buf) - 1) have = 0;
    }
    DisconnectNamedPipe(h);
    CloseHandle(h);
    return 0;
}

DWORD WINAPI ScPipeServer(void*) {
    for (;;) {
        HANDLE h = CreateNamedPipeW(L"\\\\.\\pipe\\nioh3soulcores", PIPE_ACCESS_DUPLEX,
                                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 4, 4096, 4096, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            Sleep(1000);
            continue;
        }
        if (!ConnectNamedPipe(h, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
            CloseHandle(h);
            continue;
        }
        if (HANDLE t = CreateThread(nullptr, 0, ScPipeClient, h, 0, nullptr)) CloseHandle(t);
        else CloseHandle(h);
    }
}

}  // namespace

// soulcores.cpp DllMain, after the ini: off unless [Remote] Pipe = 1
void ScRemoteStart() {
    if (!IniInt(L"Remote", L"Pipe", 0)) return;
    if (HANDLE t = CreateThread(nullptr, 0, ScPipeServer, nullptr, 0, nullptr)) CloseHandle(t);
    Log("Remote: pipe \\\\.\\pipe\\nioh3soulcores on (local only; spirit / tenshin dev commands)");
}

}  // namespace addon
