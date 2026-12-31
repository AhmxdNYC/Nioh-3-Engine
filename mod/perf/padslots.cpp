// padslots.cpp - X1: the game asks XInput only for the controller slots that have a controller.
// The game asks every slot: in the search for the active pad every frame (five calls) and in its own search every 2 s (four calls), and the
// game logic waits for that thread. For an empty slot Windows searches all devices, 3-9 ms about once a second. Here pad_search.h does
// that on a thread of ours. A pad it finds goes to the game's own search at once (the 2 s wait is cut short), so the game itself takes the
// pad in, just as before. In doubt every call goes through: the first kSettle ms, Wine / Proton, a foreign hook on XInputGetState, no
// answer from our thread.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <string_view>
#include "../common/pad_search.h"
#include "../shared/ef/padslots.h"

extern "C" {
uint32_t x1_enable = 0, x1_skip = 0, x1_pass = 0;
uint64_t x1_pmgr = 0;  // &pad manager pointer (45BA1E0)
uint64_t x1_iat = 0;   // &the game's import slot of XInputGetState, read at every call: hooks stay chained
}

namespace padslots {
namespace {
constexpr size_t kConnected = 0x69850, kSlotSize = 0x14;  // the game's "this slot has a pad" bytes
constexpr size_t kSearchTimer = 0x698A0;                  // float, seconds since the game's own search; 2.0 = search now

padsearch::Search g_search;
ULONGLONG g_firstRead = 0;            // the game's pad thread, like the two below
padsearch::Read g_chain = nullptr;    // the import slot's value that g_chainOk is about
bool g_chainOk = false;

// The company name in the module's own version resource: mod/shared/nioh3_version.rc, the menu's menu.rc.
bool CompanyIsOurs(HMODULE m) {
    const HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16));  // RT_VERSION
    const HGLOBAL h = r ? LoadResource(m, r) : nullptr;
    const void* const p = h ? LockResource(h) : nullptr;
    if (!p) return false;
    return std::wstring_view((const wchar_t*)p, SizeofResource(m, r) / sizeof(wchar_t)).find(L"nioh3-engine mods") != std::wstring_view::npos;
}
// XInput itself or one of our mods, which all pass on what they get. A foreign hook may make up a pad that only its own calls show.
bool KnownChain(padsearch::Read f) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void*)f, &m)) return false;
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(m, path, MAX_PATH);
    const wchar_t* const slash = wcsrchr(path, L'\\');
    return !_wcsnicmp(slash ? slash + 1 : path, L"xinput", 6) || CompanyIsOurs(m);
}
bool Ready(padsearch::Read next) {
    const bool known = g_search.state() == padsearch::kKnown;
    const ULONGLONG now = GetTickCount64();
    if (!g_firstRead) g_firstRead = now;
    if (next != g_chain) { g_chainOk = KnownChain(next); g_chain = next; }
    return known && g_chainOk && now - g_firstRead >= settleMs;
}
}  // namespace

DWORD settleMs = 10000;

bool Start(padsearch::Read read) { return g_search.Start(read); }
padsearch::Search& SearchForTest() { return g_search; }
}  // namespace padslots

extern "C" DWORD WINAPI hookPadRead(DWORD slot, void* state) {
    using namespace padslots;
    const auto next = *reinterpret_cast<const padsearch::Read*>(x1_iat);
    uint8_t* const mgr = x1_enable && slot < 4 ? *reinterpret_cast<uint8_t* const*>(x1_pmgr) : nullptr;
    if (!mgr) { ++x1_pass; return next(slot, state); }
    const bool has = mgr[kConnected + slot * kSlotSize] != 0;
    g_search.Use(slot, has);
    const bool ready = Ready(next);
    if (has || !ready) { ++x1_pass; return next(slot, state); }
    if (!g_search.Found(slot)) { ++x1_skip; return ERROR_DEVICE_NOT_CONNECTED; }
    ++x1_pass;
    const DWORD r = next(slot, state);
    if (r != ERROR_SUCCESS) g_search.Lost(slot);
    else *reinterpret_cast<float*>(mgr + kSearchTimer) = 1000.0f;  // its own search sets it back to 0
    return r;
}
