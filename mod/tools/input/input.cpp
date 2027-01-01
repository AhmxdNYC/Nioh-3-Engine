// Nioh3Input.dll - the Input tool (service "input", shared/abi/input_abi.h; spec tools/README-tools.md).
// Hidden tool (Mods\Tools\Input, Tool=1): no tab, no [Mods] switch, no setting. It reads the controllers and the shortcuts for every mod.
// It hooks nothing and writes nothing in the game. Nobody asking = nothing happens; its one thread (common/pad_search.h: new controllers
// in empty slots) starts with the first question about the pads and sleeps when the questions stop.
//  - Shift shortcuts: tells the mod menu, whose hook has the game's keyboard, which keys are taken (hide_taken).
//  - Pads: XInput directly (common/xinput_raw.h, also the "Controller features" switch), one reading for everybody (common/pad_poll.h).
//  - Shortcuts: the [Hotkey] block of the asking mod's manifest and its settings file, whose places Core's module table knows.
//  - Rules: input_calc.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <utility>
#include <vector>
#include "../../n3engine/src/core_api.h"
#include "../../common/pad_poll.h"
#include "../../common/pad_search.h"
#include "../../common/xinput_raw.h"
#include "../../common/engine_paths.h"
#include "../../shared/abi/input_abi.h"
#include "../../shared/abi/modules_abi.h"
#include "../../shared/n3manifest.h"
#include "../../shared/start_line.h"
#include "../../shared/n3abort.h"
#include "input_calc.h"

namespace {
const Nioh3CoreApi* g_core;

void Log(int lvl, const char* fmt, ...) {
    char m[400];
    va_list a;
    if (!g_core || !g_core->log) return;
    va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a);
    g_core->log("Input", lvl, "%s", m);
}

// ---- pads ----
static_assert(sizeof(N3InputPad) == 16, "N3InputPad is XINPUT_STATE");
SRWLOCK g_reading = SRWLOCK_INIT;  // held by the one thread that asks XInput; g_poll belongs to it
SmPadPoll g_poll;
bool g_pollInit;
padsearch::Search g_search;  // the empty slots, so that no game thread waits while Windows searches all devices
SRWLOCK g_padLock = SRWLOCK_INIT;  // g_pads, g_padsAt: held for a copy only
N3InputPads g_pads;
uint64_t g_padsAt;

uint64_t Us() {
    static const LONGLONG hz = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint64_t)(t.QuadPart / hz * 1000000 + t.QuadPart % hz * 1000000 / hz);
}
bool LastPads(N3InputPads& p, uint32_t how, bool busy) {
    AcquireSRWLockShared(&g_padLock);
    p = g_pads;
    const uint64_t at = g_padsAt;
    ReleaseSRWLockShared(&g_padLock);
    const uint64_t now = Us();
    return n3input::UseLast((how & N3IN_PAD_NOW) != 0, p.reading != 0, now > at ? now - at : 0, busy);
}
void ReadPads(N3InputPads& p, uint32_t how, SmXgsFn xgs) {  // g_reading held
    const DWORD now = GetTickCount();
    if (!g_pollInit) {  // the first reading asks all four slots itself
        g_pollInit = true;
        SmPadPollInit(&g_poll);
        g_search.Start(xgs);
    } else if (g_search.state() != padsearch::kNo) {
        for (DWORD i = 0; i < 4; ++i) {
            if (g_poll.ok[i]) continue;
            g_poll.emptyHave[i] = !g_search.Found(i);  // empty: as if asked just now
            g_poll.emptyT[i] = now;
        }
    }
    if (how & N3IN_PAD_NOW) memset(g_poll.emptyHave, 0, sizeof g_poll.emptyHave);  // the empty slots too
    p = N3InputPads{};
    p.size = sizeof p;
    p.reading = g_pads.reading + 1;  // only this thread writes it
    if (!p.reading) p.reading = 1;
    SmPadPollTick(&g_poll, p.reading, now, xgs);
    for (DWORD i = 0; i < 4; ++i) {
        g_search.Use(i, g_poll.ok[i] != 0);
        if (!g_poll.ok[i]) g_search.Lost(i);
        else { p.connected |= 1u << i; memcpy(&p.pad[i], g_poll.st[i], sizeof p.pad[i]); }
    }
    AcquireSRWLockExclusive(&g_padLock);
    g_pads = p;
    g_padsAt = Us();
    ReleaseSRWLockExclusive(&g_padLock);
}
int32_t Pad(uint32_t how, N3InputPads* out) {
    if (!out || out->size < offsetof(N3InputPads, reading)) return -1;
    const uint32_t want = out->size;
    N3InputPads p{};
    const N3XInputGetStateFn xgs = N3XInputRaw();
    if (xgs && !LastPads(p, how, false)) {
        bool mine = TryAcquireSRWLockExclusive(&g_reading) != 0;
        if (mine || !LastPads(p, how, true)) {
            if (!mine) AcquireSRWLockExclusive(&g_reading);
            if (mine || !LastPads(p, how, false)) ReadPads(p, how, (SmXgsFn)xgs);  // waited: the other thread's reading may do
            ReleaseSRWLockExclusive(&g_reading);
        }
    }
    memcpy(out, &p, want < sizeof p ? want : sizeof p);
    out->size = want;
    if (!xgs) return -1;
    int32_t n = 0;
    for (int i = 0; i < 4; ++i) n += p.connected >> i & 1;
    return n;
}

// ---- shortcuts ----
struct Shortcut {
    std::string mod;
    n3m::Hotkey decl;
    std::wstring ini;
    n3input::KeyCombo chord;
    n3input::Press press;
    uint32_t read = 0;        // the settings file's version (IniFile::changes) that chord is from
    bool have = false;        // chord was read
    int dik = 0, dikVk = 0;   // the key's place on the keyboard (DirectInput's number), and the vk and layout it is from
    HKL layout = nullptr;
    bool watch = false;       // of the mod menu (watch()), not of the mod
    bool take = true;         // a Shift shortcut is kept from the game
    bool fresh = false;       // just asked for by its mod: the next look only says where the count stands (N3KeyPressed)
    uint64_t given = 0;       // give(): when
};
struct IniFile { std::wstring path; ULONGLONG looked = 0; FILETIME stamp{}; uint32_t changes = 0; };
SRWLOCK g_keyLock = SRWLOCK_INIT;
std::vector<Shortcut> g_keys;  // only grows; number = index + 1
std::vector<IniFile> g_inis;   // one date for all shortcuts of a mod
n3input::Takes g_takes;         // by index in g_keys; written under g_keyLock, read by the game's input thread without it
n3input::Hidden g_hidden;       // the game's input thread
n3input::Key g_board[256];      // by key code; g_keyLock

constexpr const char* kModKeys = "ModKeys";  // the section of Nioh3Engine.ini with the on / off key of each mod
constexpr uint64_t kGiveMs = 3000;

std::wstring W(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // section and key names: ASCII
std::string IniText(const std::wstring& ini, const std::string& sec, const std::string& key, const char* def) {
    wchar_t v[128] = L"";
    if (ini.empty()) return def;
    GetPrivateProfileStringW(W(sec).c_str(), W(key).c_str(), W(def).c_str(), v, 128, ini.c_str());
    std::string s;
    for (const wchar_t* c = v; *c; ++c) s += *c < 128 ? (char)*c : '?';
    return n3m::Trim(s);
}
std::string NameOf(const n3input::KeyCombo& c) {
    char name[24];
    if (!c.vk) return "off";
    if (c.vk >= '0' && c.vk <= '9') snprintf(name, sizeof name, "%c", c.vk);
    else n3key::Label(c.vk, name, sizeof name);
    return std::string(c.ctrl ? "Ctrl+" : "") + (c.shift ? "Shift+" : "") + (c.alt ? "Alt+" : "") + name;
}
void ReadKeyCombo(Shortcut& k) {
    const n3m::Hotkey& d = k.decl;
    const std::string raw = IniText(k.ini, d.section, d.key, d.def.c_str());
    n3input::KeyCombo c;
    const bool ok = n3input::ParseKeyCombo(raw, !d.shiftSection.empty() && n3input::SettingOn(IniText(k.ini, d.shiftSection, d.shiftKey, "1")), c);
    if (!ok) Log(N3_LOG_WARN, "INPUT: %s [%s] %s = %.40s: no such key, the shortcut is off", k.mod.c_str(), d.section.c_str(), d.key.c_str(), raw.c_str());
    for (const auto& w : d.when)
        if (!n3input::SettingOn(IniText(k.ini, w.first, w.second, "1"))) c = n3input::KeyCombo{};
    if (k.have && c == k.chord) return;
    const bool twin = k.watch && !d.section.empty() && d.section != kModKeys;  // the mod has the same one
    k.press.seen = false;  // a key that is down while the setting changes is no press
    k.chord = c;
    k.have = true;
    if (twin) return;
    Log(N3_LOG_INFO, "INPUT: %s, %s: %s", k.mod.c_str(), d.label.c_str(), NameOf(c).c_str());
    for (const auto& o : g_keys)
        if (&o != &k && !(o.watch && o.decl.section != kModKeys) && n3input::Together(o.chord, c))
            Log(N3_LOG_INFO, "INPUT: %s (%s, %s) and %s (%s, %s) share a key: one press does both", NameOf(c).c_str(), k.mod.c_str(), d.label.c_str(),
                NameOf(o.chord).c_str(), o.mod.c_str(), o.decl.label.c_str());
}
void Refresh(Shortcut& k) {
    const ULONGLONG now = GetTickCount64();
    IniFile* i = nullptr;
    for (auto& e : g_inis) if (e.path == k.ini) i = &e;
    if (!i) { g_inis.push_back(IniFile{}); i = &g_inis.back(); i->path = k.ini; }
    if (!i->changes || now - i->looked >= 1000) {
        i->looked = now;
        WIN32_FILE_ATTRIBUTE_DATA f{};
        if (k.ini.empty() || !GetFileAttributesExW(k.ini.c_str(), GetFileExInfoStandard, &f)) f = WIN32_FILE_ATTRIBUTE_DATA{};
        if (!i->changes || CompareFileTime(&f.ftLastWriteTime, &i->stamp)) { i->stamp = f.ftLastWriteTime; ++i->changes; }
    }
    if (k.have && k.read == i->changes) return;
    k.read = i->changes;
    ReadKeyCombo(k);
}
// Under g_keyLock. A mod asks for a dozen shortcuts in one game frame: which program is in front and Ctrl / Shift / Alt are asked once for
// all of them (kShareUs, as with the pads), a shortcut's own key every time.
struct { uint64_t at = 0; bool front = false; bool mod[3] = {}; HKL layout = nullptr; } g_now;
bool GameInFront() {
    const uint64_t us = Us();
    if (g_now.at && us - g_now.at < n3input::kShareUs) return g_now.front;
    DWORD pid = 0;
    const HWND fg = GetForegroundWindow();
    const DWORD tid = fg ? GetWindowThreadProcessId(fg, &pid) : 0;
    g_now.at = us;
    g_now.front = tid && pid == GetCurrentProcessId();
    if (g_now.front) g_now.layout = GetKeyboardLayout(tid);
    g_now.mod[0] = g_now.mod[1] = g_now.mod[2] = false;
    return g_now.front;
}
const n3input::Key& LookAt(int vk) {
    n3input::Key& k = g_board[vk & 255];
    const SHORT s = GetAsyncKeyState(vk);
    n3input::Look(k, GetTickCount64(), (s & 0x8000) != 0, (s & 1) != 0);
    return k;
}

const n3input::Key& LookAtMod(int vk) {  // VK_SHIFT 0x10, VK_CONTROL 0x11, VK_MENU 0x12; after GameInFront
    bool& have = g_now.mod[vk - VK_SHIFT];
    if (have) return g_board[vk];
    have = true;
    return LookAt(vk);
}

// Where the key of a shortcut is, as DirectInput numbers it: the scan code, + 0x80 for the second set (arrows, Insert ...). 0 = not known
int DikOf(int vk, HKL layout) {
    const UINT sc = MapVirtualKeyExW((UINT)vk, MAPVK_VK_TO_VSC_EX, layout), set = sc >> 8;
    return !(sc & 0x7F) || (sc & 0x80) || (set && set != 0xE0) ? 0 : (int)(sc & 0x7F) | (set ? 0x80 : 0);
}
void SetTake(Shortcut& k, bool front) {  // under g_keyLock
    const size_t i = (size_t)(&k - g_keys.data());
    if (i >= (size_t)n3input::kTakes) return;
    if (front && k.chord.shift && (k.dikVk != k.chord.vk || k.layout != g_now.layout)) {
        k.dikVk = k.chord.vk;
        k.layout = g_now.layout;
        k.dik = DikOf(k.dikVk, k.layout);
    }
    g_takes.v[i].store(front && k.take && k.dikVk == k.chord.vk ? n3input::Take(k.chord, k.dik, GetTickCount64()) : 0, std::memory_order_release);
}
int32_t HideTaken(uint8_t* keys, uint32_t size) { return keys && size == 256 ? n3input::HideTaken(g_takes, g_hidden, keys, GetTickCount64()) : 0; }

const N3ModuleInfo* ModuleOf(const char* mod) {
    const auto* t = static_cast<const N3ModulesApi*>(N3SvcGet(g_core, N3_MODULES_SVC, 1));
    for (int32_t i = 0; t && i < t->count(); ++i) {
        const N3ModuleInfo* m = t->get(i, offsetof(N3ModuleInfo, log));
        if (m && !strcmp(m->name, mod)) return m;
    }
    return nullptr;
}
bool ReadManifest(const wchar_t* folder, n3m::Manifest& out) {
    FILE* f = _wfopen((std::wstring(folder) + L"manifest.ini").c_str(), L"rb");
    if (!f) return false;
    std::string text(n3m::kMaxText + 1, '\0'), err;
    text.resize(fread(&text[0], 1, text.size(), f));
    fclose(f);
    return n3m::Parse(text, out, err);
}
std::wstring EngineIni() {
    wchar_t p[MAX_PATH * 2];
    if (!N3P_EngineExeW(p, MAX_PATH * 2)) return L"";
    const std::wstring s = p;
    return s.substr(0, s.find_last_of(L'\\') + 1) + L"Nioh3Engine.ini";
}
int32_t Find(const char* mod, const char* section, const char* key, bool watch) {  // under g_keyLock; it is made when it is new
    int32_t id = 0;
    const char* why = "not declared as a [Hotkey] in its manifest";
    for (size_t i = 0; i < g_keys.size() && !id; ++i)
        if (g_keys[i].watch == watch && g_keys[i].mod == mod && !_stricmp(g_keys[i].decl.section.c_str(), section) && !_stricmp(g_keys[i].decl.key.c_str(), key)) id = (int32_t)i + 1;
    if (!id) {
        n3m::Manifest m;
        const N3ModuleInfo* at = ModuleOf(mod);
        if (!at) why = "no such mod in the module list";
        else if (!ReadManifest(at->folder, m)) why = "its manifest cannot be read";
        else if (watch && !strcmp(section, kModKeys)) {
            if (!m.liveToggle) why = "it cannot be switched while the game runs";
            else {
                Shortcut k;
                k.mod = mod;
                k.decl.label = "on / off";
                k.decl.section = kModKeys;
                k.decl.key = mod;
                k.ini = EngineIni();
                k.watch = true;
                Refresh(k);
                g_keys.push_back(k);
                id = (int32_t)g_keys.size();
            }
        }
        else
            for (const auto& h : m.hotkeys)
                if (h.kind == n3m::kHkKey && !_stricmp(h.section.c_str(), section) && !_stricmp(h.key.c_str(), key)) {
                    Shortcut k;
                    k.mod = mod;
                    k.decl = h;
                    k.ini = at->ini;
                    k.watch = watch;
                    k.take = !watch || m.liveToggle;  // a mod the key cannot wake leaves it to the game
                    Refresh(k);
                    g_keys.push_back(k);
                    id = (int32_t)g_keys.size();
                    break;
                }
    }
    if (!id) Log(N3_LOG_WARN, "INPUT: shortcut [%s] %s of %s refused: %s", section, key, mod, why);
    return id;
}
int32_t Bind(const char* mod, const char* section, const char* key) {
    if (!mod || !section || !key) return 0;
    AcquireSRWLockExclusive(&g_keyLock);
    const int32_t id = Find(mod, section, key, false);
    if (id) g_keys[(size_t)id - 1].fresh = true;
    ReleaseSRWLockExclusive(&g_keyLock);
    return id;
}
int32_t Watch(const char* mod, const char* section, const char* key) {
    if (!mod || !section != !key) return 0;
    AcquireSRWLockExclusive(&g_keyLock);
    const int32_t id = Find(mod, section ? section : kModKeys, section ? key : mod, true);
    ReleaseSRWLockExclusive(&g_keyLock);
    return id;
}
int32_t Give(int32_t watched) {
    int32_t id = 0;
    AcquireSRWLockExclusive(&g_keyLock);
    if (watched > 0 && (size_t)watched <= g_keys.size() && g_keys[(size_t)watched - 1].watch && g_keys[(size_t)watched - 1].decl.section != kModKeys) {
        const Shortcut w = g_keys[(size_t)watched - 1];  // a copy: the list may grow
        id = Find(w.mod.c_str(), w.decl.section.c_str(), w.decl.key.c_str(), false);
        if (id) g_keys[(size_t)id - 1].given = GetTickCount64();
    }
    ReleaseSRWLockExclusive(&g_keyLock);
    return id ? 1 : 0;
}
uint32_t Pressed(int32_t shortcut) {
    uint32_t n = 0;
    AcquireSRWLockExclusive(&g_keyLock);
    if (shortcut > 0 && (size_t)shortcut <= g_keys.size()) {
        Shortcut& k = g_keys[(size_t)shortcut - 1];
        Refresh(k);
        const n3input::KeyCombo& c = k.chord;
        if (!c.vk) SetTake(k, false);
        else {
            const bool front = GameInFront();
            SetTake(k, front);
            n3input::Key& key = g_board[c.vk & 255];
            if (!front) key.known = false;  // what is pressed in another program is not ours
            bool down = front, lately = front;
            if (front) {
                const uint64_t now = GetTickCount64();
                for (const auto& m : {std::make_pair(c.ctrl, VK_CONTROL), std::make_pair(c.shift, VK_SHIFT), std::make_pair(c.alt, VK_MENU)})
                    if (m.first) { const n3input::Key& b = LookAtMod(m.second); down &= b.down; lately &= n3input::Lately(b, now); }
                down &= LookAt(c.vk).down;
                if (key.down) lately = down;  // only a tap that is over may have lost its Shift already
            }
            n3input::Step(k.press, GetTickCount64(), front, down, lately, key.presses);
        }
        if (k.fresh) k.fresh = false;
        else if (k.given) {
            if (GetTickCount64() - k.given <= kGiveMs) ++k.press.count;
            k.given = 0;
        }
        n = k.press.count;
    }
    ReleaseSRWLockExclusive(&g_keyLock);
    return n;
}
uint32_t State(int32_t shortcut) {
    uint32_t s = 0;
    AcquireSRWLockExclusive(&g_keyLock);
    if (shortcut > 0 && (size_t)shortcut <= g_keys.size()) {
        Shortcut& k = g_keys[(size_t)shortcut - 1];
        Refresh(k);
        const n3input::KeyCombo& c = k.chord;
        if (c.vk && GameInFront()) {
            const bool ctrl = LookAtMod(VK_CONTROL).down, shift = LookAtMod(VK_SHIFT).down, alt = LookAtMod(VK_MENU).down;
            if (LookAt(c.vk).down && (!c.ctrl || ctrl) && (!c.shift || shift) && (!c.alt || alt)) s |= N3IN_KEY_DOWN;
            s |= (ctrl ? N3IN_KEY_CTRL : 0u) | (shift ? N3IN_KEY_SHIFT : 0u) | (alt ? N3IN_KEY_ALT : 0u);
        }
        s |= (uint32_t)(c.vk & 255) << 8;
    }
    ReleaseSRWLockExclusive(&g_keyLock);
    return s;
}

const N3InputApi g_api = {N3_SVC_HDR(N3InputApi, N3_INPUT_VERSION), Pad, Bind, Pressed, State, HideTaken, Watch, Give};
}  // namespace

extern "C" __declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_CORE(api);
    N3Abort_Install(api, "Input", NULL);
    g_core = api;
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return N3_CANNOT_WORK(api, "this Core.dll is too old for tools (version 4 needed)");
    const int ok = api->svc_publish(N3_INPUT_SVC, N3_INPUT_VERSION, &g_api, (uint32_t)sizeof g_api, "Input");
    Log(ok ? N3_LOG_INFO : N3_LOG_WARN, "INPUT: service %s v%d %s", N3_INPUT_SVC, N3_INPUT_VERSION, ok ? "published" : "REFUSED (another owner holds the name)");
    return ok ? 7 : 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    return TRUE;
}
