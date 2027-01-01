// hud_layout.h - "HUD layout": where every HUD part and meter of ours is, how big, on or off, as one code to copy, and a pasted one to look at, use and undo.
// The service "hudparts" (shared/abi/hudparts_abi.h): each mod says once where its own part keeps that; this file never asks a mod for more. The menu's own three parts (FPS
// counter, controller display, input display) are here too. What is in a code: hud_layout_calc.h. The page is a page kit one, shown by the menu like that of any mod.
// The layout before the last pasted one: Nioh3Menu_layout_before.txt beside Nioh3Menu.ini, also a code. The page runs in the Present thread. Included at the end of menu.cpp.
#pragma once
#include "../../shared/page_kit.h"
#include "hud_layout_calc.h"

namespace hudlay {
SRWLOCK g_lock = SRWLOCK_INIT;
N3HudPart g_part[kParts]; int g_parts = 0;             // g_lock; the rest is the page's, under the kit's lock
char g_ini[kParts][MAX_PATH], g_sec[kParts][32], g_name[kParts][32];
int g_kind = 0;
Layout g_new;
char g_say[200] = ""; bool g_good = true;
enum { kPgRoot = 1, kPgLook = 2 };
enum { kRwCopy = 1, kRwPaste, kRwUndo, kRwUse, kRwCancel, kRwPart = 100 };
constexpr uint32_t kWhite = 0x00DEE9EF, kDim = 0x007A848A, kGreen = 0x006CFF6C, kYellow = 0x0040E6FF, kOrange = 0x003C8CFF;

int32_t Add(const N3HudPart* p) {
    if (!p || !Fits(*p)) return 0;
    AcquireSRWLockExclusive(&g_lock);
    int i = 0; while (i < g_parts && g_part[i].number != p->number) ++i;
    const bool ok = i < kParts;
    if (ok) {
        if (i == g_parts) ++g_parts;
        N3HudPart& q = g_part[i]; q = *p; q.size = sizeof q;
        snprintf(g_name[i], sizeof g_name[i], "%s", p->name); q.name = g_name[i];
        if (p->ini) { snprintf(g_ini[i], sizeof g_ini[i], "%s", p->ini); q.ini = g_ini[i]; }
        if (p->section) { snprintf(g_sec[i], sizeof g_sec[i], "%s", p->section); q.section = g_sec[i]; }
    }
    ReleaseSRWLockExclusive(&g_lock);
    return ok;
}
inline const N3HudPartsApi kApi = {N3_SVC_HDR(N3HudPartsApi, N3_HUDPARTS_VERSION), Add};
int Copy(N3HudPart* out) {  // in the order of the numbers, whichever mod came first
    AcquireSRWLockShared(&g_lock); const int n = g_parts; for (int i = 0; i < n; ++i) out[i] = g_part[i]; ReleaseSRWLockShared(&g_lock);
    std::sort(out, out + n, [](const N3HudPart& a, const N3HudPart& b) { return a.number < b.number; });
    return n;
}

void Get(const N3HudPart& p, int32_t* v) {
    for (int k = 0; k < p.fields; ++k) {
        const N3HudField& f = p.field[k];
        int32_t x = f.def;
        if (p.get) x = p.get(k);
        else { char b[32]; GetPrivateProfileStringA(p.section, f.key, "", b, sizeof b, p.ini); if (b[0]) x = atoi(b); }
        v[k] = x < f.lo || x > f.hi ? f.def : x;
    }
}
bool Set(const N3HudPart& p, const int32_t* v, const int32_t* was) {
    if (p.set) return p.set(v, p.fields) != 0;
    bool ok = true;
    for (int k = 0; k < p.fields; ++k) if (v[k] != was[k]) { char b[16]; snprintf(b, sizeof b, "%d", v[k]); ok = WritePrivateProfileStringA(p.section, p.field[k].key, b, p.ini) && ok; }
    return ok;
}
Layout Now() {
    N3HudPart p[kParts]; Layout l; const int n = Copy(p);
    for (int i = 0; i < n; ++i) { int32_t v[N3HUD_FIELDS]; Get(p[i], v); l.p[l.n++] = Pack(p[i], v); }
    return l;
}
const Part* Find(const Layout& l, int number) { for (int i = 0; i < l.n; ++i) if (l.p[i].number == number) return &l.p[i]; return nullptr; }
int Wanted(const N3HudPart& d, const Layout& l, const int32_t* was, int32_t* v) {  // what a layout makes of a part; how many values change
    const Part* p = Find(l, d.number); int n = 0;
    for (int k = 0; k < d.fields; ++k) { v[k] = p && k < p->n ? Value(d.field[k], *p, k) : was[k]; n += v[k] != was[k]; }
    return n;
}
bool Use(const Layout& l, int* changed) {
    N3HudPart p[kParts]; const int n = Copy(p); bool ok = true; *changed = 0;
    for (int i = 0; i < n; ++i) {
        int32_t was[N3HUD_FIELDS], v[N3HUD_FIELDS]; Get(p[i], was);
        if (!Wanted(p[i], l, was, v)) continue;
        ++*changed; if (!Set(p[i], v, was)) { ok = false; if (menu::g_log) menu::g_log("HUD LAYOUT: %s could not be changed", p[i].name); }
    }
    return ok;
}
// ---- the way back ----
std::wstring BeforePath() {
    std::wstring p = menu::g_menuIni; const size_t dot = p.rfind(L'.');
    if (dot != std::wstring::npos) p.resize(dot);
    return p.empty() ? p : p + L"_layout_before.txt";
}
bool Before(Layout* l) {
    wchar_t t[N3CODE_TEXT] = L""; char b[N3CODE_TEXT] = ""; DWORD n = 0;
    HANDLE h = CreateFileW(BeforePath().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    ReadFile(h, b, sizeof b - 1, &n, nullptr); CloseHandle(h);
    for (DWORD i = 0; i < n; ++i) t[i] = (wchar_t)(unsigned char)b[i];
    char why[200]; Layout none;
    return codesvc::kCodes.read(g_kind, t, LayoutWalk, l ? l : &none, why, sizeof why) != 0;
}
bool Keep(Layout l) {
    static char code[N3CODE_TEXT]; DWORD w = 0; const DWORD n = (DWORD)codesvc::kCodes.write(g_kind, LayoutWalk, &l, code, sizeof code);
    if (!n || BeforePath().empty()) return false;
    HANDLE h = CreateFileW(BeforePath().c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const bool ok = WriteFile(h, code, n, &w, nullptr) && w == n; CloseHandle(h);
    if (menu::g_log) menu::g_log("HUD LAYOUT: the one before: %s", code);
    return ok;
}

// ---- the page ----
void Say(bool good, const char* fmt, ...) { va_list a; va_start(a, fmt); vsnprintf(g_say, sizeof g_say, fmt, a); va_end(a); g_good = good; }
void PutSay(N3PkSink* s) { for (const char* at = g_say; *at;) { int n = (int)strlen(at); if (n > 92) { n = 92; while (n > 40 && at[n] != ' ') --n; } n3pk_note(s, g_good ? kGreen : kOrange, "%.*s", n, at); at += n; while (*at == ' ') ++at; } }
bool g_hasBefore = false;  // looked at when the page opens and after a change, not with every picture
ULONGLONG g_seenAt = 0;  // the files are read twice a second for the page, and after every press; not with every picture
void Rows(N3Pk*, int page, N3PkSink* s) {
    static N3HudPart p[kParts]; static int32_t seen[kParts][N3HUD_FIELDS]; static int n = 0;
    if (const ULONGLONG t = GetTickCount64(); !g_seenAt || t - g_seenAt > 500) { g_seenAt = t; n = Copy(p); for (int i = 0; i < n; ++i) Get(p[i], seen[i]); }
    char a[48], b[48], t[112];
    n3pk_title(s, page == kPgLook ? "Pasted HUD layout" : "HUD layout");
    if (page != kPgLook) {
        n3pk_row(s, kRwCopy, kWhite, "Copy code", "A: copy");
        n3pk_row(s, kRwPaste, kWhite, "Paste code", "A: look at it");
        if (g_hasBefore) n3pk_row(s, kRwUndo, kWhite, "Undo: the layout before the pasted one", "A: do it");
        PutSay(s);
        n3pk_section(s, "Now on your screen");
        for (int i = 0; i < n; ++i) {
            n3pk_note(s, kWhite, "%s: %s", p[i].name, Short(p[i], seen[i], t, sizeof t));
        }
        return;
    }
    n3pk_row(s, kRwUse, kGreen, "Use this layout", "A: use it");
    n3pk_row(s, kRwCancel, kWhite, "Cancel", "A: nothing changes");
    PutSay(s);
    int change = 0;
    for (int i = 0; i < n; ++i) {
        const int32_t* const was = seen[i]; int32_t v[N3HUD_FIELDS];
        if (!Wanted(p[i], g_new, was, v)) continue;
        ++change; n3pk_section(s, p[i].name);
        for (int f = 0; f < p[i].fields; ++f) if (v[f] != was[f]) n3pk_note(s, kYellow, "%s: %s -> %s", p[i].field[f].label, Text(p[i].field[f], was[f], a, sizeof a), Text(p[i].field[f], v[f], b, sizeof b));
    }
    if (!change) { n3pk_section(s, "Changes"); n3pk_note(s, kDim, "None: your screen looks like this already."); }
    bool head = false;
    for (int i = 0; i < g_new.n; ++i) {
        int k = 0; while (k < n && p[k].number != g_new.p[i].number) ++k;
        if (k < n) continue;
        if (!head) { head = true; n3pk_section(s, "Skipped: its mod is not here"); }
        n3pk_note(s, kDim, "%s", NameOf(g_new.p[i].number, menu::HudPartNames()));
    }
}
void Act(N3Pk* k, int, int id, uint32_t action) {
    if (action == N3PG_LEFT || action == N3PG_RIGHT) return;
    int n = 0;
    switch (id) {
        case kRwCopy: { Layout l = Now(); g_good = codesvc::kCodes.copy(g_kind, LayoutWalk, &l, g_say, sizeof g_say) > 0; break; }
        case kRwPaste: g_good = codesvc::kCodes.paste(g_kind, LayoutWalk, &g_new, g_say, sizeof g_say) != 0; if (g_good) { g_say[0] = 0; n3pk_push(k, kPgLook); } break;
        case kRwUse:
            if (!Keep(Now())) { Say(false, "Not used: your layout of now could not be kept, the file cannot be written."); break; }
            Say(true, Use(g_new, &n) ? "This layout is used now. Undo is on this page." : "Used, but a part could not be changed.");
            if (menu::g_log) menu::g_log("HUD LAYOUT: a pasted one is used, %d parts change", n);
            g_hasBefore = Before(nullptr); n3pk_pop(k); break;
        case kRwCancel: g_say[0] = 0; n3pk_pop(k); break;
        case kRwUndo: { Layout l; if (!Before(&l)) { Say(false, "The layout before could not be read."); break; }
            Use(l, &n); DeleteFileW(BeforePath().c_str()); g_hasBefore = false; Say(true, "Your layout from before is back."); break; }
        default: break;
    }
}
const char* Help(N3Pk*, int, int id) {
    switch (id) {
        case kRwCopy: return "The place, size and on / off state of every part below, as one short message on the clipboard. Places are relative to the screen: it fits another resolution.";
        case kRwPaste: return "First copy the whole message you got (Ctrl + C). You see what it changes first, then you use it or not.";
        case kRwUndo: return "Everything the pasted layout changed goes back to where it was.";
        case kRwUse: return "Moves and sizes the parts listed here. You can undo it on the page before.";
        case kRwCancel: return "Your layout stays as it is.";
        default: return "";
    }
}
const N3PkDef kDef = {Rows, Act, Help, kPgRoot};
N3Pk g_kit;
N3PK_PROVIDER(HudLayPage, g_kit, "Menu", "HUD layout")
int Post(uint64_t session, uint64_t gen, uint32_t action) {  // opened anew: nothing of last time
    g_seenAt = 0;
    if (action == N3PG_OPEN || action == N3PG_RESUME) { g_say[0] = 0; g_hasBefore = Before(nullptr); if (action == N3PG_RESUME && g_kit.depth > 1) action = N3PG_OPEN; }
    return HudLayPage_post(session, gen, action);
}

// ---- the menu's own three ----
constexpr N3HudField kFps[] = {{"FPS counter", 0, N3HUD_ONOFF, 0, 1, 1, 0}, {"Corner", 0, N3HUD_CHOICE, 0, 3, 0, "Top left\0Top right\0Bottom left\0Bottom right\0"},
                               {"From the side", 0, N3HUD_PLACE, -1000, 1000, 0, 0}, {"From the top or bottom", 0, N3HUD_PLACE, -1000, 1000, 0, 0}, {"Size", 0, N3HUD_PERCENT, 50, 600, 100, 0}};
constexpr N3HudField kPad[] = {{"Controller display", 0, N3HUD_ONOFF, 0, 1, 0, 0}, {"Size", 0, N3HUD_PERCENT, 50, 400, 100, 0}, {"Moved left-right", 0, N3HUD_PERCENT, -100, 100, 0, 0},
                               {"Moved up-down", 0, N3HUD_PERCENT, -100, 100, 0, 0}, {"Opacity", 0, N3HUD_PERCENT, 20, 100, 45, 0}};
constexpr N3HudField kInput[] = {{"Input display", 0, N3HUD_ONOFF, 0, 1, 0, 0}, {"Side", 0, N3HUD_CHOICE, 0, 1, 0, "Left\0Right\0"}, {"Rows", 0, N3HUD_NUMBER, inputhist::kMinRows, inputhist::kMaxRows, 20, 0}};
int Wide() { RECT r; const HWND w = GetForegroundWindow(); return w && GetClientRect(w, &r) && r.right > 0 && r.bottom > 0 ? (int)(1080ll * r.right / r.bottom) : 1920; }  // the screen's width in the counter's pixels (1080 high)
int Mille(int v, int of) { return (int)((v * 1000ll + (v < 0 ? -of / 2 : of / 2)) / of); }
int32_t FpsGet(int32_t i) {
    const osd::OverlaySettings& o = osd::Overlay();
    return i == 0 ? o.fpsCounter != 0 : i == 1 ? o.pos : i == 2 ? Mille(osd::OffsetX(), Wide()) : i == 3 ? Mille(osd::OffsetY(), 1080) : (int)std::lround(o.scale * 100.f);
}
int32_t FpsSet(const int32_t* v, int32_t) {
    osd::OverlaySettings& o = osd::Overlay(); const int w = Wide();
    o.fpsCounter = v[0]; o.pos = v[1]; o.scale = (float)v[4] / 100.f;
    if (Mille(osd::OffsetX(), w) != v[2] || Mille(osd::OffsetY(), 1080) != v[3]) { o.offUser = true; o.offX = (int)((v[2] * (long long)w + 500) / 1000); o.offY = (int)((v[3] * 1080ll + 500) / 1000); }
    menu::g_dirty = true; return 1;
}
bool Own(const char* key, const char* text) {  // a row of the menu's own settings, as if the player had changed it
    for (int i = 0; i < menu::kConfigN; ++i) {
        if (strcmp(menu::kConfigSettings[i].key, key)) continue;
        menu::g_configValues.values[(size_t)i] = {text, true}; ++menu::g_configValues.editSeq[(size_t)i];
        return menu::ApplyConfigValue(i);
    }
    return false;
}
int32_t PadGet(int32_t i) { return i == 0 ? padviz::g_on != 0 : i == 1 ? padviz::g_size100 : i == 2 ? padviz::g_posX : i == 3 ? padviz::g_posY : padviz::g_opacity100; }
int32_t PadSet(const int32_t* v, int32_t n) {
    static const char* const k[] = {"ControllerDisplay", "ControllerDisplaySize", "ControllerDisplayX", "ControllerDisplayY", "ControllerDisplayOpacity"}; bool ok = true;
    for (int i = 0; i < n; ++i) if (PadGet(i) != v[i]) { char b[16]; if (i == 1 || i == 4) snprintf(b, sizeof b, "%d.%02d", v[i] / 100, v[i] % 100); else snprintf(b, sizeof b, "%d", v[i]); ok = Own(k[i], b) && ok; }
    return ok;
}
int32_t InputGet(int32_t i) { return i == 0 ? inputhist::g_on != 0 : i == 1 ? inputhist::g_side : inputhist::g_rows; }
int32_t InputSet(const int32_t* v, int32_t n) {
    static const char* const k[] = {"InputDisplay", "InputDisplaySide", "InputDisplayRows"}; bool ok = true;
    for (int i = 0; i < n; ++i) if (InputGet(i) != v[i]) { char b[16]; if (i == 1) snprintf(b, sizeof b, "%s", v[i] ? "Right" : "Left"); else snprintf(b, sizeof b, "%d", v[i]); ok = Own(k[i], b) && ok; }
    return ok;
}
template <int N> void AddOwn(int number, const char* name, const N3HudField (&f)[N], int32_t (*get)(int32_t), int32_t (*set)(const int32_t*, int32_t)) {
    const N3HudPart p = {(uint32_t)sizeof(N3HudPart), number, name, nullptr, nullptr, f, N, get, set}; Add(&p);
}
void Publish(const Nioh3CoreApi* c) {  // PublishNow of tool_services.h, before the mods load
    static N3PageProvider page = HudLayPage_provider; page.post = Post;
    AddOwn(N3HUD_P_FPS, "FPS counter", kFps, FpsGet, FpsSet); AddOwn(N3HUD_P_PAD, "Controller display", kPad, PadGet, PadSet); AddOwn(N3HUD_P_INPUT, "Input display", kInput, InputGet, InputSet);
    n3pk_init(&g_kit, &kDef); g_kind = codesvc::kCodes.add(&kKind);
    const int a = c->svc_publish(N3_HUDPARTS_SVC, N3_HUDPARTS_VERSION, &kApi, (uint32_t)sizeof kApi, "Menu"), b = c->svc_publish("page.HudLayout", N3PAGES_VERSION, &page, (uint32_t)sizeof page, "Menu");
    if (menu::g_log) menu::g_log("TOOLS: published hudparts v%d (%s), the page HUD layout (%s)", N3_HUDPARTS_VERSION, a ? "ok" : "REFUSED", b ? "ok" : "REFUSED");
}
}  // namespace hudlay
