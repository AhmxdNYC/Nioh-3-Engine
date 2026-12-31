// ---- shared input state (input thread <-> Present thread) -------------------------------------------------------------
enum : uint32_t { N_UP = 1, N_DOWN = 2, N_LEFT = 4, N_RIGHT = 8, N_OK = 16, N_BACK = 32, N_PAGEUP = 64, N_PAGEDOWN = 128, N_CLOSE = 256, N_HOME = 512,
                  N_TAB_PREV = 1024, N_TAB_NEXT = 2048, N_X = 4096, N_SUB_PREV = 8192, N_SUB_NEXT = 16384, N_HELP = 32768 };  // LB/RB = main pack tabs; LT/RT (and Z / C or [ / ]) = sub-tabs; Start = Help
// pad raw bits: wButtons | stick directions | triggers
constexpr uint32_t B_SU = 1u << 16, B_SD = 1u << 17, B_SL = 1u << 18, B_SR = 1u << 19, B_LT = 1u << 20,
                   B_RT = 1u << 21, B_STICKS = B_SU | B_SD | B_SL | B_SR;
// keyboard bits (bits 0..15; fit inside g_keyMsgAt[16] / g_keySeenDownAt[16])
enum : uint32_t { K_TOGGLE = 1, K_UP = 2, K_DOWN = 4, K_LEFT = 8, K_RIGHT = 16, K_ENTER = 32, K_NPENTER = 64, K_ESC = 128,
                  K_BACKSP = 256, K_PAGEUP = 512, K_PAGEDOWN = 1024, K_SUB_PREV = 2048, K_SUB_NEXT = 4096,
                  K_TAB_PREV = 8192, K_TAB_NEXT = 16384, K_HOME = 32768 };
constexpr uint32_t K_NAV = K_UP | K_DOWN | K_LEFT | K_RIGHT | K_ENTER | K_NPENTER | K_ESC | K_BACKSP | K_PAGEUP | K_PAGEDOWN |
                           K_SUB_PREV | K_SUB_NEXT | K_TAB_PREV | K_TAB_NEXT | K_HOME;
struct NavKey {
    uint32_t bit;
    UINT vk;
    uint8_t dik;
};
const NavKey kNavKeys[] = {{K_UP, VK_UP, 0xC8},       {K_DOWN, VK_DOWN, 0xD0},     {K_LEFT, VK_LEFT, 0xCB},
                           {K_RIGHT, VK_RIGHT, 0xCD}, {K_UP, 'W', 0x11},           {K_DOWN, 'S', 0x1F},
                           {K_LEFT, 'A', 0x1E},       {K_RIGHT, 'D', 0x20},        {K_ENTER, VK_RETURN, 0x1C},
                           {K_NPENTER, VK_RETURN, 0x9C}, {K_ENTER, VK_SPACE, 0x39}, {K_ENTER, 'F', 0x21},
                           {K_ESC, VK_ESCAPE, 0x01},  {K_BACKSP, VK_BACK, 0x0E},
                           {K_PAGEUP, VK_PRIOR, 0xC9}, {K_PAGEDOWN, VK_NEXT, 0xD1},
                           {K_SUB_PREV, 'Z', 0x2C},       {K_SUB_NEXT, 'C', 0x2E},
                           {K_SUB_PREV, VK_OEM_4, 0x1A},  {K_SUB_NEXT, VK_OEM_6, 0x1B},
                           {K_TAB_PREV, 'Q', 0x10},   {K_TAB_NEXT, 'E', 0x12},     {K_HOME, VK_HOME, 0xC7}};

// Mouse interaction state for the in-game mod menu (filled during Draw, consumed on next OnPresent).
enum HitKind : uint8_t { kHitNone = 0, kHitPack, kHitPackPrev, kHitPackNext, kHitSub, kHitSubPrev, kHitSubNext, kHitFlatRow, kHitHostRow,
                         kHitScroll, kHitButton, kHitKey, kHitGroupSw, kHitSearch, kHitFilter, kHitSort, kHitCatFilter, kHitCardExp };
struct HitRect {
    float x, y, w, h;
    float valX, valMidX;
    int id;
    HitKind kind;
    bool stepper;   // flat < value > / slider or hosted adj
    bool selected;  // hosted row currently selected
};
HitRect g_hits[384] = {};
int g_hitN = 0;
float g_panelX = 0.f, g_panelY = 0.f, g_panelW = 0.f, g_panelH = 0.f;
unsigned g_panelRenderW = 0, g_panelRenderH = 0;
float g_mouseX = -1.f, g_mouseY = -1.f;
float g_lastMouseX = -1.f, g_lastMouseY = -1.f;
bool g_mouseLeftDown = false, g_mouseRightDown = false;
bool g_mouseVisible = false;
ULONGLONG g_mouseActiveAt = 0;
volatile LONG g_mouseWheel = 0;          // accumulated mouse-wheel notches (positive = up)
volatile LONG g_wmWheelSeen = 0;         // 1 once WM_MOUSEWHEEL arrived via PeekMessageA (avoids DirectInput double-scroll)
volatile LONG64 g_lastDiWheelAt = 0;     // Now() of last DirectInput wheel notch (guards first-notch overlap with WM_MOUSEWHEEL)
int g_wmWheelRem = 0;                    // message-thread WHEEL_DELTA remainder (high-res wheels)
int g_diWheelRem = 0;                    // DirectInput-thread lZ remainder
volatile LONG g_mouseCursorInPanel = 0;  // 1 while cursor sits inside the open menu panel (SwallowMessage + DI mouse guard)
int g_mouseHoverHit = -1;                // index into g_hits for visual hover tint
int g_mouseHostCurSelIdx = 0;            // 0-based selectable index of the currently selected hosted row
int g_mouseHostSteps = 0;                // queued Up (-)/Down (+) steps of the mouse wheel on a hosted page (clicks: look/host_click.h)
inline void ResetHits() { g_hitN = 0; g_mouseHoverHit = -1; }
inline bool AddHit(HitKind kind, int id, float x, float y, float w, float h, bool stepper = false, float valX = 0.f, float valMidX = 0.f, bool selected = false) {
    const bool hov = g_mouseVisible && g_mouseX >= x && g_mouseX < x + w && g_mouseY >= y && g_mouseY < y + h;
    if (g_hitN < (int)(sizeof(g_hits) / sizeof(g_hits[0]))) {
        if (hov) g_mouseHoverHit = g_hitN;
        g_hits[g_hitN++] = {x, y, w, h, valX, valMidX, id, kind, stepper, selected};
    }
    return hov;
}
inline int FindHit(float mx, float my) {
    for (int i = g_hitN - 1; i >= 0; --i) {
        const HitRect& r = g_hits[i];
        if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) return i;
    }
    return -1;
}

volatile LONG g_open = 0;
volatile ULONGLONG g_openedTick = 0;  // GH #228: GetTickCount64 when Open() ran
// GH #238: the mod menu stops game time only while FreezeGame holds the 58B request (a Training fight, BossPauseAllowed); anywhere
// else the game keeps running with the menu open (report #238: menu open 438 s, 917 AI lines of a live fight after it). The
// Report box therefore dates its AI and perf windows from the moment game time last ran: the freeze start while it is held,
// else the moment the box opened.
volatile ULONGLONG g_stopTick = 0;          // GetTickCount64 when this menu's freeze took game time; 0 = game time running
volatile ULONGLONG g_reportAnchorTick = 0;  // GetTickCount64 the Report window ends at (set when the box opens); 0 = none yet
void SyncFreeze();  // holds / releases the 58B stop request so it follows g_open (defined with the engine reads)
volatile LONG g_pressed = 0;          // N_* edges collected while open, consumed by OnPresent
volatile LONG g_padPressed = 0;       // the controller part of g_pressed (Report box: pad -> key grid / Steam keyboard)
volatile LONG g_rbOn = 0;             // mirror of rbox::g_on for the input feeds (defined before the box code)
volatile LONG g_searchFocus = 0;      // 1 while inline search input has keyboard focus (SwallowMessage + KeyFeed)
volatile LONG64 g_searchExitUntil = 0;  // GetTickCount64() deadline suppressing Esc/Enter/Down leak after exiting inline search
volatile LONG g_extraKeyAct = 0;      // extra keyboard actions queued by SwallowMessage for Present thread
enum : LONG { EK_EXPAND = 1, EK_SEARCH = 2, EK_HELP = 4, EK_RESET = 8, EK_SEARCH_EXIT = 16 };
volatile LONG g_rbKeyMsg = 0;         // a key message reached SwallowMessage this session (keyboard text works)
// #106087: key-down edges seen by the game's message hook (SwallowMessage), latched until the next KeyFeed. A tap shorter than the
// gap between two keyboard reads (Ally: taps under ~100 ms) is up again at both reads and would be lost; KeyFeed counts a latched
// edge as a press only when the key is neither down now nor was down at the previous read (else the read's own edge counts it).
// Guard against a late-pumped message: a latched edge older than the last read that saw that key down was already counted there.
volatile LONG g_keyMsgEdge = 0;
volatile LONG g_keyMsgAt[16] = {};    // message time (GetTickCount ms) of the latest key-down per K_* bit
uint32_t g_keySeenDownAt[16] = {};    // KeyFeed: low 32 bits of the time of the last read with that key down (KeyFeed thread only)
inline int KeyBitIndex(uint32_t bit) { unsigned long i = 0; _BitScanForward(&i, bit); return (int)(i & 15); }
inline uint32_t KeyBitForVk(UINT vk, bool extended) {  // the K_* bit of a virtual key (0 = not a menu key)
    if (g_cfg.vk && vk == g_cfg.vk) return K_TOGGLE;
    if (vk == VK_RETURN) return extended ? K_NPENTER : K_ENTER;
    for (const NavKey& k : kNavKeys)
        if (k.vk == vk) return k.bit;
    return 0;
}
// UO #14 / #159254: injected keyboard input (SendInput / keybd_event: a harness, a macro tool, a remote desktop script) reaches
// DirectInput and GetAsyncKeyState exactly like the player's own keys. The low-level keyboard hook (InjectWatchThread, below)
// sees the LLKHF_INJECTED flag of every key-down and records it here per K_* bit: bit set = that key's latest key-down was
// injected. KeyFeed lets such a press drive the menu as before, but it never switches the input modality.
volatile LONG g_keyInjected = 0;
volatile LONG g_injLogged = 0;  // one 'injected keyboard input' log line per session
inline void NoteKeyDown(UINT vk, bool extended, bool injected) {
    const uint32_t bit = KeyBitForVk(vk, extended);
    if (!bit) return;
    if (injected) InterlockedOr(&g_keyInjected, (LONG)bit);
    else InterlockedAnd(&g_keyInjected, ~(LONG)bit);
}
inline void LatchKeyMsg(UINT msg, WPARAM wp, LPARAM lp, DWORD time) {
    if (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN) return;
    if (lp & (1LL << 30)) return;  // auto-repeat: the key was already down
    const uint32_t bit = KeyBitForVk((UINT)wp, (lp & (1LL << 24)) != 0);
    if (!bit) return;
    InterlockedExchange(&g_keyMsgAt[KeyBitIndex(bit)], (LONG)time);
    InterlockedOr(&g_keyMsgEdge, (LONG)bit);
}
bool g_okFromPad = false;             // the A / Enter being handled now came from a controller
volatile LONG g_toggleReq = 0;
volatile LONG64 g_toggleAt = 0;
volatile LONG g_toggleSrc = 0;        // 1 key, 2 pad
volatile LONG64 g_lastPresent = 0;    // last OnPresent (GetTickCount64): the overlay is alive
// #9324 menustate mask_buttons(mask, ms): these pad buttons are hidden from the GAME (not from our menus) until the lease ends.
// Nioh3Training renews it every frame while the player stands near its Return gate (the native clear gadget's interact would open
// the game's own "This will end the mission" prompt, whose Yes exits the game outside a real mission).
volatile LONG g_gameMask = 0; volatile LONG64 g_gameMaskUntil = 0;
masklease::Leases g_maskLeases;       // menustate mask_buttons_as: the same with one lease per caller (mask_lease_calc.h)
volatile LONG g_extCloseReq = 0;      // #13796 menustate menu_close: an add-on asks to close the menu (native box at the Return object)
volatile LONG64 g_lastPadFeed = 0;    // the game called XInputGetState (any slot)
volatile LONG64 g_lastKeyFeed = 0;    // the game read the keyboard successfully
volatile LONG g_padHeld[4] = {};
volatile LONG64 g_padHeldAt[4] = {};
volatile LONG g_keyHeld = 0;
volatile LONG64 g_keyHeldAt = 0;
volatile LONG g_keyLatch = 0;         // nav keys kept hidden from the game until released
volatile LONG g_pauseReason = 0;      // 0 none, 1 game menu open, 2 game paused (stop flags), 3 loading (58A)
volatile LONG64 g_holdSince = 0;      // the open gesture is being held since (0 = not)
volatile LONG64 g_holdSeen = 0;
// First-launch "keep the top-right shortcuts?" popup (menu/overlayprompt.h, overlayprompt_calc.h). While g_promptOn is 1 the pad /
// keyboard feeds hand the menu buttons to the popup (g_promptPressed, N_* edges) and hide them from the game, like an open menu.
// It is only raised at a safe moment (idle title screen, or game time stopped) and dropped the moment that ends.
volatile LONG g_promptOn = 0;
volatile LONG g_promptPressed = 0;
// [Menu] OverlayKey (default F11): one press shows / hides the top-right reminder ([Menu] PauseHint, menu row 'Mod menu reminder
// (top-right)') and saves it. KeyFeed sets g_ovKeyReq on the press; the Present thread flips the setting.
volatile LONG g_ovKeyReq = 0;
bool g_ovKeyPrev = false;
volatile LONG g_ovKeySrc = 0;         // who asked for the flip: 1 OverlayKey, 2 the pad chord ([Menu] OverlayPad: View + D-pad Down)
volatile LONG64 g_opPadInputAt = 0;   // last pad input of any kind (buttons, sticks, triggers; PadFeed): the popup's "player idle" rule

struct PadSlot {
    uint32_t prev = 0;
    ULONGLONG holdStart = 0;
    bool holdFired = false;
    // triple-tap gesture
    int nTaps = 0;
    ULONGLONG tap0 = 0, lastTap = 0, synthUntil = 0;
    bool passHold = false;  // the press turned out to be a hold: the game sees it from now on
    volatile bool latch = false;  // keep the pad neutral for the game until every button is released
    bool ovEat = false;           // [Menu] OverlayPad: the chord's D-pad Down stays hidden from the game until released
    WORD maskHeld = 0;            // #9909: buttons a mask lease hid that are still held: stay hidden after the lease until released
    uint32_t loadHeld = 0;        // D-pad, X, Y held since a load (game_gate_calc.h LoadHeld): hidden from the game until released
    uint32_t modalSnap = 0;       // UO #14: bits held when the input modality switched to keyboard; inert for the menu until released
};
PadSlot g_pad[4];
menurepeat::State g_mrep[4];       // #137071 hold-to-repeat in game menus (pad input thread only)
menurepeat::StickState g_mstk[4];  // #138311 left stick = D-pad in game menus (pad input thread only)
volatile LONG g_mstkLogged = 0;
volatile LONG g_ovMenuGate = 0;  // #156832: overlay hide gate = game menu signal or control-off bit 0 only (no stop flags: the Training Practice freeze stops game time too)
volatile LONG g_gameMenuOpen = 0;  // PauseDetect (Present thread): a game menu is open (menu signal or pause stop flags)
volatile LONG g_gameMenuLive = 0;   // #192 PauseDetect: a game menu still holds the pad at this poll (StickPulseGate): left stick D-pad pulses only then
volatile LONG g_gameMenuStick = 0;  // #140978 PauseDetect: the game menu signal is on and game time runs (the player could walk): centre the left stick
const N3GameStateApi* volatile g_gsTool = nullptr;  // PauseDetect: the GameState tool, for the live flags at a pad read
bool g_stopPaused = false;          // PauseDetect: game time is stopped, a pause menu
volatile LONG g_loadPad = 0;        // PauseDetect: gamegate::LoadPad, a load runs or its signals are still on: no menu yet
volatile LONG g_mstkBlockLogged = 0;
volatile LONG g_mrepLogged = 0, g_loadHeldLogged = 0;
// UO open #14: input modality = the device the player is using (pad / keyboard), for the menu and overlays (#9's glyph / keycap
// hints follow InputModality()). It switches only on TRUSTED input: a press edge from the player's own device, never VPad's
// scripted pad or keys (they ride on the game's reads; menustate virtual_input tells which read carried them). They still drive
// the menu, they just never flip the modality. At the switch to keyboard every pad button / stick direction / trigger held right
// then is snapshotted into PadSlot::modalSnap, a release latch like PadSlot::latch: those bits give no menu press, repeat or
// held state until each one is released, so going back to the pad never fires a phantom A / Down from a button merely still held.
enum : LONG { MOD_PAD = 0, MOD_KEY = 1 };
volatile LONG g_modality = MOD_PAD;
volatile LONG g_modalitySwitches = 0;
bool (*volatile g_inputVirtual)(int dev, unsigned idx) = nullptr;  // menustate virtual_input: dev 0 = pad slot idx, 1 = keyboard
volatile LONG g_virtLogged = 0;    // #105941: one 'VPad input: modality locked' line per session
volatile LONG g_modalityLogged = 0; // #105941: flip log lines written (capped; flips need a real device change, so they are rare)
bool InputTrusted(int dev, unsigned idx, bool own) {  // own polls read the hardware directly (VPad is only in the game's import)
    auto f = g_inputVirtual;
    if (own || !f || !f(dev, idx)) return true;
    if (!InterlockedExchange(&g_virtLogged, 1))
        MLOG("VPad input: modality locked - virtual %s%u drives the menu but never switches input modality", dev ? "keyboard" : "pad slot ", dev ? 0u : idx);
    return false;
}
const char* KeyBitName(uint32_t k) {  // first pressed menu key, for the modality log
    static const struct { uint32_t bit; const char* name; } kN[] = {{K_TOGGLE, "menu key"}, {K_ESC, "Esc"}, {K_UP, "Up"}, {K_DOWN, "Down"},
        {K_LEFT, "Left"}, {K_RIGHT, "Right"}, {K_ENTER, "Enter"}, {K_NPENTER, "Num Enter"}, {K_BACKSP, "Backspace"}, {K_PAGEUP, "PgUp"},
        {K_PAGEDOWN, "PgDn"}, {K_TAB_PREV, "Q"}, {K_TAB_NEXT, "E"}, {K_SUB_PREV, "Z"}, {K_SUB_NEXT, "C"}, {K_HOME, "Home"}};
    for (const auto& n : kN)
        if (k & n.bit) return n.name;
    return "key";
}
bool ModalityLogSlot() {  // true while under the cap; the line at the cap says the rest are not logged
    const LONG n = InterlockedIncrement(&g_modalityLogged);
    if (n == 200) MLOG("input modality: 200 switches logged, further switches are not logged this session");
    return n < 200;
}
// #105887: KeyFeed (DirectInput thread / Present own poll) and PadFeed (XInput thread / Present own poll) may run on different
// threads. g_modalLock serialises the snapshot here against PadFeed's prev / modalSnap read-modify-write, so a release is never
// lost and the snapshot never reads a half-updated slot. Held for a few bit ops only; no calls, no C++ objects (PadFeed is __try).
SRWLOCK g_modalLock = SRWLOCK_INIT;
void ModalityToKey(uint32_t keys, bool own) {
    if (g_modality == MOD_KEY) return;
    AcquireSRWLockExclusive(&g_modalLock);
    const bool sw = g_modality != MOD_KEY;  // re-check under the lock: two key threads snapshot once
    if (sw) {
        for (PadSlot& s : g_pad) s.modalSnap = s.prev;  // snapshot once, at the switch; a later key press does not widen it
        InterlockedExchange(&g_modality, MOD_KEY);
    }
    ReleaseSRWLockExclusive(&g_modalLock);
    if (!sw) return;
    InterlockedIncrement(&g_modalitySwitches);
    if (ModalityLogSlot()) MLOG("input modality pad->key (%s, %s)", KeyBitName(keys), own ? "own keyboard poll" : "game keyboard read");
}
void ModalityToPad(DWORD idx, uint32_t bits, bool own) {
    g_mouseVisible = false;
    if (InterlockedExchange(&g_modality, MOD_PAD) == MOD_PAD) return;  // exchange: two pad threads flip (and log) once
    InterlockedIncrement(&g_modalitySwitches);
    if (ModalityLogSlot()) MLOG("input modality key->pad (pad slot %lu, buttons %06X, %s)", idx, bits, own ? "own pad poll" : "game pad read");
}
uint32_t g_keyPrev = 0;
// Escape triple-tap (same logic as the pad's Start gesture; DirectInput keyboard state is the only path the game reads Escape through)
int g_escTaps = 0;
ULONGLONG g_escTap0 = 0, g_escLast = 0, g_escSynth = 0;
ULONGLONG g_escMuteUntil = 0;  // after Escape closed the menu: the rest of a triple tap stays with the mod (never reaches the game)
bool g_escPass = false, g_escPrevDown = false;

ULONGLONG Now() { return GetTickCount64(); }
bool Alive(ULONGLONG t, ULONGLONG ms) { return t - (ULONGLONG)g_lastPresent < ms; }

uint32_t PadNav(uint32_t raw) {
    uint32_t n = 0;
    if (raw & (XINPUT_GAMEPAD_DPAD_UP | B_SU)) n |= N_UP;
    if (raw & (XINPUT_GAMEPAD_DPAD_DOWN | B_SD)) n |= N_DOWN;
    if (raw & (XINPUT_GAMEPAD_DPAD_LEFT | B_SL)) n |= N_LEFT;
    if (raw & (XINPUT_GAMEPAD_DPAD_RIGHT | B_SR)) n |= N_RIGHT;
    if (raw & XINPUT_GAMEPAD_A) n |= N_OK;
    if (raw & XINPUT_GAMEPAD_B) n |= N_BACK;
    if (raw & XINPUT_GAMEPAD_Y) n |= N_CLOSE;
    if (raw & XINPUT_GAMEPAD_BACK) n |= N_HOME;  // View / Create returns to the first page; Start no longer does
    if (raw & XINPUT_GAMEPAD_LEFT_SHOULDER) n |= N_TAB_PREV;
    if (raw & XINPUT_GAMEPAD_RIGHT_SHOULDER) n |= N_TAB_NEXT;
    if (raw & B_LT) n |= N_SUB_PREV;
    if (raw & B_RT) n |= N_SUB_NEXT;
    if (raw & XINPUT_GAMEPAD_X) n |= N_X;
    if (raw & XINPUT_GAMEPAD_START) n |= N_HELP;
    return n;
}
uint32_t KeyNav(uint32_t k) {
    uint32_t n = 0;
    if (k & K_UP) n |= N_UP;
    if (k & K_DOWN) n |= N_DOWN;
    if (k & K_LEFT) n |= N_LEFT;
    if (k & K_RIGHT) n |= N_RIGHT;
    if (k & (K_ENTER | K_NPENTER)) n |= N_OK;
    if (k & (K_ESC | K_BACKSP)) n |= N_BACK;
    if (k & K_PAGEUP) n |= N_PAGEUP;
    if (k & K_PAGEDOWN) n |= N_PAGEDOWN;
    if (k & K_TAB_PREV) n |= N_TAB_PREV;
    if (k & K_TAB_NEXT) n |= N_TAB_NEXT;
    if (k & K_SUB_PREV) n |= N_SUB_PREV;
    if (k & K_SUB_NEXT) n |= N_SUB_NEXT;
    if (k & K_HOME) n |= N_HOME;
    return n;
}

void Request(ULONGLONG t, LONG src) {
    for (PadSlot& s : g_pad) s.latch = true;
    g_toggleAt = (LONG64)t;
    g_toggleSrc = src;
    InterlockedExchange(&g_toggleReq, 1);
}

void ForceCloseIfDead(ULONGLONG t) {
    if (g_open && !Alive(t, 1500) && InterlockedExchange(&g_open, 0))
        MLOG("closed: the overlay stopped presenting for 1.5 s - game input passes through again");
    if (g_promptOn && !Alive(t, 1500) && InterlockedExchange(&g_promptOn, 0))
        MLOG("overlay prompt: the overlay stopped presenting for 1.5 s - game input passes through again");
    SyncFreeze();
}
