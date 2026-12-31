// testkit_harness.cpp - the real Nioh3TestKit.dll against a made-up game image and made-up services. Not a game test.
//   testkit_harness.exe CASE DLL [DUMP]     run by run_testkit_harness.py, one process and one folder per case
// The image has the DLC2 layout, every byte pattern of rvas_gen.h once, the six KERNEL32 imports of the save guard and the pad import.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../../common/writer_calls.h"
#include "../../../n3engine/src/core_api.h"
#include "../../../shared/abi/gamestate_abi.h"
#include "../../../shared/abi/menustate_abi.h"
#include "../../../shared/abi/probe_abi.h"
#include "../../../shared/ef_ctx_keys.h"
#include "../rvas_gen.h"

namespace rvas = gamerva::rvas;
static int g_fail = 0;
#define CHECK(c, ...)                                   \
    do {                                                \
        if (!(c)) {                                     \
            ++g_fail;                                   \
            printf("FAIL line %d: ", __LINE__);         \
            printf(__VA_ARGS__);                        \
            printf("\n");                               \
        }                                               \
    } while (0)

static std::string g_case;
static bool Is(const char* n) { return g_case == n; }
static bool OnDump() { return Is("dump") || Is("dump202") || Is("dump202-moved"); }

// ---- the image ---------------------------------------------------------------------------------------------------------------
static uint8_t* g_img = nullptr;
static uint32_t g_at[rvas::kCount];  // where each address is in this image
constexpr uint32_t kText = 0x1000, kTextLen = 0x8000, kData = 0x9000, kSize = 0x20000;
constexpr uint32_t kRollFn = kText + 0x7300, kRestoreFn = kText + 0x7380;  // the game's functions in common/writer_calls.h
constexpr uint32_t kMore[3] = {kText + 0x710F, kText + 0x7128, kText + 0x7140};  // calls of the rolling backup (2; the first at offset 15, as in the game) and of the restore menu
static uint32_t At(uint32_t rva) {
    for (int i = 0; i < rvas::kCount; ++i)
        if (rvas::kDefs[i].rva == rva) return g_at[i];
    CHECK(false, "no table entry %X", rva);
    return 0;
}
static void Rel32(uint32_t at, uint32_t target, uint32_t end) {
    const int32_t d = (int32_t)(target - end);
    memcpy(g_img + at, &d, 4);
}
static void Call(uint32_t site, uint32_t callee) { Rel32(At(site) + 1, At(callee), At(site) + 5); }
static void Head(uint32_t rva, const std::vector<uint8_t>& b) { memcpy(g_img + At(rva), b.data(), b.size()); }
static void SetPtr(uint32_t rva, const void* v) { memcpy(g_img + At(rva), &v, 8); }

static uint8_t g_gameMain[0x1000], g_playerTab[0x2000], g_player[0x1000], g_ftSeq[0x200], g_missionMgr[0x100], g_missionData[0x100];
static volatile LONG g_realPad = 0;  // calls that reached the real pad API

static void** g_padSlot = nullptr;
static void** g_iat[6] = {};
static const char* const kApis[6] = {"CreateFileW", "MoveFileExW", "MoveFileW", "DeleteFileW", "CopyFileW", "SetFileAttributesW"};

static void Imports(IMAGE_NT_HEADERS64* nt) {
    uint8_t* p = g_img + 0x10000;
    auto desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(p);
    uint32_t at = 0x10100;
    auto add = [&](int d, const char* dll, const char* const* names, int n, void*** slots) {
        strcpy_s((char*)g_img + at, 32, dll);
        desc[d].Name = at;
        at += 0x20;
        desc[d].OriginalFirstThunk = at;
        desc[d].FirstThunk = at + 0x80;
        auto ilt = reinterpret_cast<uint64_t*>(g_img + at);
        auto iat = reinterpret_cast<void**>(g_img + at + 0x80);
        uint32_t nm = at + 0x100;
        HMODULE m = LoadLibraryA(dll);
        for (int i = 0; i < n; ++i, nm += 0x20) {
            strcpy_s((char*)g_img + nm + 2, 30, names[i]);
            ilt[i] = nm;
            iat[i] = m ? (void*)GetProcAddress(m, names[i]) : nullptr;
            CHECK(iat[i], "%s!%s", dll, names[i]);
            slots[i] = &iat[i];
        }
        at = nm + 0x20;
    };
    add(0, "KERNEL32.dll", kApis, 6, g_iat);
    static const char* const pad[1] = {"XInputGetState"};
    add(1, "XINPUT1_4.dll", pad, 1, &g_padSlot);
    auto& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    dd.VirtualAddress = 0x10000;
    dd.Size = 60;
}

static void MakeImage() {
    g_img = (uint8_t*)VirtualAlloc(nullptr, kSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(g_img);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_img + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->FileHeader.TimeDateStamp = 0x6B223E95u + 0x200000u;  // a newer game version than the mods know
    nt->OptionalHeader.SizeOfImage = kSize;
    auto sh = IMAGE_FIRST_SECTION(nt);
    memcpy(sh->Name, ".text", 5);
    sh->VirtualAddress = kText;
    sh->Misc.VirtualSize = kTextLen;
    sh->Characteristics = IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
    memset(g_img + kText, 0xCC, kTextLen);
    for (int i = 0; i < rvas::kCount; ++i) {
        const rvas::Def& d = rvas::kDefs[i];
        const uint32_t hit = kText + 0x40 + (uint32_t)i * 0x100;
        uint32_t n = 0;
        for (const char* c = d.pattern; *c; c += c[2] ? 3 : 2) g_img[hit + n++] = c[0] == '?' ? 0 : (uint8_t)strtoul(std::string(c, 2).c_str(), nullptr, 16);
        g_at[i] = hit + d.offset;
        if (d.kind == rvas::kGlobal) {
            g_at[i] = kData + (uint32_t)i * 0x200;
            Rel32(hit + d.offset + d.dispOff, g_at[i] - d.addend, hit + d.offset + d.insnLen);
        }
    }
    Call(0x5B6F37, 0x5B7BB4);
    const auto code = [](uint32_t at, const char* pattern) {
        for (const char* c = pattern; *c; c += c[2] ? 3 : 2) g_img[at++] = c[0] == '?' ? 0 : (uint8_t)strtoul(std::string(c, 2).c_str(), nullptr, 16);
    };
    code(At(0x1FD9A48), WC_WRITER_3);
    code(kRollFn, WC_ROLL_FN);
    code(kRestoreFn, WC_RESTORE_FN);
    Call(0x1FDF2D0, 0x1FD9A48);
    Call(0x1FDF62A, 0x1FD9A48);
    Call(0x436758, 0x436CF8);
    for (int i = 0; i < 3; ++i) code(kMore[i], i < 2 ? WC_ROLL_CALL : WC_RESTORE_CALL), Rel32(kMore[i] + 1, i < 2 ? kRollFn : kRestoreFn, kMore[i] + 5);
    if (Is("new-writer")) g_img[kText + 0x7200] = 0xE8, Rel32(kText + 0x7201, At(0x1FD9A48), kText + 0x7205);  // a save writer nobody knows
    Rel32(At(0x22395AC) + 10, At(0x4757470), At(0x22395AC) + 14);
    Head(0x2239600, {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x4C});
    Head(0x909218, {0x4C, 0x8B, 0x49, 0x08, 0x49, 0xB8, 0x25, 0x23, 0x22, 0x84, 0xE4, 0x9C, 0xF2, 0xCB, 0x33, 0xC9});
    Head(0x702B64, {0x89, 0x54, 0x24, 0x10, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B, 0x59, 0x08, 0x44, 0x8B, 0xD2});
    // a player standing in the field: nothing loads, no warp, no request waits
    SetPtr(0x4759910, g_gameMain);
    SetPtr(0x4745348, g_playerTab);
    void* pl = g_player;
    memcpy(g_playerTab + 0x1360, &pl, 8);
    SetPtr(0x4757470, g_ftSeq);
    SetPtr(0x47514D0, g_missionMgr);
    void* md = g_missionData;
    memcpy(g_missionMgr + 8, &md, 8);
    Imports(nt);
}

static void DumpImage(const char* path) {  // the decrypted game (3.00.02 or 2.02), as mapped (raw offset = RVA)
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    const DWORD n = GetFileSize(h, nullptr);
    g_img = (uint8_t*)VirtualAlloc(nullptr, n + 0x100000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    DWORD got = 0;
    CHECK(h != INVALID_HANDLE_VALUE && g_img && ReadFile(h, g_img, n, &got, nullptr) && got == n, "cannot read the dump");
    CloseHandle(h);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_img + reinterpret_cast<IMAGE_DOS_HEADER*>(g_img)->e_lfanew);
    const uint32_t imp = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(g_img + imp); d->Name; ++d) {
        const char* dll = (const char*)(g_img + d->Name);
        const bool k32 = !_stricmp(dll, "KERNEL32.dll"), pad = !_strnicmp(dll, "xinput", 6);
        if (!k32 && !pad) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA64*>(g_img + d->OriginalFirstThunk);
        auto iat = reinterpret_cast<void**>(g_img + d->FirstThunk);
        for (int i = 0; names[i].u1.AddressOfData; ++i) {
            const ULONGLONG e = names[i].u1.AddressOfData;
            if (pad) {
                if (!IMAGE_SNAP_BY_ORDINAL64(e) ? strcmp((const char*)(g_img + e + 2), "XInputGetState") != 0 : IMAGE_ORDINAL64(e) != 2) continue;
                iat[i] = (void*)GetProcAddress(LoadLibraryA("xinput1_4.dll"), "XInputGetState");
                g_padSlot = &iat[i];
            } else if (!IMAGE_SNAP_BY_ORDINAL64(e)) {
                for (int a = 0; a < 6; ++a)
                    if (!strcmp((const char*)(g_img + e + 2), kApis[a])) iat[i] = (void*)GetProcAddress(GetModuleHandleA("kernel32"), kApis[a]), g_iat[a] = &iat[i];
            }
        }
    }
    CHECK(g_padSlot && g_iat[0] && g_iat[5], "the dump's imports");
}

// ---- services and Core -------------------------------------------------------------------------------------------------------
static SRWLOCK g_lock = SRWLOCK_INIT;
static std::string g_feedText;
static int32_t g_reason = N3GS_REASON_NONE;
static volatile LONG g_gsRefs = 0, g_writeRefs = 0, g_winMode = 0, g_ticksAdded = 0, g_claims = 0;
static int32_t GsGet(N3GameState* o) {
    N3GameState s = {};
    s.size = o->size;
    s.reason = g_gsRefs > 0 ? g_reason : N3GS_REASON_UNKNOWN;
    memcpy(o, &s, o->size < sizeof s ? o->size : sizeof s);
    return g_gsRefs > 0;
}
static N3GameStateApi g_gs = {N3_SVC_HDR(N3GameStateApi, N3_GAMESTATE_VERSION), nullptr, GsGet};
static void FeedLog(const char* line) {
    AcquireSRWLockExclusive(&g_lock);
    (g_feedText += line) += "\n";
    ReleaseSRWLockExclusive(&g_lock);
}
static N3ProbeFeed g_feed = {N3_SVC_HDR(N3ProbeFeed, N3_PROBE_FEED_VERSION)};
static N3ProbeSink g_sink = {N3_SVC_HDR(N3ProbeSink, N3_PROBE_SINK_VERSION)};
static const N3ProbeFeed* GetFeed() { return &g_feed; }
static const N3ProbeSink* GetSink() { return &g_sink; }
static void WinMode(int32_t on) { g_winMode = on; }
static N3ProbeApi g_probe = {N3_SVC_HDR(N3ProbeApi, N3_PROBE_VERSION), 0, 0, nullptr, nullptr, GetFeed, GetSink};

static int (*g_keys)(uint8_t*, int) = nullptr;
static int (*g_isVirtual)(int, uint32_t) = nullptr;
static int MsGet(const char* key, char* r, uint32_t n, uint32_t) { return snprintf(r, n, "%s is 7", key), 0; }
static int MsSet(const char* key, int v, const char* text, char* r, uint32_t n, uint32_t) {
    if (g_writeRefs <= 0) return snprintf(r, n, "refused"), N3MS_REFUSED;
    return text ? snprintf(r, n, "%s text %s", key, text) : snprintf(r, n, "%s set %d", key, v), 0;
}
static int MsGate(void) { return 5; }
static int MsVirtual(int (*k)(uint8_t*, int), int (*v)(int, uint32_t)) {
    if (g_writeRefs <= 0) return N3MS_REFUSED;
    g_keys = k, g_isVirtual = v;
    return 1;
}
static N3MenuStateApi g_ms = {N3_SVC_HDR(N3MenuStateApi, N3_MENUSTATE_VERSION), 0, 0, 0, 0, 0, 0, 0, 0, 0, MsGet, MsSet, MsGate, MsVirtual};

static const N3SvcHeader g_lease = {(uint32_t)sizeof(N3SvcHeader), 1};

static bool HaveService(const char* n) {
    if (!strcmp(n, N3_GAMESTATE_SVC)) return !Is("no-gamestate");
    if (!strcmp(n, N3_PROBE_SVC)) return !Is("no-probe");
    return (!strcmp(n, N3_MENUSTATE_SVC) || (!strcmp(n, N3_MENUSTATE_WRITE) && !Is("old-menu"))) && !Is("no-menu");
}
static const void* SvcGet(const char* n, uint32_t minv, uint32_t* sz) {
    if (!HaveService(n)) return nullptr;
    const void* t = !strcmp(n, N3_GAMESTATE_SVC) ? (void*)&g_gs : !strcmp(n, N3_PROBE_SVC) ? (void*)&g_probe
                    : !strcmp(n, N3_MENUSTATE_WRITE) ? (void*)&g_lease : (void*)&g_ms;
    const auto* h = static_cast<const N3SvcHeader*>(t);
    if (h->version < minv) return nullptr;
    if (sz) *sz = h->size;
    return t;
}
static int SvcAcquire(const char* n, const char* user) {
    CHECK(!strcmp(user, "TestKit"), "acquire as %s", user);
    return !strcmp(n, N3_GAMESTATE_SVC) ? InterlockedIncrement(&g_gsRefs) : !strcmp(n, N3_MENUSTATE_WRITE) ? InterlockedIncrement(&g_writeRefs) : 1;
}
static int Claim(uintptr_t site, uint32_t, const char*) {
    if (Is("claimed") && site == (uintptr_t)g_img + At(0x1FDF2D0)) return 0;
    InterlockedIncrement(&g_claims);
    return 1;
}
static void (*g_tick)(void*) = nullptr;
static volatile long* g_gate = nullptr;
static int TickAdd(int, void (*fn)(void*), void*, volatile long* gate, const char*) {
    InterlockedIncrement(&g_ticksAdded);
    if (Is("tick-refused")) return 0;
    g_gate = gate;
    g_tick = fn;
    return 1;
}
static volatile LONG g_tickState = 0;  // "the game code is still encrypted"
static int TickState(void) { return g_tickState; }
static int64_t CtxGet(const char* k, int64_t def) { return strcmp(k, N3CTX_EF_CTLFEAT) ? def : Is("no-controller") ? 0 : 1; }
static uintptr_t Base(void) { return (uintptr_t)g_img; }
static void CoreLog(const char*, int, const char*, ...) {}
static Nioh3CoreApi g_core = {};

// ---- helpers -----------------------------------------------------------------------------------------------------------------
static std::string ReadText(const std::wstring& p) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    std::string s(GetFileSize(h, nullptr), 0);
    DWORD n = 0;
    ReadFile(h, s.data(), (DWORD)s.size(), &n, nullptr);
    CloseHandle(h);
    return s;
}
static std::wstring g_logPath;
static bool Logged(const char* what, int sec = 20) {  // runs the game's frames meanwhile
    for (int i = 0; i < sec * 200; ++i, Sleep(5)) {
        if (g_tick && g_gate && *g_gate) g_tick(nullptr);
        if (i % 10 == 0 && ReadText(g_logPath).find(what) != std::string::npos) return true;
    }
    printf("--- log\n%s---\n", ReadText(g_logPath).c_str());
    return false;
}
using XI_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
static WORD GameReadsPad() {
    XINPUT_STATE s = {};
    reinterpret_cast<XI_t>(*g_padSlot)(0, &s);
    return s.Gamepad.wButtons;
}
static volatile LONG g_menuSaw = 0;
static XI_t g_menuOrig = nullptr;
static DWORD WINAPI MenuHook(DWORD i, XINPUT_STATE* s) {  // another mod's hook, like the mod menu's
    const DWORD r = g_menuOrig(i, s);
    if (i == 0 && r == ERROR_SUCCESS) InterlockedExchange(&g_menuSaw, s->Gamepad.wButtons);
    return r;
}
static void HookLikeTheMenu() {
    g_menuOrig = reinterpret_cast<XI_t>(*g_padSlot);
    InterlockedExchangePointer(g_padSlot, (void*)&MenuHook);
}
static std::string Pipe(const char* line, int waitMs = 8000) {
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < waitMs / 20 && h == INVALID_HANDLE_VALUE; ++i) {
        h = CreateFileW(L"\\\\.\\pipe\\nioh3vpad", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) Sleep(20);
    }
    if (h == INVALID_HANDLE_VALUE) return "no pipe";
    DWORD n = 0;
    char b[700] = {};
    WriteFile(h, line, (DWORD)strlen(line), &n, nullptr);
    WriteFile(h, "\n", 1, &n, nullptr);
    ReadFile(h, b, sizeof b - 1, &n, nullptr);
    CloseHandle(h);
    return b;
}
static volatile LONG g_stop = 0;
static DWORD WINAPI GameInput(void*) {
    while (!g_stop) GameReadsPad(), Sleep(8);
    return 0;
}
static bool Has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }
#define PIPE_HAS(line, want)                                         \
    do {                                                             \
        const std::string r_ = Pipe(line);                           \
        CHECK(Has(r_, want), "'%s' -> '%s', want '%s'", line, r_.c_str(), want); \
    } while (0)

static void PadWorks() {
    PIPE_HAS("ping", "ok vpad 1.0 mode=exclusive armed=1");
    PIPE_HAS("hold A", "held=1000");
    CHECK(GameReadsPad() == 0x1000, "the game does not read the held A");
    PIPE_HAS("release all", "held=0000");
}

static std::vector<uint8_t> g_textBefore;
static bool CodeUntouched() { return !memcmp(g_textBefore.data(), g_img + kText, g_textBefore.size()); }
static bool ImportsUntouched() {
    for (int i = 0; i < 6; ++i)
        if (*g_iat[i] != (void*)GetProcAddress(GetModuleHandleA("kernel32"), kApis[i])) return false;
    return true;
}
static uint8_t* CallTarget(uint32_t at) {
    int32_t d = 0;
    memcpy(&d, g_img + at + 1, 4);
    return g_img + at + 5 + d;
}
static void SavesBlocked(uint32_t sb1, uint32_t sb2, uint32_t sb3) {
    DWORD err = 9;
    using W5 = uint64_t (*)(void*, void*, void*, uint64_t, DWORD*);
    CHECK((((W5)CallTarget(sb1))(nullptr, nullptr, nullptr, 0, &err) & 0xFF) == 1 && err == 0, "the save writer is not skipped");
    for (const uint32_t s : {sb2, sb3})
        CHECK((((W5)CallTarget(s))(nullptr, nullptr, nullptr, 0, nullptr) & 0xFF) == 1, "the backup writer is not skipped");
    using CF = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
    const HANDLE h = ((CF)*g_iat[0])(L"C:\\none\\KoeiTecmo\\NIOH3\\Savedata\\x\\SAVEDATA.BIN", GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED, "the guard lets a save write through (%lu)", GetLastError());
}

// the rolling backup says "written", the restore menu "failed"; the functions themselves must not run
static void BackupsBlocked(uint32_t rolling1, uint32_t rolling2, uint32_t restore) {
    using W3 = uint64_t (*)(void*, void*, uint32_t);
    for (const uint32_t s : {rolling1, rolling2, restore}) {
        const uint8_t* t = CallTarget(s);
        CHECK(g_img[s] == 0xE8 && t[0] == 0x80 && t[1] == 0x3D, "site %X still calls the game", s);
        if (t[0] == 0x80) CHECK((((W3)t)(nullptr, nullptr, 0) & 0xFF) == (s == restore ? 0u : 1u), "the answer at %X", s);
    }
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    setvbuf(stdout, nullptr, _IONBF, 0);
    g_case = argv[1];
    if (OnDump()) DumpImage(argv[3]);
    else MakeImage();
    if (Is("dump202-moved")) g_img[0x550959 + 2] ^= 8;  // a version that keeps the replay mark elsewhere
    if (!OnDump()) g_textBefore.assign(g_img + kText, g_img + kText + kTextLen);
    g_core.version = Is("old-core") ? 3u : 4u;
    g_core.size = Is("old-core") ? (uint32_t)NIOH3_CORE_API_V3_SIZE : (uint32_t)sizeof g_core;
    g_core.log = CoreLog;
    g_core.game_base = Base;
    g_core.svc_get = SvcGet;
    g_core.svc_acquire = SvcAcquire;
    g_core.hook_claim = Claim;
    g_core.tick_add = TickAdd;
    g_core.tick_state = TickState;
    g_core.ctx_get = CtxGet;
    g_feed.log = FeedLog;
    g_sink.window_mode = WinMode;
    if (Is("old-menu")) g_ms.hdr = {(uint32_t)offsetof(N3MenuStateApi, last_right_stick), 2};
    if (Is("v3-menu")) g_ms.hdr = {(uint32_t)offsetof(N3MenuStateApi, remote_get), 3};  // the lease name is there: only the table is too old

    wchar_t dll[MAX_PATH];
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, dll, MAX_PATH);
    g_logPath = std::wstring(dll).substr(0, wcslen(dll) - 4) + L".log";
    void* const padBefore = *g_padSlot;
    HMODULE m = LoadLibraryW(dll);
    CHECK(m, "LoadLibrary %lu", GetLastError());
    auto init = m ? (Nioh3Mod_Init_t)GetProcAddress(m, "Nioh3Mod_Init") : nullptr;
    CHECK(init, "no Nioh3Mod_Init");
    if (!init) return 1;
    if (Is("mod-hooked-first")) HookLikeTheMenu();
    void* const padAtInit = *g_padSlot;
    const int rc = init(&g_core);
    CreateThread(nullptr, 0, GameInput, nullptr, 0, nullptr);

    if (Is("off") || Is("old-core")) {
        InterlockedExchange(&g_tickState, 1);
        Sleep(400);
        CHECK(rc == 0 && *g_padSlot == padBefore && CodeUntouched() && ImportsUntouched(), "not inert");
        CHECK(!g_ticksAdded && !g_gsRefs && !g_writeRefs && !g_claims, "it used Core");
        const std::string log = ReadText(g_logPath);
        CHECK(Has(log, " started, ") && Has(log, Is("off") ? "nothing is switched on" : "needs a Core with version 4"), "log: %s", log.c_str());
        CHECK(Pipe("ping", 40) == "no pipe", "a pipe is there");
        printf(g_fail ? "FAILED\n" : "PASSED\n");
        return g_fail != 0;
    }
    CHECK(rc == 7, "Init says %d", rc);
    if (Is("mod-hooked-first")) CHECK(*g_padSlot == padAtInit, "it hooked over the other mod");
    else CHECK(*g_padSlot != padBefore, "the pad hook is not in when Init returns: a mod would get in first");
    Sleep(150);  // the code is still encrypted: nothing may be patched or armed yet
    CHECK((OnDump() || CodeUntouched()) && ImportsUntouched() && Pipe("ping", 40) == "no pipe", "it did not wait for the game code");
    if (!Is("mod-hooked-first")) HookLikeTheMenu();  // where the mod menu hooks: later than the tools, before or after the arming
    InterlockedExchange(&g_tickState, Is("no-tick") ? -1 : 1);

    const bool tourRuns = Is("full") || Is("no-probe") || Is("no-menu") || Is("old-menu") || Is("v3-menu") || Is("no-controller") || Is("mod-hooked-first");
    if (Is("dump202-moved")) {
        CHECK(Logged("saves are NOT blocked", 60) && !Has(ReadText(g_logPath), "Tour: installed"), "the tour runs although a field is elsewhere");
        CHECK(ImportsUntouched() && !g_claims && CallTarget(0x5B6F37) == g_img + 0x5B7BB4, "half of the tour is in");
        PIPE_HAS("state", "unfocused=off/-1");  // the pad does not use that field
        printf(g_fail ? "FAILED\n" : "PASSED\n");
        return g_fail != 0;
    }
    if (OnDump()) {
        CHECK(Logged("Tour: installed", 60), "the tour is not in on the real game code");
        const std::string log = ReadText(g_logPath);
        CHECK(Has(log, " 0 missing") && Has(log, "guard 6/6"), "log: %s", log.c_str());
        uint32_t s[3] = {};
        int n = 0;
        const uint32_t kSites[2][3] = {{0x5688A0, 0x226858E, 0x22688E9}, {0x5B6F37, 0x1FDF2D0, 0x1FDF62A}};  // 3.00.02, 2.02
        for (const uint32_t at : kSites[Is("dump202")]) {
            const uint8_t* t = CallTarget(at);
            CHECK(g_img[at] == 0xE8 && (t < g_img || t >= g_img + 0x5000000), "site %X still calls the game", at);
            s[n++] = at;
        }
        if (!g_fail) SavesBlocked(s[0], s[1], s[2]);
        if (Is("dump")) BackupsBlocked(0x56956F, 0x5695E3, 0x2271396);  // 3.00.02
        PadWorks();
        PIPE_HAS("state", "unfocused=off/-1");
        printf(g_fail ? "FAILED\n" : "PASSED\n");
        return g_fail != 0;
    }
    if (tourRuns) {
        CHECK(Logged("Tour: DONE", 30), "the tour did not get to its end");
        const std::string log = ReadText(g_logPath);
        CHECK(Has(log, " 0 missing"), "the made-up image misses addresses");
        CHECK(Has(log, "Tour: ARMED") && Has(log, "no such mission record"), "tour steps");
        CHECK(g_claims == 6, "claims %ld", g_claims);
        BackupsBlocked(kMore[0], kMore[1], kMore[2]);
        SavesBlocked(At(0x5B6F37), At(0x1FDF2D0), At(0x1FDF62A));
        CHECK(g_winMode == (Is("no-probe") ? 0 : 1), "profiler windows");
        AcquireSRWLockShared(&g_lock);
        CHECK(Is("no-probe") == g_feedText.empty(), "copy of the log lines for the feed");
        if (!Is("no-probe")) CHECK(Has(g_feedText, "Tour: installed") && Has(g_feedText, "Tour: DONE"), "feed lines");
        ReleaseSRWLockShared(&g_lock);
    } else {
        const char* why = Is("no-gamestate") ? "needs the GameState tool" : Is("tick-refused") ? "no per-frame tick" : Is("new-writer") ? "in a way that is not known" : Is("no-tick") ? "Core has no per-frame tick"
                                                                                                                  : "belongs to another module";
        CHECK(Logged(why), "no reason in the log: %s", why);
        CHECK(Has(ReadText(g_logPath), "saves are NOT blocked"), "the log does not say that the game saves");
        CHECK(CodeUntouched() && ImportsUntouched(), "half of the tour is in");
        CHECK(!g_gate || !*g_gate, "the tour ticks");
    }
    if (Is("no-controller")) {
        CHECK(Logged("ControllerFeatures = 0"), "no word about ControllerFeatures");
        CHECK(Pipe("ping", 300) == "no pipe" && g_writeRefs == 0, "the pad is live");
    } else if (Is("mod-hooked-first")) {
        CHECK(Logged("hooked the game's XInputGetState first"), "no word about the order");
        CHECK(*g_padSlot == padAtInit && Pipe("ping", 300) == "no pipe", "the pad is live outside the other mod");
    } else {
        PadWorks();
        InterlockedExchange(&g_menuSaw, 0);
        PIPE_HAS("press B 60", "ok press 2000");
        PIPE_HAS("hold X", "held=4000");
        Sleep(30);
        CHECK(g_menuSaw == 0x4000, "a mod that hooks after the tools does not see the virtual pad (%lX)", g_menuSaw);
        PIPE_HAS("release all", "held=0000");
        const bool menu = !Is("no-menu") && !Is("old-menu") && !Is("v3-menu");
        if (menu) CHECK(Logged("mod menu connected"), "menu");
        PIPE_HAS("menu get FPS", menu ? "ok FPS is 7" : "err mod menu not available");
        PIPE_HAS("menu set FPS 1", menu ? "ok FPS set 1" : "err mod menu not available");
        PIPE_HAS("menu set HideHudIds 7,8", menu ? "ok HideHudIds text 7,8" : "err mod menu not available");
        CHECK((g_keys != nullptr) == menu && (g_isVirtual != nullptr) == menu && g_writeRefs == (menu ? 1 : 0), "scripted keys");
        const bool gs = !Is("no-gamestate");
        PIPE_HAS("state", gs ? "field=1" : "field=0");
        PIPE_HAS("state", gs ? "menu_pause=0" : "menu_pause=-1");
        PIPE_HAS("state", menu ? "menu_repeat=5" : "menu_repeat=-1");
        PIPE_HAS("state", "unfocused=off/-1");
        const int32_t off = 0x100;  // as Engine Fix's KeepRunningUnfocused does it: the call goes somewhere else
        memcpy(g_img + At(0x436758) + 1, &off, 4);
        PIPE_HAS("ping", "unfocused=on");
    }
    InterlockedExchange(&g_stop, 1);
    printf(g_fail ? "FAILED\n" : "PASSED\n");
    return g_fail != 0;
}
