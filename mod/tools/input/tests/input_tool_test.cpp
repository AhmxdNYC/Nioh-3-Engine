// input_tool_test.cpp - the Input tool as a whole (../input.cpp) with a stand-in Core, XInput, keyboard and foreground window, and the mods'
// side of it (common/input_link.h). No game; no real key or controller is read or pressed. Built and run by ../build.bat.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdio.h>
#include <atomic>
#include <thread>
#include <vector>
// one moment passes when the test changes the window in front or Ctrl / Shift / Alt: the tool asks for those once in 4 ms
struct Now { bool v; explicit Now(bool b = false) : v(b) {} bool operator=(bool b) { v = b; Sleep(6); return b; } operator bool() const { return v; } };
static Now g_front{true}; static bool g_since[256];
static struct { bool k[256]; struct Ref { bool& b; int vk; bool operator=(bool v) { b = v; if (vk >= VK_SHIFT && vk <= VK_MENU) Sleep(6); return v; } operator bool() const { return b; } };
    Ref operator[](int vk) { return Ref{k[vk], vk}; } } g_down;
static std::atomic<int> g_asked[4], g_inside, g_most, g_keyLooks;
static std::atomic<int> g_conn[4] = {{0}, {1}, {0}, {0}};
static std::atomic<uint32_t> g_btn{0};
static int g_slowMs;
static HWND TestFront() { return g_front ? (HWND)1 : (HWND)2; }
static DWORD WINAPI TestOwner(HWND h, DWORD* pid) { *pid = h == (HWND)1 ? GetCurrentProcessId() : 4; return 1; }
static SHORT WINAPI TestKey(int vk) { ++g_keyLooks; const bool s = g_since[vk & 255]; g_since[vk & 255] = false; return (SHORT)((g_down[vk & 255] ? 0x8000 : 0) | (s ? 1 : 0)); }
static HKL g_layout = (HKL)1;
static HKL WINAPI TestLayout(DWORD) { return g_layout; }
static UINT WINAPI TestPlace(UINT vk, UINT, HKL l) { return vk == '1' ? (l == (HKL)1 ? 0x02 : 0x03) : vk == VK_INSERT ? 0xE052 : vk == VK_PAUSE ? 0xE11D : 0; }
static DWORD g_modThread;                 // the thread of the mods that ask
static std::atomic<int> g_modsEmpty;  // ... and how often it had to ask an empty slot
static DWORD WINAPI TestXInput(DWORD i, void* st) {
    if (GetCurrentThreadId() == g_modThread && !g_conn[i]) ++g_modsEmpty;
    const int in = ++g_inside;
    if (in > g_most) g_most = in;
    ++g_asked[i];
    if (g_slowMs) Sleep((DWORD)g_slowMs);
    --g_inside;
    if (!g_conn[i]) return ERROR_DEVICE_NOT_CONNECTED;
    const uint32_t b = g_btn;
    memset(st, 0, 16);
    ((uint32_t*)st)[0] = b;                  // packet and buttons always belong together
    ((uint16_t*)st)[2] = (uint16_t)b;
    return 0;
}
static const struct Nioh3CoreApi* TestCore(uint32_t want);
static HMODULE TestLoad(const char*) { return (HMODULE)1; }
static HMODULE TestModule(const wchar_t* n) { return n && !wcscmp(n, L"Core.dll") ? (HMODULE)2 : ::GetModuleHandleW(n); }
static FARPROC WINAPI TestProc(HMODULE h, const char* n) {
    if (h == (HMODULE)1) return !strcmp(n, "XInputGetState") ? (FARPROC)(void*)TestXInput : nullptr;
    if (h == (HMODULE)2) return !strcmp(n, "Nioh3Core_GetApi") ? (FARPROC)(void*)TestCore : nullptr;
    return ::GetProcAddress(h, n);
}
#define GetForegroundWindow TestFront
#define GetWindowThreadProcessId TestOwner
#define GetAsyncKeyState TestKey
#define GetKeyboardLayout TestLayout
#define MapVirtualKeyExW TestPlace
#define LoadLibraryA TestLoad
#define GetModuleHandleW TestModule
#define GetProcAddress TestProc
#include "../input.cpp"
#include "../../../common/input_link.h"

static uint16_t B(const uint8_t* st) { return (uint16_t)(st[4] | st[5] << 8); }
static int g_fail, g_checks;
#define CHECK(c) do { ++g_checks; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static std::string g_log;
static bool Said(const char* s) { return g_log.find(s) != std::string::npos; }
static void CLog(const char*, int, const char* fmt, ...) { char m[600]; va_list a; va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a); g_log += m; g_log += "\n"; }
static const N3InputApi* g_pub;
static int CPub(const char* n, uint32_t v, const void* t, uint32_t size, const char* who) {
    CHECK(!strcmp(n, "input") && v == N3_INPUT_VERSION && size == sizeof(N3InputApi) && !strcmp(who, "Input"));
    g_pub = (const N3InputApi*)t;
    return 1;
}
static wchar_t g_dir[MAX_PATH], g_ini[MAX_PATH];
static N3ModuleInfo g_row = {};
static int32_t MCount() { return 1; }
static const N3ModuleInfo* MGet(int32_t i, uint32_t need) { return i == 0 && need <= sizeof g_row ? &g_row : nullptr; }
static const N3ModulesApi g_mods = {N3_SVC_HDR(N3ModulesApi, N3_MODULES_VERSION), MCount, MGet};
static bool g_there;  // the tool answers svc_get
static const void* CGet(const char* n, uint32_t v, uint32_t* size) {
    const void* t = !strcmp(n, N3_MODULES_SVC) ? (const void*)&g_mods : !strcmp(n, N3_INPUT_SVC) && g_there ? (const void*)g_pub : nullptr;
    if (!t || ((const N3SvcHeader*)t)->version < v) return nullptr;
    if (size) *size = ((const N3SvcHeader*)t)->size;
    return t;
}
static Nioh3CoreApi g_coreApi = {};
static const Nioh3CoreApi* TestCore(uint32_t) { return &g_coreApi; }
static int64_t g_features = N3CTX_EF_NONE;  // the menu's "Controller features" switch as it publishes it
static int64_t CCtx(const char* k, int64_t def) { return !strcmp(k, N3CTX_EF_CTLFEAT) && g_features != N3CTX_EF_NONE ? g_features : def; }
static void Text(const wchar_t* path, const char* s) { FILE* f = _wfopen(path, L"wb"); fputs(s, f); fclose(f); }
static int Asked() { return g_asked[0] + g_asked[1] + g_asked[2] + g_asked[3]; }
static void Ini(const char* s) { Sleep(20); Text(g_ini, s); Sleep(1050); }  // the tool looks at the file once a second

static int Done(const wchar_t* man) {
    DeleteFileW(g_ini); DeleteFileW(man); RemoveDirectoryW(g_dir);
    printf("input_tool_test: %d checks, %d failed\n", g_checks, g_fail);
    if (g_fail) printf("%s", g_log.c_str());
    return g_fail != 0;
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "off")) g_features = 0;  // read once per start
    GetTempPathW(MAX_PATH, g_dir);
    wsprintfW(g_dir + wcslen(g_dir), L"n3input_%lu\\", GetCurrentProcessId());
    CreateDirectoryW(g_dir, nullptr);
    wsprintfW(g_ini, L"%sX.ini", g_dir);
    const std::wstring man = std::wstring(g_dir) + L"manifest.ini";
    Text(man.c_str(), "[Mod]\nName=Cam\nDll=Cam.dll\n[Hotkey]\nKind=key\nLabel=Shot\nSection=S\nKey=ShotKey\nDefault=0\n"
                      "[Hotkey]\nKind=key\nLabel=Boss\nSection=S\nKey=BossKey\nDefault=49\nWhen=S.On\nShift=S.NeedShift\n"
                      "[Hotkey]\nKind=padmask\nLabel=Gate\nSection=S\nKey=Mask\nDefault=4096\n");
    g_row.size = sizeof g_row; g_row.name = "Cam"; g_row.folder = g_dir; g_row.ini = g_ini;
    g_coreApi.version = 4; g_coreApi.size = sizeof g_coreApi; g_coreApi.log = CLog; g_coreApi.svc_publish = CPub; g_coreApi.svc_get = CGet; g_coreApi.ctx_get = CCtx;

    // the mods' side without the tool: nothing down, one reason
    SmPadPoll mine;
    SmPadPollInit(&mine);
    g_btn = 0x1000;
    CHECK(!N3PadRead(&mine, N3IN_PAD_SHARED) && !mine.ok[0] && !mine.ok[1] && Asked() == 0);
    const char* why = N3InputWhy();
    CHECK(why && strstr(why, "Input tool is missing") && !N3InputWhy());
    CHECK(Nioh3Mod_Init(&g_coreApi) == 7 && g_pub && Said("published"));
    g_there = true;
    Sleep(1050);
    if (!g_features) {  // Controller features off: no controller is read, whoever asks; shortcuts work
        N3InputPads q = {};
        q.size = sizeof q;
        CHECK(!N3PadRead(&mine, N3IN_PAD_SHARED) && !mine.ok[1] && g_pub->pad(N3IN_PAD_NOW, &q) == -1 && !q.connected && Asked() == 0 && !N3InputWhy());
        Text(g_ini, "[S]\nShotKey=F7\n");
        const int32_t id = g_pub->bind("Cam", "S", "ShotKey");
        g_pub->pressed(id); g_down[VK_F7] = true;
        CHECK(id > 0 && g_pub->pressed(id) == 1);
        return Done(man.c_str());
    }

    if (argc > 1 && !strcmp(argv[1], "search")) {  // empty slots are asked on the tool's own thread, never on the mods' one
        g_search.watch = [](padsearch::Search*) { return true; };
        g_modThread = GetCurrentThreadId();
        auto until = [&](int slot, int there, DWORD max) {
            const DWORD t = GetTickCount();
            do { N3PadRead(&mine, N3IN_PAD_SHARED); Sleep(8); } while ((mine.ok[slot] != 0) != (there != 0) && GetTickCount() - t < max);
            return (mine.ok[slot] != 0) == (there != 0);
        };
        CHECK(N3PadRead(&mine, N3IN_PAD_SHARED) && mine.ok[1] && Asked() == 4);  // the first reading asks all four itself
        g_modsEmpty = 0;
        CHECK(until(1, 0, 3000) == false && g_modsEmpty == 0);                   // 3 s with a pad
        g_conn[1] = 0; CHECK(until(1, 0, 100)); CHECK(g_modsEmpty == 1);           // unplugged: the reading that failed
        g_modsEmpty = 0; CHECK(until(2, 1, 2500) == false && g_modsEmpty == 0);  // none at all
        g_conn[3] = 1; CHECK(until(3, 1, 2000) && B(mine.st[3]) == 0x1000);        // without a device report
        g_conn[0] = 1; g_search.DeviceChanged(); CHECK(until(0, 1, 2000) && mine.ok[3] && g_modsEmpty == 0);  // a second one, reported
        return Done(man.c_str());
    }
    g_search.watch = [](padsearch::Search*) { return false; };  // no device reports: the mods' thread asks, every 2 s

    // pads
    CHECK(N3PadRead(&mine, N3IN_PAD_SHARED) && mine.ok[1] && !mine.ok[0] && B(mine.st[1]) == 0x1000 && Asked() == 4);
    N3InputPads p = {};
    p.size = sizeof p;
    CHECK(g_pub->pad(N3IN_PAD_NOW, &p) == 1 && p.connected == 2 && p.pad[1].buttons == 0x1000 && Asked() == 8);
    const uint32_t first = p.reading;
    CHECK(g_pub->pad(N3IN_PAD_SHARED, &p) == 1 && p.reading == first && Asked() == 8);  // a second mod in the same frame
    Sleep(10);
    g_btn = 0;
    CHECK(g_pub->pad(N3IN_PAD_SHARED, &p) == 1 && p.reading == first + 1 && !p.pad[1].buttons && Asked() == 9);  // empty slots only every 2 s
    g_btn = 0x2000;
    Sleep(10); N3PadTick(&mine, 7); CHECK(B(mine.st[1]) == 0x2000);
    Sleep(10); g_btn = 0; N3PadTick(&mine, 7); CHECK(B(mine.st[1]) == 0x2000);  // one state per tick of the caller
    N3PadTick(&mine, 8); CHECK(B(mine.st[1]) == 0);
    struct { uint32_t size, connected; uint32_t after; } old = {8, 0, 0xABCD};  // a caller with a shorter struct
    CHECK(g_pub->pad(N3IN_PAD_SHARED, (N3InputPads*)&old) == 1 && old.connected == 2 && old.after == 0xABCD && old.size == 8);
    CHECK(g_pub->pad(0, nullptr) == -1);
    // many threads: XInput is asked by one at a time, no torn state, and while one reads the others do not queue up behind it
    g_slowMs = 1;
    g_most = 0;
    std::atomic<int> torn{0}, slow{0};
    std::vector<std::thread> ts;
    for (int t = 0; t < 6; ++t) ts.emplace_back([&, t] {
        for (int i = 0; i < 300; ++i) {
            N3InputPads q = {};
            q.size = sizeof q;
            g_btn = (uint32_t)(i * 7 + t) & 0xF3FF;
            const uint64_t t0 = Us();
            g_pub->pad(t == 0 && i % 10 == 0 ? N3IN_PAD_NOW : N3IN_PAD_SHARED, &q);
            if (Us() - t0 > 100000) ++slow;
            if (q.connected != 2 || (uint16_t)q.pad[1].packet != q.pad[1].buttons || !q.reading) ++torn;
            if (i % 8 == 0) Sleep(1);
        }
    });
    for (auto& t : ts) t.join();
    CHECK(torn == 0 && g_most == 1 && slow < 20);
    g_slowMs = 0;

    // shortcuts
    CHECK(g_pub->bind("Cam", "S", "Nope") == 0 && Said("[S] Nope of Cam refused: not declared"));
    CHECK(g_pub->bind("Cam", "S", "Mask") == 0 && g_pub->bind("Other", "S", "ShotKey") == 0 && Said("no such mod") && g_pub->bind(nullptr, "S", "x") == 0);
    const int32_t shot = g_pub->bind("Cam", "S", "ShotKey"), boss = g_pub->bind("Cam", "S", "BossKey");
    CHECK(shot > 0 && boss > 0 && shot != boss && g_pub->bind("Cam", "s", "shotkey") == shot);
    CHECK(Said("INPUT: Cam, Shot: off") && Said("INPUT: Cam, Boss: Shift+1"));
    auto tap = [&](int vk, int32_t id) { const uint32_t n = g_pub->pressed(id); g_down[vk] = true; const uint32_t m = g_pub->pressed(id); g_down[vk] = false; g_pub->pressed(id); return m - n; };
    g_keyLooks = 0;
    CHECK(tap(VK_F7, shot) == 0 && g_keyLooks == 0);   // off by default: the key is not even looked at
    CHECK(tap('1', boss) == 0);
    g_down[VK_SHIFT] = true; CHECK(tap('1', boss) == 1 && tap('1', boss) == 1); g_down[VK_SHIFT] = false;
    Ini("[S]\nShotKey=F7\nNeedShift=0\n");
    CHECK(tap(VK_F7, shot) == 1 && tap('1', boss) == 1 && g_pub->pressed(shot) == 1);
    g_front = false; g_keyLooks = 0;
    CHECK(tap(VK_F7, shot) == 0 && g_keyLooks == 0);   // another program is in front: not looked at
    g_down[VK_F7] = true; g_pub->pressed(shot); g_front = true;
    CHECK(g_pub->pressed(shot) == 1); g_down[VK_F7] = false; g_pub->pressed(shot);  // pressed there, still down here: no press
    CHECK(tap(VK_F7, shot) == 1);
    g_down[VK_F8] = true; Ini("[S]\nShotKey=F8\nOn=0\n");
    CHECK(g_pub->pressed(shot) == 2 && g_pub->pressed(shot) == 2); g_down[VK_F8] = false; g_pub->pressed(shot);  // moved to a key that is down
    CHECK(tap(VK_F8, shot) == 1 && tap(VK_F7, shot) == 0);
    g_down[VK_SHIFT] = true; CHECK(tap('1', boss) == 0); g_down[VK_SHIFT] = false;  // When=
    // what the game gets of the keyboard
    auto game = [&](int key) { uint8_t k[256] = {}; k[0x2A] = k[0x11] = 0x80; k[key] = 0x80; const int n = g_pub->hide_taken(k, 256); CHECK(k[0x2A] && k[0x11]);
        const bool got = k[key] != 0; uint8_t up[256] = {}; g_pub->hide_taken(up, 256); CHECK(n == (got ? 0 : 1)); return got; };
    g_pub->pressed(boss); CHECK(game(0x02));                       // When= off: the game's
    Ini("[S]\nShotKey=49\n"); CHECK(game(0x02));                   // nobody asked for a second
    g_pub->pressed(boss); g_pub->pressed(shot); CHECK(!game(0x02) && game(0x03));
    g_layout = (HKL)2; Sleep(6); g_pub->pressed(boss); CHECK(game(0x02) && !game(0x03)); g_layout = (HKL)1;  // another keyboard language
    g_front = false; g_pub->pressed(boss); CHECK(game(0x02)); g_front = true;
    g_pub->pressed(boss); CHECK(!game(0x02));
    Ini("[S]\nShotKey=49\nNeedShift=0\n"); g_pub->pressed(boss); g_pub->pressed(shot); CHECK(game(0x02));  // plain keys stay the game's too
    { uint8_t k[8] = {}; CHECK(g_pub->hide_taken(nullptr, 256) == 0 && g_pub->hide_taken(k, 8) == 0); }
    CHECK(DikOf(VK_INSERT, g_layout) == 0xD2 && DikOf(VK_PAUSE, g_layout) == 0 && DikOf('Q', g_layout) == 0);
    // one key for two shortcuts, and taps between two looks
    Ini("[S]\nShotKey=49\nNeedShift=0\n");
    g_pub->pressed(shot); g_pub->pressed(boss);
    CHECK(Said("1 (Cam, Boss) and 1 (Cam, Shot) share a key: one press does both") || Said("1 (Cam, Shot) and 1 (Cam, Boss) share a key: one press does both"));
    uint32_t a0 = g_pub->pressed(shot), b0 = g_pub->pressed(boss);
    g_down['1'] = g_since['1'] = true; CHECK(g_pub->pressed(shot) == a0 + 1 && g_pub->pressed(boss) == b0 + 1);
    g_down['1'] = false; CHECK(g_pub->pressed(boss) == b0 + 1 && g_pub->pressed(shot) == a0 + 1);
    g_since['1'] = true; CHECK(g_pub->pressed(boss) == b0 + 2 && g_pub->pressed(shot) == a0 + 2);
    g_front = false; g_since['1'] = true; g_pub->pressed(boss); g_pub->pressed(shot); g_front = true;
    CHECK(g_pub->pressed(boss) == b0 + 2 && g_pub->pressed(shot) == a0 + 2);  // tapped in another program
    Ini("[S]\nShotKey=49\n");  // Shift needed: Shift+1 tapped and over counts; 1 pressed just after Shift was let go does not
    g_down[VK_SHIFT] = true; b0 = g_pub->pressed(boss); g_down[VK_SHIFT] = false; g_since['1'] = true; CHECK(g_pub->pressed(boss) == b0 + 1);
    g_down[VK_SHIFT] = true; g_pub->pressed(boss); g_down[VK_SHIFT] = false; g_down['1'] = g_since['1'] = true; CHECK(g_pub->pressed(boss) == b0 + 1);
    g_down['1'] = false; g_pub->pressed(boss);
    // many shortcuts in one frame: the window and Shift are asked once
    Sleep(6); g_keyLooks = 0; for (int i = 0; i < 6; ++i) g_pub->pressed(boss);
    CHECK(g_keyLooks <= 8);
    Ini("[S]\nShotKey=49\nNeedShift=0\n");
    // state(), and the mods' N3Key
    N3Key mk = {}, mk2 = {};
    CHECK(N3KeyState(&mk) == 0 && N3KeyPressed(&mk, "Cam", "S", "BossKey") == 0 && N3KeyPressed(&mk2, "Cam", "S", "BossKey") == 0 && mk.id == boss);
    CHECK(N3KeyState(&mk) == ('1' << 8));
    g_down['1'] = g_down[VK_MENU] = true;
    CHECK(N3KeyPressed(&mk, "Cam", "S", "BossKey") == 1 && N3KeyPressed(&mk, "Cam", "S", "BossKey") == 0 && N3KeyPressed(&mk2, "Cam", "S", "BossKey") == 1);
    CHECK(N3KeyState(&mk) == (('1' << 8) | N3IN_KEY_DOWN | N3IN_KEY_ALT));
    g_front = false; CHECK(N3KeyState(&mk) == ('1' << 8)); g_front = true;
    g_down['1'] = g_down[VK_MENU] = false;
    Ini("[S]\nShotKey=49\n");  // Shift needed again
    g_down['1'] = true; CHECK(N3KeyState(&mk) == ('1' << 8)); g_down[VK_SHIFT] = true; CHECK(N3KeyState(&mk) == (('1' << 8) | N3IN_KEY_DOWN | N3IN_KEY_SHIFT));
    g_down['1'] = g_down[VK_SHIFT] = false;
    Ini("[S]\nOn=0\n"); CHECK(N3KeyState(&mk) == 0 && g_pub->state(0) == 0 && g_pub->state(99) == 0);
    N3Key no = {}; CHECK(N3KeyPressed(&no, "Cam", "S", "Nope") == 0 && N3KeyState(&no) == 0);
    Ini("[S]\nShotKey=Hyper\n");
    CHECK(tap(VK_F8, shot) == 0 && Said("ShotKey = Hyper: no such key"));
    CHECK(g_pub->pressed(0) == 0 && g_pub->pressed(-3) == 0 && g_pub->pressed(99) == 0);
    CHECK(!N3InputWhy());

    // the mod menu's own look at a mod that is off: a count of its own, and a press handed on once
    CHECK(g_pub->watch("Cam", "S", nullptr) == 0 && g_pub->watch(nullptr, nullptr, nullptr) == 0 && g_pub->watch("Cam", "S", "Nope") == 0);
    CHECK(g_pub->watch("Cam", nullptr, nullptr) == 0 && Said("[ModKeys] Cam of Cam refused: it cannot be switched while the game runs"));
    Ini("[S]\nShotKey=F7\n");
    const int32_t ws = g_pub->watch("Cam", "S", "ShotKey"), wb = g_pub->watch("Cam", "S", "BossKey");
    CHECK(ws > 0 && ws != shot && g_pub->watch("Cam", "s", "shotkey") == ws);
    a0 = g_pub->pressed(shot); Sleep(1050);
    CHECK(tap(VK_F7, ws) == 1 && g_pub->pressed(shot) == a0);             // off: the mod did not look, and finds nothing later
    N3Key later = {};
    CHECK(g_pub->give(ws) == 1 && N3KeyPressed(&later, "Cam", "S", "ShotKey") == 1 && N3KeyPressed(&later, "Cam", "S", "ShotKey") == 0);  // its first look ever
    CHECK(g_pub->give(ws) == 1 && N3KeyPressed(&later, "Cam", "S", "ShotKey") == 1 && N3KeyPressed(&later, "Cam", "S", "ShotKey") == 0);  // it had asked before
    CHECK(g_pub->give(ws) == 1); Sleep(3050); CHECK(N3KeyPressed(&later, "Cam", "S", "ShotKey") == 0);                                   // too late
    CHECK(g_pub->give(shot) == 0 && g_pub->give(0) == 0 && g_pub->give(99) == 0);
    g_down[VK_SHIFT] = true; CHECK(tap('1', wb) == 1); g_down[VK_SHIFT] = false;
    g_pub->pressed(wb); Sleep(1050); g_pub->pressed(wb); CHECK(game(0x02));   // not LiveToggle: Shift+1 stays the game's
    Text(man.c_str(), "[Mod]\nName=Cam\nDll=Cam.dll\nLiveToggle=1\n");
    wchar_t eng[MAX_PATH]; GetModuleFileNameW(nullptr, eng, MAX_PATH); wcscpy(wcsrchr(eng, L'\\') + 1, L"Nioh3Engine.ini");
    DeleteFileW(eng);
    const int32_t own = g_pub->watch("Cam", nullptr, nullptr);
    CHECK(own > 0 && tap(VK_F9, own) == 0 && g_pub->give(own) == 0);          // no key at first
    Text(eng, "[Mods]\nCam=0\n[ModKeys]\nCam=Shift+F9\n"); Sleep(1050);
    CHECK(tap(VK_F9, own) == 0);
    g_down[VK_SHIFT] = true; CHECK(tap(VK_F9, own) == 1); g_down[VK_SHIFT] = false;
    g_front = false; g_down[VK_SHIFT] = true; CHECK(tap(VK_F9, own) == 0); g_down[VK_SHIFT] = false; g_front = true;
    DeleteFileW(eng);

    return Done(man.c_str());
}
