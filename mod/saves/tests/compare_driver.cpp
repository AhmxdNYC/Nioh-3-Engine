// compare_driver.cpp - one run through the save code on a made-up save (test_same_saves.py builds it twice: once on Engine Fix's
// copy, once on ours, and compares what both wrote). The game is a faked block of memory with an idle title in it.
//   compare_driver.exe <work folder>      <work>\KoeiTecmo\NIOH3 = the made-up save root; the folder name must start with n3savescmp
// LOCALAPPDATA is set to the work folder before anything else, so the real save folder is never even named.
#include SAVES_CPP
#include <cstdarg>
#include <cstdlib>
static void Out(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
static uintptr_t manager[8], mode[12], stack0[1], messages[25], holder[1];
static unsigned char gm[0x600], app[0x2800];
using namespace savefiles;
static bool Run(int ms) {  // the present thread's part: polls until the running operation has ended
    for (const uint64_t t0 = GetTickCount64(); GetTickCount64() - t0 < (uint64_t)ms; Sleep(20)) {
        Poll();
        if (!setupChild && !child && !liveResetArmed && allowed) return true;
    }
    return false;
}
static void List(const char* when) {
    RefreshSlots();
    Out("== %s: %d saves, note: %s", when, SlotCount(), Note());
    for (int i = 0; i < SlotCount(); ++i) Out("   %s%s", SlotName(i), IsActive(i) ? " [in use]" : "");
}
int wmain(int argc, wchar_t** argv) {
    const std::wstring work = argc > 1 ? argv[1] : L"";
    const size_t cut = work.find_last_of(L"\\/");
    if (cut == std::wstring::npos || work.compare(cut + 1, 10, L"n3savescmp") != 0) { Out("refused: not a test folder"); return 2; }
    if (!SetEnvironmentVariableW(L"LOCALAPPDATA", work.c_str())) return 2;
    auto* b = (uint8_t*)VirtualAlloc(nullptr, 0x4800000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!b) return 2;
    static const unsigned char top[] = {0x48,0x8b,0x15,0x11,0x22,0x33,0x44,0x33,0xc0,0x48,0x85,0xd2,0x74,0x1c,0x4c,0x8b,0x42,0x08,0x4c,0x39,0x02,0x74,0x13,0x49,0x8b,0x50,0xf8,0x48,0x85,0xd2,0x74,0x0a,0x48,0x8b,0x01,0x48,0x39,0x42,0x08,0x0f,0x94,0xc0,0xc3};
    memcpy(b + 0x85960, top, sizeof top);
    b[0x1C205A4] = 0xC3;  // the game's title reload: returns at once
    *(uintptr_t*)(b + 0x4709B50) = (uintptr_t)manager;
    *(uintptr_t*)(b + 0x45BBF80) = (uintptr_t)messages;
    *(uintptr_t*)(b + 0x4759910) = (uintptr_t)gm;
    *(uintptr_t*)(b + 0x45B9E40) = (uintptr_t)holder;
    holder[0] = (uintptr_t)app;
    manager[0] = (uintptr_t)stack0; manager[1] = (uintptr_t)(stack0 + 1); stack0[0] = (uintptr_t)mode;
    mode[1] = (uintptr_t)b + 0x44C91D0; mode[2] = 3; mode[6] = 100; mode[7] = 200; mode[8] = 300; mode[11] = 1;

    Configure(b, true, (work + L"\\none.ini").c_str(), &Out);
    Out("own paths: %d", saveRoot == work + L"\\KoeiTecmo\\NIOH3" && sandbox == work + L"\\Nioh3SaveManager\\library");
    if (saveRoot.compare(0, work.size(), work) || sandbox.compare(0, work.size(), work)) { Out("refused: a path outside the test folder"); return 2; }
    Out("first start: %d", Run(60000)); List("first start");
    Out("backup: %d", QueueNewBackup()); Out("pending %d", Pending()); Out("done: %d", Run(60000)); List("after the backup");
    Out("import: %d", QueueLive("My current save")); Out("done: %d", Run(60000)); Out("close menu %d", TakeMenuCloseRequest()); List("after the import");
    Out("second backup: %d", QueueNamed("Before the switch", true)); Out("done: %d", Run(60000));
    Out("same name again: %d", QueueNamed("Before the switch", true)); Out("done: %d note: %s", Run(60000), Note());
    Out("switch: %d", QueueNamed("Before the switch", false)); Out("done: %d", Run(60000)); List("after the switch");
    Out("cancelled import: %d", QueueLive("My current save")); CancelPending(); Out("pending %d note: %s", Pending(), Note());
    Out("done: %d note: %s", Run(60000), Note());
    Out("cancelled backup: %d", QueueNamed("Cancelled", true)); CancelPending(); Out("done: %d", Run(60000));
    // the player leaves the title while an import waits for it: refused, nothing written
    Out("import: %d", QueueLive("My current save"));
    for (const uint64_t t0 = GetTickCount64(); GetTickCount64() - t0 < 400; Sleep(20)) Poll();  // half-way through the worker's one-second look at the title
    mode[2] = 9;
    for (int i = 0; i < 300 && child; ++i) { Poll(); Sleep(20); }
    Out("left the title: note: %s", Note());
    Out("not at the title: %d %d %d", QueueNewBackup(), QueueLive("My current save"), Allowed());
    mode[2] = 3; Out("back: %d", Run(5000));
    // a damaged copy is refused
    WIN32_FIND_DATAW d{};
    HANDLE f = FindFirstFileW((sandbox + L"\\slots\\My current save\\data\\Savedata\\7*").c_str(), &d);
    if (f == INVALID_HANDLE_VALUE) return 2;
    FindClose(f);
    f = CreateFileW((sandbox + L"\\slots\\My current save\\data\\Savedata\\" + d.cFileName + L"\\SAVEDATA00\\SAVEDATA.BIN").c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 2;
    DWORD n = 0; char x = 0x55; SetFilePointer(f, 5000, nullptr, FILE_BEGIN); WriteFile(f, &x, 1, &n, nullptr); CloseHandle(f);
    Out("damaged copy: %d", QueueLive("My current save")); Out("done: %d note: %s", Run(60000), Note());
    List("end");
    return 0;
}
