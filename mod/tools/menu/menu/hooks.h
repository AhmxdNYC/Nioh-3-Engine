// ---- hooks ---------------------------------------------------------------------------------------------------------
using XInputGetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
XInputGetState_t g_xiOrig = nullptr;  // the game's previous IAT target (xinput1_4, possibly Steam-overlay-hooked)
XInputGetState_t g_xiOwn = nullptr;   // dynamically loaded, for own polling
// #159254: low-level keyboard hook on its own thread (an LL hook runs on the installing thread's message loop, so this thread only
// pumps messages). It changes nothing: it records whether each menu key's latest key-down was injected (NoteKeyDown) and passes
// the event on. If the hook cannot be installed every key counts as the player's (the behaviour before #159254).
LRESULT CALLBACK InjectWatchProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)lp;
        NoteKeyDown(k->vkCode, (k->flags & LLKHF_EXTENDED) != 0, (k->flags & LLKHF_INJECTED) != 0);
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}
DWORD WINAPI InjectWatchThread(void*) {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&InjectWatchProc, &self);
    HHOOK h = SetWindowsHookExW(WH_KEYBOARD_LL, InjectWatchProc, self, 0);
    if (!h) {
        MLOG("keyboard: injected-key filter off (low-level hook failed, error %lu) - every key press may switch input modality", GetLastError());
        return 0;
    }
    MLOG("keyboard: injected-key filter on - SendInput keys drive the menu but never switch input modality");
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {}
    UnhookWindowsHookEx(h);
    return 0;
}
void StartInjectWatch() {
    if (HANDLE t = CreateThread(nullptr, 0, InjectWatchThread, nullptr, 0, nullptr)) CloseHandle(t);
    else MLOG("keyboard: injected-key filter off (CreateThread failed, error %lu)", GetLastError());
}

bool g_padHooked = false, g_keyHooked = false;

DWORD WINAPI HkXInputGetState(DWORD idx, XINPUT_STATE* st) {
    const DWORD r = g_xiOrig(idx, st);
    g_lastPadFeed = (LONG64)Now();
    if (r == ERROR_SUCCESS && st && idx < 4 && !g_disabled) PadFeedSafe(idx, st, false);
    return r;
}

using GetDeviceState_t = HRESULT(STDMETHODCALLTYPE*)(void*, DWORD, void*);
GetDeviceState_t g_gdsW = nullptr, g_gdsA = nullptr;
thread_local int t_diDepth = 0;
bool (*volatile g_keyFilter)(uint8_t*, bool) = nullptr;  // menustate virtual_input: scripted keys, real keys hidden while unfocused

// #118266: gameplay input for reports. keys = the state the game is about to read (after the mod's masking); mouse buttons
// are polled here once per keyboard read, only while a window of this process has focus. Nothing while the menu is open.
void GameInputLogSafe(const uint8_t* keys) {
    __try {
        const int menuOpen = (g_open || g_rbOn) ? 1 : 0;
        DWORD pid = 0;
        HWND fg = GetForegroundWindow();
        if (fg) GetWindowThreadProcessId(fg, &pid);
        const bool focused = pid == GetCurrentProcessId();
        // #118418: keys typed in other windows (passwords) never enter the report: unfocused = same as menu open.
        inputlog::ObserveKeyboard(keys, (menuOpen || !focused) ? 1 : 0);
        unsigned mb = 0;
        if (focused) {
            const int vks[5] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
            for (int i = 0; i < 5; ++i)
                if (GetAsyncKeyState(vks[i]) & 0x8000) mb |= 1u << i;
        }
        inputlog::ObserveMouse(mb, menuOpen);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// held keyboard directions repeat in the game's own menus, like the pad (#137071). The game reads
// the keyboard with GetDeviceState and moves its cursor once per key press (live 11-26: arrows and S held 2 s = 1 row). Same
// gate, delay and rate as the pad (menurepeat::Step on the D-pad bits): arrows and W/A/S/D map to up/down/left/right, and a
// repeat clears those keys for one short window so the game sees a fresh press. Off outside game menus and while the mod menu
// is open; other keys (confirm, back, tabs) never repeat.
menurepeat::State g_krep;  // keyboard read thread only
volatile LONG g_krepLogged = 0;
void KeyMenuRepeat(uint8_t* keys) {
    struct K { uint8_t dik; uint32_t bit; };
    static const K map[] = {{0xC8, menurepeat::kDUp}, {0x11, menurepeat::kDUp}, {0xD0, menurepeat::kDDown}, {0x1F, menurepeat::kDDown},
                            {0xCB, menurepeat::kDLeft}, {0x1E, menurepeat::kDLeft}, {0xCD, menurepeat::kDRight}, {0x20, menurepeat::kDRight}};
    uint32_t raw = 0;
    for (const K& k : map) if (keys[k.dik] & 0x80) raw |= k.bit;
    const bool act = g_cfg.gmRepeat && g_gameMenuOpen && !g_open;
    const uint32_t rel = menurepeat::Step(g_krep, raw, act, Now(), g_cfg.gmRepeatSpeed);
    if (!rel) return;
    for (const K& k : map) if (rel & k.bit) keys[k.dik] = 0;
    if (g_krep.repeats == 1 && !InterlockedExchange(&g_krepLogged, 1))
        MLOG("game menu hold-repeat: first keyboard repeat (bits %06X, speed %s)", rel, menurepeat::SpeedName(g_cfg.gmRepeatSpeed));
}
// Shift+1 for a mod is not also the game's 1: the Input tool knows the shortcuts and takes the key out here (input_abi.h hide_taken).
// Without the tool, or with an older one, the game gets the key as before.
const N3InputApi* (*g_findInput)() = []() -> const N3InputApi* {
    const Nioh3CoreApi* c = CoreApi();
    const auto* p = NIOH3_CORE_HAS_V4(c) ? static_cast<const N3InputApi*>(N3SvcGet(c, N3_INPUT_SVC, 3)) : nullptr;
    return N3_SVC_HAS(p, N3InputApi, hide_taken) ? p : nullptr;
};
void HideShortcutKeys(uint8_t* keys) {  // the game's keyboard thread
    static const N3InputApi* tool = nullptr;
    static ULONGLONG tried = 0;
    static bool off = false, said = false;
    if (off) return;
    __try {
        const ULONGLONG t = Now();
        if (!tool && (!tried || t - tried >= 1000)) { tried = t; tool = g_findInput(); }
        if (tool && tool->hide_taken(keys, 256) > 0 && !said) {
            said = true;
            MLOG("keyboard: a key pressed with Shift for one of our shortcuts is kept from the game until it is let go");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        off = true;
        MLOG("keyboard: exception %08lX while hiding a shortcut's key - the game gets these keys again", GetExceptionCode());
    }
}
HRESULT DiHooked(GetDeviceState_t orig, void* self, DWORD cb, void* data) {
    ++t_diDepth;  // Wine's A method calls the W one: only the outermost call looks at the data
    HRESULT hr = orig(self, cb, data);
    --t_diDepth;
    if (t_diDepth == 0 && cb == 256 && data)
        if (auto f = g_keyFilter)
            if (f(static_cast<uint8_t*>(data), SUCCEEDED(hr))) hr = DI_OK;
    if (t_diDepth == 0 && SUCCEEDED(hr) && cb == 256 && data && !g_disabled) {  // 256 bytes = keyboard state
        g_lastKeyFeed = (LONG64)Now();
        KeyFeedSafe(static_cast<uint8_t*>(data), false);
        HideShortcutKeys(static_cast<uint8_t*>(data));
        KeyMenuRepeat(static_cast<uint8_t*>(data));
        GameInputLogSafe(static_cast<uint8_t*>(data));
    } else if (t_diDepth == 0 && SUCCEEDED(hr) && (cb == sizeof(DIMOUSESTATE) || cb == sizeof(DIMOUSESTATE2)) && data && !g_disabled && (g_open || g_promptOn)) {
        // While the mod menu is open, keep mouse wheel and clicks (plus camera motion when in KB/M mode) from leaking into the game.
        auto* ms = static_cast<DIMOUSESTATE*>(data);
        if (g_open && ms->lZ && !g_wmWheelSeen && !g_coverToken.load() && !g_rbOn) {
            if ((g_diWheelRem > 0 && ms->lZ < 0) || (g_diWheelRem < 0 && ms->lZ > 0)) g_diWheelRem = 0;
            g_diWheelRem += ms->lZ;
            const int steps = g_diWheelRem / 120;
            if (steps) {
                g_diWheelRem -= steps * 120;
                InterlockedExchange64(&g_lastDiWheelAt, (LONG64)Now());
                InterlockedAdd(&g_mouseWheel, steps);
            }
        }
        ms->lZ = 0;
        memset(ms->rgbButtons, 0, cb == sizeof(DIMOUSESTATE2) ? 8 : 4);
        ms->lX = 0;
        ms->lY = 0;
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE HkGdsW(void* self, DWORD cb, void* data) { return DiHooked(g_gdsW, self, cb, data); }
HRESULT STDMETHODCALLTYPE HkGdsA(void* self, DWORD cb, void* data) { return DiHooked(g_gdsA, self, cb, data); }

std::string ModuleOf(const void* p) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCWSTR)p, &m))
        return "?";
    wchar_t w[MAX_PATH] = {};
    GetModuleFileNameW(m, w, MAX_PATH);
    const wchar_t* b = wcsrchr(w, L'\\');
    char a[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_UTF8, 0, b ? b + 1 : w, -1, a, (int)sizeof(a), nullptr, nullptr);
    char buf[MAX_PATH * 2 + 32];
    snprintf(buf, sizeof(buf), "%s+%llX", a, (unsigned long long)((const uint8_t*)p - (const uint8_t*)m));
    return buf;
}

bool SwapPointer(void** slot, void* hook, void** orig) {
    codepatch::PageUnlock page(slot, sizeof(void*), PAGE_READWRITE);
    if (!page) return false;
    *orig = *slot;  // published before the slot so the hook never sees a null original
    MemoryBarrier();
    InterlockedExchangePointer(slot, hook);
    page.Close();
    return true;
}

// The game's own import slot of one function: fn by name, or by number (ord, for DLLs whose name starts with ordDll). dll = how the DLL's
// name starts. nullptr = the game does not import it.
void** FindImportSlot(uint8_t* base, const char* dll, const char* fn, const char* ordDll = nullptr, WORD ord = 0) {
    __try {
        auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dd.VirtualAddress) return nullptr;
        for (auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dd.VirtualAddress); d->Name; ++d) {
            const char* name = reinterpret_cast<const char*>(base + d->Name);
            if (_strnicmp(name, dll, strlen(dll)) != 0 || !d->OriginalFirstThunk || !d->FirstThunk) continue;
            const bool byOrd = ordDll && _strnicmp(name, ordDll, strlen(ordDll)) == 0;
            auto names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
            auto iat = reinterpret_cast<void**>(base + d->FirstThunk);
            for (int i = 0; names[i].u1.AddressOfData; ++i) {
                const ULONGLONG e = names[i].u1.AddressOfData;
                if (IMAGE_SNAP_BY_ORDINAL64(e)) {
                    if (byOrd && IMAGE_ORDINAL64(e) == ord) return &iat[i];
                } else if (!strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + e)->Name, fn)) {
                    return &iat[i];
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}
// XInputGetState: by import (ordinal 2 of xinput1_3 / 1_4); the rvas.json slot as a fallback where its address was found
// (#anybuild: g_anyb.xinputIat) and never base + 0
void** FindXInputSlotRaw(uint8_t* base, bool known) {
    if (void** slot = FindImportSlot(base, "xinput", "XInputGetState", "xinput1_", 2)) return slot;
    if (!known || !Grva(kRvaXInputIat)) return nullptr;
    return reinterpret_cast<void**>(base + Grva(kRvaXInputIat));
}

// The game's window messages: the menu takes its keys out before the game sees them (F10 would put Windows into the system-menu mode)
// and the Report box reads the typed text here. The slot is the game's own import, so whatever else calls through it (Engine Fix's W3
// wait, an overlay) stays in the chain and the menu needs none of them.
using PeekMessageA_t = BOOL(WINAPI*)(LPMSG, HWND, UINT, UINT, UINT);
PeekMessageA_t g_peekOrig = nullptr;
BOOL WINAPI HkPeekMessageA(LPMSG msg, HWND wnd, UINT fmin, UINT fmax, UINT remove) {
    const BOOL r = g_peekOrig(msg, wnd, fmin, fmax, remove);
    if (r && msg && (remove & PM_REMOVE)) {
        const UINT m = msg->message;
        const bool want = (m >= WM_KEYDOWN && m <= WM_SYSKEYUP) ||
                          (m >= WM_LBUTTONDOWN && m <= WM_RBUTTONDBLCLK) ||
                          m == WM_MOUSEWHEEL;
        if (want && SwallowMessage(msg)) msg->message = WM_NULL;
    }
    return r;
}
bool InstallMessageHook() {
    void** slot = g_host.base ? FindImportSlot(g_host.base, "user32", "PeekMessageA") : nullptr;
    if (!slot || !*slot) {
        MLOG("window keys: the game imports no PeekMessageA - the menu key also reaches Windows, and the Report box types by key state");
        return false;
    }
    if (!SwapPointer(slot, (void*)&HkPeekMessageA, (void**)&g_peekOrig)) {
        MLOG("window keys: the game's PeekMessageA slot is not writable (%lu)", GetLastError());
        return false;
    }
    MLOG("window keys: hooked the game's PeekMessageA, chained to %s", ModuleOf((void*)g_peekOrig).c_str());
    return true;
}

// Mouse cursor unlock while the mod menu is open (#227014): Nioh3.exe's CursorUpdate recenters the OS cursor
// to the window center every frame via SetCursorPos, which yanked the cursor outside the docked panel before
// clicks or drags could reach it. Hooking Nioh3.exe's own user32 IAT slots frees the real cursor for the menu
// (Nioh3Menu.dll's own PollMouse calls user32 directly) while feeding the game a stationary center point and
// suppressing mouse-button reads in MouseButtonsPoll so menu clicks never swing the camera or attack in-game.
using SetCursorPos_t = BOOL(WINAPI*)(int, int);
using GetCursorPos_t = BOOL(WINAPI*)(LPPOINT);
using GetAsyncKeyState_t = SHORT(WINAPI*)(int);
SetCursorPos_t g_setCursorOrig = nullptr;
GetCursorPos_t g_getCursorOrig = nullptr;
GetAsyncKeyState_t g_getAsyncKeyOrig = nullptr;
volatile LONG g_gameCursorLocked = 0;
volatile LONG g_gameCursorX = 0, g_gameCursorY = 0;
volatile LONG g_mouseBtnLatch = 0;  // bits 0..4 for VK_LBUTTON..VK_XBUTTON2 held across Close()

inline bool MenuOwnsMouse() { return g_open && !g_disabled && !g_coverToken.load(); }
inline int MouseBtnBit(int vk) {
    switch (vk) {
        case VK_LBUTTON: return 0;
        case VK_RBUTTON: return 1;
        case VK_MBUTTON: return 2;
        case VK_XBUTTON1: return 3;
        case VK_XBUTTON2: return 4;
        default: return -1;
    }
}
void RestoreGameCursorOnClose() {
    const bool wasLocked = InterlockedExchange(&g_gameCursorLocked, 0) != 0;
    LONG latch = 0;
    const int vks[5] = {VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    for (int i = 0; i < 5; ++i)
        if (((g_getAsyncKeyOrig ? g_getAsyncKeyOrig(vks[i]) : GetAsyncKeyState(vks[i])) & 0x8000) != 0) latch |= (1L << i);
    InterlockedOr(&g_mouseBtnLatch, latch);
    if (wasLocked && g_setCursorOrig) g_setCursorOrig((int)g_gameCursorX, (int)g_gameCursorY);
}
BOOL WINAPI HkSetCursorPos(int X, int Y) {
    if (MenuOwnsMouse()) {
        InterlockedExchange(&g_gameCursorX, (LONG)X);
        InterlockedExchange(&g_gameCursorY, (LONG)Y);
        InterlockedExchange(&g_gameCursorLocked, 1);
        return TRUE;
    }
    InterlockedExchange(&g_gameCursorLocked, 0);
    return g_setCursorOrig(X, Y);
}
BOOL WINAPI HkGetCursorPos(LPPOINT lpPoint) {
    if (MenuOwnsMouse() && g_gameCursorLocked && lpPoint) {
        lpPoint->x = (LONG)g_gameCursorX;
        lpPoint->y = (LONG)g_gameCursorY;
        return TRUE;
    }
    return g_getCursorOrig(lpPoint);
}
SHORT WINAPI HkGetAsyncKeyState(int vKey) {
    const int bit = MouseBtnBit(vKey);
    if (bit >= 0) {
        if (MenuOwnsMouse()) return 0;
        const LONG mask = 1L << bit;
        if (g_mouseBtnLatch & mask) {
            const SHORT st = g_getAsyncKeyOrig(vKey);
            if (!(st & 0x8000)) InterlockedAnd(&g_mouseBtnLatch, ~mask);
            return 0;
        }
    }
    return g_getAsyncKeyOrig(vKey);
}
bool InstallMouseHooks() {
    if (!g_host.base) return false;
    bool okSet = false, okGet = false, okKey = false;
    if (void** slot = FindImportSlot(g_host.base, "user32", "SetCursorPos"); slot && *slot)
        okSet = SwapPointer(slot, (void*)&HkSetCursorPos, (void**)&g_setCursorOrig);
    if (void** slot = FindImportSlot(g_host.base, "user32", "GetCursorPos"); slot && *slot)
        okGet = SwapPointer(slot, (void*)&HkGetCursorPos, (void**)&g_getCursorOrig);
    if (void** slot = FindImportSlot(g_host.base, "user32", "GetAsyncKeyState"); slot && *slot)
        okKey = SwapPointer(slot, (void*)&HkGetAsyncKeyState, (void**)&g_getAsyncKeyOrig);
    MLOG("mouse cursor hooks: SetCursorPos=%s GetCursorPos=%s GetAsyncKeyState=%s",
         okSet ? "ok" : "miss", okGet ? "ok" : "miss", okKey ? "ok" : "miss");
    return okSet;
}

bool InstallPadHook() {
    if (!ControllerFeaturesOn()) return false;
    if (!g_host.base) return false;
    void** slot = FindXInputSlotRaw(g_host.base, g_anyb.xinputIat);
    if (!slot) {
        MLOG("no XInputGetState import found in Nioh3.exe");
        return false;
    }
    void* cur = *slot;
    HMODULE m = nullptr;
    if (!cur || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                    (LPCWSTR)cur, &m) ||
        (uint8_t*)m == g_host.base) {
        MLOG("XInputGetState IAT slot %p holds %p, which is not inside a loaded DLL - not hooked", (void*)slot, cur);
        return false;
    }
    if (!SwapPointer(slot, (void*)&HkXInputGetState, (void**)&g_xiOrig)) {
        MLOG("VirtualProtect on the XInputGetState IAT slot failed (%lu)", GetLastError());
        return false;
    }
    MLOG("hooked the game's XInputGetState: IAT slot Nioh3.exe+%llX, chained to %s",
         (unsigned long long)((uint8_t*)slot - g_host.base), ModuleOf((void*)g_xiOrig).c_str());
    return true;
}

const GUID kIID_DI8W = {0xBF798031, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};
const GUID kIID_DI8A = {0xBF798030, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};
const GUID kGUID_SysKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};

// vtable of a keyboard device created through the given IDirectInput8 flavour (objects are released again)
void** KeyboardVtable(HMODULE di8, const GUID& iid) {
    using Create_t = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, LPUNKNOWN);
    auto create = reinterpret_cast<Create_t>(GetProcAddress(di8, "DirectInput8Create"));
    if (!create) return nullptr;
    IDirectInput8W* di = nullptr;  // the A interface has the same layout up to CreateDevice
    HRESULT hr = create(GetModuleHandleW(nullptr), DIRECTINPUT_VERSION, iid, (void**)&di, nullptr);
    if (FAILED(hr) || !di) {
        MLOG("DirectInput8Create failed (hr %08lX)", (unsigned long)hr);
        return nullptr;
    }
    IDirectInputDevice8W* dev = nullptr;
    hr = di->CreateDevice(kGUID_SysKeyboard, &dev, nullptr);
    void** vt = nullptr;
    if (SUCCEEDED(hr) && dev) {
        vt = *reinterpret_cast<void***>(dev);
        dev->Release();
    } else {
        MLOG("CreateDevice(keyboard) failed (hr %08lX)", (unsigned long)hr);
    }
    di->Release();
    return vt;
}

bool InstallKeyHook() {
    wchar_t sys[MAX_PATH] = {};
    const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return false;
    // the system dinput8.dll (an ASI loader's dinput8.dll proxy forwards the game's calls to the same module)
    HMODULE di8 = LoadLibraryW((std::wstring(sys) + L"\\dinput8.dll").c_str());
    if (!di8) {
        MLOG("loading the system dinput8.dll failed (%lu)", GetLastError());
        return false;
    }
    void** vtW = KeyboardVtable(di8, kIID_DI8W);
    void** vtA = KeyboardVtable(di8, kIID_DI8A);
    constexpr int kSlotGetDeviceState = 9;
    bool any = false;
    if (vtW && SwapPointer(&vtW[kSlotGetDeviceState], (void*)&HkGdsW, (void**)&g_gdsW)) {
        MLOG("hooked DirectInput GetDeviceState (W): vtable %s, original %s", ModuleOf(vtW).c_str(), ModuleOf((void*)g_gdsW).c_str());
        any = true;
    }
    if (vtA && vtA != vtW && SwapPointer(&vtA[kSlotGetDeviceState], (void*)&HkGdsA, (void**)&g_gdsA)) {
        MLOG("hooked DirectInput GetDeviceState (A): vtable %s, original %s", ModuleOf(vtA).c_str(), ModuleOf((void*)g_gdsA).c_str());
        any = true;
    }
    return any;
}

void LoadOwnXInput() {
    if (!ControllerFeaturesOn()) return;
    const wchar_t* names[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (const wchar_t* nm : names) {
        HMODULE m = GetModuleHandleW(nm);
        if (!m) m = LoadLibraryW(nm);
        if (!m) continue;
        if (auto f = reinterpret_cast<XInputGetState_t>(GetProcAddress(m, "XInputGetState"))) {
            g_xiOwn = f;
            MLOG("own XInput for fallback polling: %s", ModuleOf((void*)f).c_str());
            return;
        }
    }
    MLOG("no XInput DLL could be loaded - controller fallback polling unavailable");
}
