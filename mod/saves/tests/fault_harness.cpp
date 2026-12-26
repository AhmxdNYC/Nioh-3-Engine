// fault_harness.cpp - the save code with a disk that fills up, or a process that dies, at the n-th thing it writes.
//   fault_harness.exe <bootstrap|backup|import|switch|verify|hold> <library> <save root> <none|full|kill|short|long|gate|appear|lockshort|locklong|lockother> <n>
// short, long, gate, appear: something has a file open inside what the n-th rename moves, as a virus scanner does: for 700 ms, or until the
// process ends. gate = the title screen is left meanwhile; appear = the target turns up meanwhile (both let go after 700 ms).
// lockshort, locklong: the same for the lock file when the operation removes it. lockother = the lock says another owner by then.
// hold = this process has the library's lock until its input ends; bootstrap = what every start of the game does.
// run_fault_test.py drives it on made-up saves in a folder of its own. Prints "steps <count> ok <0|1> <last result>".
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

namespace fault {
enum Mode { None, Full, Kill, Short, Long, Gate, Appear, LockShort, LockLong, LockOther };
Mode g_mode = None;
int g_at = 0, g_n = 0, g_renames = 0;
std::atomic<bool> g_title{true};
std::wstring g_last;  // what the rename before this one moved: a second try is not a new rename
// true = this step fails. Every folder, file, write, flush and rename is one step.
bool Hit(bool rename = false) {
    ++g_n;
    if (g_mode == Kill && g_n == g_at) TerminateProcess(GetCurrentProcess(), 77);
    if (g_mode != Full || g_n < g_at || rename) return false;  // a full disk still renames
    SetLastError(ERROR_DISK_FULL);
    return true;
}
// the operation is about to remove its own lock (it shares the file; taking over a dead one does not)
void LockGoes(LPCWSTR p) {
    static bool once = false;
    if (once || g_mode < LockShort) return;
    once = true;
    HANDLE h = CreateFileW(p, g_mode == LockOther ? GENERIC_WRITE : GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { puts("log NOTHING HELD"); return; }
    if (g_mode == LockOther) { DWORD n; WriteFile(h, "4 1", 3, &n, nullptr); SetEndOfFile(h); CloseHandle(h); }
    if (g_mode == LockShort) std::thread([h] { Sleep(700); CloseHandle(h); }).detach();
}
HANDLE Create(LPCWSTR p, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES s, DWORD how, DWORD fl, HANDLE t) {
    if ((access & DELETE) && (share & FILE_SHARE_DELETE)) LockGoes(p);
    if ((access & GENERIC_WRITE) && Hit()) return INVALID_HANDLE_VALUE;
    return CreateFileW(p, access, share, s, how, fl, t);
}
BOOL Write(HANDLE h, LPCVOID d, DWORD n, LPDWORD w, LPOVERLAPPED o) {
    const bool dies = g_n + 1 == g_at;
    if ((g_mode == Full || g_mode == Kill) && dies) { DWORD half = 0; WriteFile(h, d, n / 2, &half, nullptr); }  // half of it still gets there
    if (Hit()) { *w = 0; return FALSE; }
    return WriteFile(h, d, n, w, o);
}
BOOL Flush(HANDLE h) { return Hit() ? FALSE : FlushFileBuffers(h); }
std::wstring FirstFile(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return p;
    WIN32_FIND_DATAW d;
    HANDLE f = FindFirstFileW((p + L"\\*").c_str(), &d);
    std::wstring got;
    do if (d.cFileName[0] != L'.') got = FirstFile(p + L"\\" + d.cFileName); while (got.empty() && FindNextFileW(f, &d));
    FindClose(f);
    return got;
}
void Rename(LPCWSTR a, LPCWSTR b) {
    Hit(true);
    if (g_last == a) return;
    g_last = a;
    if (++g_renames != g_at || g_mode < Short || g_mode > Appear) return;
    // no FILE_SHARE_DELETE: a single file fails with 32, the folder around it with 5
    HANDLE h = CreateFileW(FirstFile(a).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { puts("log NOTHING HELD"); return; }
    if (g_mode == Long) return;
    std::thread([h, to = std::wstring(b)] {
        Sleep(300);
        if (g_mode == Gate) g_title = false;
        if (g_mode == Appear) CreateDirectoryW(to.c_str(), nullptr);
        Sleep(400);
        CloseHandle(h);
    }).detach();
}
// When the held rename failed: the first time, the last but one and the last. How long the whole operation takes is up to the disk.
ULONGLONG g_failed[3] = {};
BOOL Tried(BOOL ok) {
    if (ok || g_mode < Short || g_renames != g_at) return ok;
    const DWORD e = GetLastError();
    g_failed[1] = g_failed[2];
    g_failed[2] = GetTickCount64();
    if (!g_failed[0]) g_failed[0] = g_failed[1] = g_failed[2];
    SetLastError(e);
    return ok;
}
BOOL Move(LPCWSTR a, LPCWSTR b) { Rename(a, b); return Tried(MoveFileW(a, b)); }
BOOL MoveEx(LPCWSTR a, LPCWSTR b, DWORD f) { Rename(a, b); return Tried(MoveFileExW(a, b, f)); }
BOOL Info(HANDLE h, FILE_INFO_BY_HANDLE_CLASS c, LPVOID d, DWORD n) { Hit(true); return SetFileInformationByHandle(h, c, d, n); }
BOOL Mkdir(LPCWSTR p, LPSECURITY_ATTRIBUTES s) { return Hit() ? FALSE : CreateDirectoryW(p, s); }
}  // namespace fault

#undef MoveFile
#define CreateFileW fault::Create
#define WriteFile fault::Write
#define FlushFileBuffers fault::Flush
#define MoveFileW fault::Move
#define MoveFileExW fault::MoveEx
#define CreateDirectoryW fault::Mkdir
#define SetFileInformationByHandle fault::Info
#include "../savecrypt.cpp"
#include "../savetree.cpp"
#include "../savelib.cpp"

static void Log(const char* f, ...) { va_list a; va_start(a, f); fputs("log ", stdout); vprintf(f, a); va_end(a); putchar('\n'); }
int wmain(int argc, wchar_t** argv) {
    if (argc < 6) return 2;
    const std::wstring op = argv[1], lib = argv[2], root = argv[3], mode = argv[4];
    savelib::SetSettleMs(0);
    savelib::SetLog(&Log);
    fault::g_mode = mode == L"full" ? fault::Full : mode == L"kill" ? fault::Kill : mode == L"short" ? fault::Short : mode == L"long" ? fault::Long
                  : mode == L"gate" ? fault::Gate : mode == L"appear" ? fault::Appear : mode == L"lockshort" ? fault::LockShort : mode == L"locklong" ? fault::LockLong
                  : mode == L"lockother" ? fault::LockOther : fault::None;
    const auto gate = +[] { return fault::g_title.load(); };
    const ULONGLONG t0 = GetTickCount64();
    fault::g_at = _wtoi(argv[5]);
    bool ok = false;
    if (op == L"bootstrap") ok = savelib::RunBootstrap(lib, root);
    else if (op == L"backup") ok = savelib::RunBackup(lib, root, "New backup", L"t1", gate);
    else if (op == L"import") ok = savelib::RunLiveImport(lib, root, "My current save", L"t1", true, gate);
    else if (op == L"switch") ok = savelib::RunLiveImport(lib, root, "Full backup", L"t2", true, gate);
    else if (op == L"hold") {
        savelib::Lib l(lib);
        savelib::Lock lock(l);
        printf("held\n");
        fflush(stdout);
        getchar();
        return 0;
    }
    else if (op == L"verify") {  // every slot of the library
        ok = true;
        for (const auto& s : savetree::SubDirs(lib + L"\\slots")) if (s[0] != L'.' && !savelib::VerifySlot(lib, savetree::U8(s))) ok = false;
    } else return 2;
    printf("log renames %d ms %llu plain %d waited %llu, before the last try %llu\n", fault::g_renames, GetTickCount64() - t0, savelib::LastIsPlain() ? 1 : 0,
           fault::g_failed[2] - fault::g_failed[0], fault::g_failed[1] - fault::g_failed[0]);
    if (mode == L"locklong" || mode == L"lockshort") {  // the same game, the next thing the player does
        const std::string first = savelib::LastResult();
        const bool stuck = savelib::StillLocked(), next = savelib::RunBackup(lib, root, "Next backup", L"t9", gate);
        printf("log stuck %d next %d plain %d %s\n", stuck, next, savelib::LastIsPlain() ? 1 : 0, savelib::LastResult());
        savelib::SetLast(first);
    }
    printf("steps %d ok %d %s\n", fault::g_n, ok ? 1 : 0, savelib::LastResult());
    return 0;
}
