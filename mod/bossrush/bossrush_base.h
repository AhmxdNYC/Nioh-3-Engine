// bossrush_base.h - Boss Rush's own basics (Nioh3BossRush.dll): its folder, ini and data files, the menu colours, toasts, the Core
// table and its [Mods] BossRush flag. Same names the Boss Rush code used inside Boss Rematch (Ms, IniInt, IniPath, DataPath, ReadText,
// ToastF, cWhite ...), now Boss Rush's own: nothing here reaches into another mod.
// Included by bossrush.cpp inside namespace bossrush (after mod_base.h, which owns Log and g_dir).
constexpr uint32_t cWhite = 0xFFFFFF, cGray = 0xB4B4B4, cDim = 0x7A7A7A, cGreen = 0x6CFF6C, cYellow = 0x40E6FF, cOrange = 0x3C8CFF,
                   cCyan = 0xFFE08C, cRed = 0x5050FF;  // 0xBBGGRR (GDI COLORREF), Boss Rematch's menu colours
#define BRUSH_VERSION "1.5.6"  // the version shown on the tab's title row (unchanged from when Boss Rematch drew it)
ULONGLONG Ms() { return GetTickCount64(); }

const Nioh3CoreApi* g_core = nullptr;      // v4 when the loader has it (tools); NULL = an old loader (no tools: the run cannot start)
volatile long* g_on = nullptr;             // [Mods] BossRush (Core v3 flag); NULL = always on
bool On() { return !g_on || *g_on != 0; }

wchar_t g_wdir[MAX_PATH] = L"";   // this DLL's folder, with a trailing backslash (Mods\BossRush\)
wchar_t g_wroot[MAX_PATH] = L"";  // the game folder, with a trailing backslash
wchar_t g_ini[MAX_PATH] = L"";    // Mods\BossRush\Nioh3BossRush.ini
void BaseInitPaths(HMODULE self) {
    wchar_t p[MAX_PATH];
    DWORD n = GetModuleFileNameW(self, p, MAX_PATH);
    if (n && n < MAX_PATH) { if (wchar_t* s = wcsrchr(p, L'\\')) s[1] = 0; wcscpy_s(g_wdir, p); }
    n = GetModuleFileNameW(nullptr, p, MAX_PATH);
    if (n && n < MAX_PATH) { if (wchar_t* s = wcsrchr(p, L'\\')) s[1] = 0; wcscpy_s(g_wroot, p); }
    swprintf(g_ini, MAX_PATH, L"%sNioh3BossRush.ini", g_wdir);
}
const wchar_t* IniPath() { return g_ini; }
std::wstring DataPath(const wchar_t* name) { return std::wstring(g_wdir) + name; }
int IniInt(const wchar_t* sec, const wchar_t* key, int def) { return (int)GetPrivateProfileIntW(sec, key, def, g_ini); }
bool FileThere(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
bool ReadText(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = GetFileSizeEx(h, &sz) && sz.QuadPart >= 0 && sz.QuadPart < (16ll << 20);
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        ok = out.empty() || (ReadFile(h, &out[0], (DWORD)out.size(), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}
bool WriteTextAtomic(const std::wstring& path, const std::string& text) {  // the complete file or the old one: temp + atomic replace
    const std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const bool ok = text.empty() || (WriteFile(h, text.data(), (DWORD)text.size(), &wrote, nullptr) && wrote == text.size());
    CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}

// ---- toasts: the tab's toast line (page snapshot) and, with the menu closed, the overlay's in-run line (bossrush_tools.h) ----
SRWLOCK g_toastLock = SRWLOCK_INIT;
char g_toast[160] = "";
uint32_t g_toastColor = cWhite;
ULONGLONG g_toastUntil = 0;
void ToastOverlay(const char* text, uint32_t color, int ms);  // bossrush_tools.h
void ToastF(uint32_t color, ULONGLONG ms, const char* fmt, ...) {
    char b[160];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    AcquireSRWLockExclusive(&g_toastLock);
    snprintf(g_toast, sizeof g_toast, "%s", b);
    g_toastColor = color;
    g_toastUntil = Ms() + ms;
    ReleaseSRWLockExclusive(&g_toastLock);
    ToastOverlay(b, color, (int)ms);
    Log("BossRush: toast: %s", b);
}
bool Toast(char* buf, size_t n, uint32_t& color) {
    bool on = false;
    AcquireSRWLockShared(&g_toastLock);
    if (g_toast[0] && Ms() < g_toastUntil) { snprintf(buf, n, "%s", g_toast); color = g_toastColor; on = true; }
    ReleaseSRWLockShared(&g_toastLock);
    return on;
}
