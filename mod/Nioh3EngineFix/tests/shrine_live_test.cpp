// shrine_live_test.cpp - Offline tests for Shrine live-reload watcher (named event + .shrine-reload file fallback).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <string>
#include "../../common/shrine_live.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static bool WriteTextAtomic(const std::wstring& path, const std::string& text) {
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const BOOL ok = WriteFile(h, text.data(), (DWORD)text.size(), &w, nullptr);
    FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok || w != (DWORD)text.size()) { DeleteFileW(tmp.c_str()); return false; }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

struct TestCtx {
    std::atomic<int> count{0};
    std::atomic<int> lastFps{-1};
};

static void OnTrigger(const std::wstring& iniPath, void* p) {
    auto* ctx = static_cast<TestCtx*>(p);
    GetPrivateProfileStringW(nullptr, nullptr, nullptr, nullptr, 0, iniPath.c_str());
    const int fps = (int)GetPrivateProfileIntW(L"Overlay", L"FpsCounter", -1, iniPath.c_str());
    ctx->lastFps.store(fps);
    ctx->count.fetch_add(1);
}

int main() {
    wchar_t tmpRoot[MAX_PATH] = {};
    CHECK(GetTempPathW(MAX_PATH, tmpRoot) > 0);
    const std::wstring dir = std::wstring(tmpRoot) + L"shrine-live-test-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring ini = dir + L"\\Nioh3EngineFix.ini";
    const std::wstring trig = shrine_live::TriggerPathForIni(ini);
    const std::wstring evName = L"Local\\Nioh3Engine_ShrineReload_Test_" + std::to_wstring(GetCurrentProcessId());

    // 1. Pre-existing stale trigger file MUST be ignored on startup.
    CHECK(WriteTextAtomic(ini, "[Overlay]\r\nFpsCounter=0\r\n"));
    CHECK(WriteTextAtomic(trig, "seq=stale-0\n"));

    TestCtx ctx;
    shrine_live::Watcher watcher;
    CHECK(watcher.Start(ini, &OnTrigger, &ctx, evName.c_str(), 40));
    CHECK(watcher.Running());
    Sleep(120);
    CHECK(ctx.count.load() == 0);

    // 2. Named Win32 Event wakes the watcher immediately and reads updated INI.
    CHECK(WriteTextAtomic(ini, "[Overlay]\r\nFpsCounter=1\r\n"));
    HANDLE hEv = OpenEventW(EVENT_MODIFY_STATE, FALSE, evName.c_str());
    CHECK(hEv != nullptr);
    CHECK(SetEvent(hEv));
    CloseHandle(hEv);
    for (int i = 0; i < 1000 && ctx.count.load() < 1; ++i) Sleep(10);
    CHECK(ctx.count.load() == 1);
    CHECK(ctx.lastFps.load() == 1);

    // 3. Companion trigger file (.shrine-reload) fallback works even without signaling the named event (Proton/Linux path).
    CHECK(WriteTextAtomic(ini, "[Overlay]\r\nFpsCounter=0\r\n"));
    CHECK(WriteTextAtomic(trig, "seq=proton-fallback-12345\n"));
    for (int i = 0; i < 700 && ctx.count.load() < 2; ++i) Sleep(15);
    CHECK(ctx.count.load() == 2);
    CHECK(ctx.lastFps.load() == 0);

    // 4. Simultaneous trigger file + event does NOT double-fire. A slow poll (2 s): with 40 ms a busy PC could hold this thread between
    // the file and the event for longer than one poll, so the file was seen first and the event was a second, correct reload.
    watcher.Stop();
    CHECK(watcher.Start(ini, &OnTrigger, &ctx, evName.c_str(), 2000));
    CHECK(WriteTextAtomic(ini, "[Overlay]\r\nFpsCounter=1\r\n"));
    CHECK(WriteTextAtomic(trig, "seq=both-999999999999\n"));
    hEv = OpenEventW(EVENT_MODIFY_STATE, FALSE, evName.c_str());
    CHECK(hEv != nullptr);
    CHECK(SetEvent(hEv));
    CloseHandle(hEv);
    for (int i = 0; i < 1000 && ctx.count.load() < 3; ++i) Sleep(10);
    Sleep(2300);  // past the next poll: it must not fire again for the same file
    CHECK(ctx.count.load() == 3);
    CHECK(ctx.lastFps.load() == 1);

    // 5. The trigger beside a second ini (Nioh3Menu.ini in its own folder) wakes the watcher too; a stale one there is ignored; the
    // same file does not fire twice.
    watcher.Stop();
    const std::wstring dir2 = dir + L"\\Menu", trig2 = dir2 + L"\\.shrine-reload";
    CreateDirectoryW(dir2.c_str(), nullptr);
    CHECK(WriteTextAtomic(trig2, "seq=stale-menu\n"));
    CHECK(watcher.Start(ini, &OnTrigger, &ctx, evName.c_str(), 40, dir2 + L"\\Nioh3Menu.ini"));
    Sleep(200);
    CHECK(ctx.count.load() == 3);
    CHECK(WriteTextAtomic(trig2, "seq=menu-only-1234567\n"));
    for (int i = 0; i < 700 && ctx.count.load() < 4; ++i) Sleep(15);
    Sleep(200);
    CHECK(ctx.count.load() == 4);
    DeleteFileW(trig2.c_str());
    RemoveDirectoryW(dir2.c_str());

    // 6. Clean shutdown.
    watcher.Stop();
    CHECK(!watcher.Running());

    DeleteFileW(trig.c_str());
    DeleteFileW(ini.c_str());
    RemoveDirectoryW(dir.c_str());
    printf("PASS shrine_live_test (6/6)\n");
    return 0;
}
