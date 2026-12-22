// fault_harness.cpp - the save code with a disk that fills up, or a process that dies, at the n-th thing it writes.
//   fault_harness.exe <bootstrap|backup|import|switch|verify|hold> <library> <save root> <none|full|kill> <n>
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

namespace fault {
enum Mode { None, Full, Kill };
Mode g_mode = None;
int g_at = 0, g_n = 0;
// true = this step fails. Every folder, file, write, flush and rename is one step.
bool Hit(bool rename = false) {
    ++g_n;
    if (g_mode == Kill && g_n == g_at) TerminateProcess(GetCurrentProcess(), 77);
    if (g_mode != Full || g_n < g_at || rename) return false;  // a full disk still renames
    SetLastError(ERROR_DISK_FULL);
    return true;
}
HANDLE Create(LPCWSTR p, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES s, DWORD how, DWORD fl, HANDLE t) {
    if ((access & GENERIC_WRITE) && Hit()) return INVALID_HANDLE_VALUE;
    return CreateFileW(p, access, share, s, how, fl, t);
}
BOOL Write(HANDLE h, LPCVOID d, DWORD n, LPDWORD w, LPOVERLAPPED o) {
    const bool dies = g_n + 1 == g_at;
    if (g_mode != None && dies) { DWORD half = 0; WriteFile(h, d, n / 2, &half, nullptr); }  // half of it still gets there
    if (Hit()) { *w = 0; return FALSE; }
    return WriteFile(h, d, n, w, o);
}
BOOL Flush(HANDLE h) { return Hit() ? FALSE : FlushFileBuffers(h); }
BOOL Move(LPCWSTR a, LPCWSTR b) { Hit(true); return MoveFileW(a, b); }
BOOL MoveEx(LPCWSTR a, LPCWSTR b, DWORD f) { Hit(true); return MoveFileExW(a, b, f); }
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
    fault::g_mode = mode == L"full" ? fault::Full : mode == L"kill" ? fault::Kill : fault::None;
    fault::g_at = _wtoi(argv[5]);
    bool ok = false;
    if (op == L"bootstrap") ok = savelib::RunBootstrap(lib, root);
    else if (op == L"backup") ok = savelib::RunBackup(lib, root, "New backup", L"t1", nullptr);
    else if (op == L"import") ok = savelib::RunLiveImport(lib, root, "My current save", L"t1", true, nullptr);
    else if (op == L"switch") ok = savelib::RunLiveImport(lib, root, "Full backup", L"t2", true, nullptr);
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
    printf("steps %d ok %d %s\n", fault::g_n, ok ? 1 : 0, savelib::LastResult());
    return 0;
}
