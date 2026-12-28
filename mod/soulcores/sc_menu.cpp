// sc_menu.cpp - the Soul Cores tab (tools plan S25): "page.SoulCores", drawn by this DLL through common/page_kit.h, so it shows
// with Boss Rematch and Training off. Was Boss Rematch's 'Soul cores' sub page (963) + Soul core tuning (950) + overlay look (951)
// + Equip core list (952), drawn through sc_menu_host.h / sc_menu_bind.h (both gone). The rows, values and footers are the same
// code (soul_cores/soul_core_tuning_menu.h), now bound straight to this DLL's form code (forms.cpp) and swap (soulcores.cpp).
// Also here: the overlay text (sc_overlay.cpp draws it) and the opt-in F2 / Shift+F2 / F3 / F4 keys and the note key ([Spirit] SoulCoreHotkeys).
// page_kit.h is included by this translation unit only (its rule: one TU per DLL).
#include "sc_addon.h"
#include "sc_menu.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

#include "../common/page_kit.h"
#include "../common/input_link.h"
#include "../shared/soul_core_api.h"
#include "../soul_cores/soul_core_swap.h"
#include "soul_damage.h"

namespace addon {
namespace rematch {
namespace {
constexpr uint32_t cWhite = 0xFFFFFF, cGray = 0xB4B4B4, cDim = 0x7A7A7A, cGreen = 0x6CFF6C, cYellow = 0x40E6FF;

// ---- the few hosted-menu helpers the tuning menu calls, bound to page_kit / this DLL ----
void ToastF(uint32_t color, unsigned long long ms, const char* fmt, ...) {
    char b[160];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    pk::ToastF(color, (ULONGLONG)ms, "%s", b);
}
unsigned long long Ms() { return GetTickCount64(); }
void EnterPage(int page) { pk::Enter(page); }
// The swap entry points are this DLL's own (soulcores.cpp ScSwapExport); the tab never asks Training for them.
void* ScSwapFn(const char* name) { return ScSwapExport(name); }
namespace rcore {
inline const char* DlcLockRowName() { return "BUY DLC SUPPORT TEAM NINJA"; }
}

#define g_sel (pk::Sel())
#define g_msg (pk::Msg())
#define g_confirm (pk::Confirm())
#define g_uiPages (pk::Trail())
#include "../common/engine_paths.h"
#include "../soul_cores/soul_core_tuning_menu.h"

// ---- overlay text (sc_overlay.cpp thread). 0 = nothing to show (off, loading screen, no save / equipment not readable). ----
// TASK #137000: the soul core overlay lines (UI overlay thread).
int ScOverlayLinesImpl(char (*lines)[64], uint32_t* colors, int max) {
    if (max < 2 || !ScOverlayOn()) return 0;
    if (ScGameLoading()) return 0;  // TASK #138303 (human #138301): hidden on loading screens (game state byte [2], common/game_readers.h)
    uint16_t items[2] = {ScSlotItem(0), ScSlotItem(1)};
    // TASK #140454 (human #140434): a core whose only usable item lives in slots 2-3 is equipped there by Training and its d-pad
    // shortcut follows it (#140431: d-pad y -> slot 2 + y). Show that core on its d-pad line instead of dropping the line.
    for (int y = 0; y < 2; ++y) if (items[y] == 0xFFFF || !items[y]) items[y] = ScSlotItem(2 + y);
    uint32_t chr[2] = {};
    const bool eq = bosslog::FormCoreEquippedIds(chr);
    const bool forms = bosslog::SoulCoreForms(nullptr);
    int n = 0;
    for (int y = 0; y < 2; ++y) {
        if (items[y] == 0xFFFF || !items[y]) continue;
        const char* tag = ScOverlayTag(eq ? chr[y] : 0, forms);
        char name[48];  // TASK #137305 (human #137303): the yokai's name from the game's tables; 'Core <id>' until it is known
        if (ScCoreName(items[y], name, sizeof name)) snprintf(lines[n], 64, "%s | %s", name, tag);
        else snprintf(lines[n], 64, "Core %X | %s", items[y], tag);
        colors[n] = (tag[0] == 'S' || tag[0] == 'F') ? kScOvInk[0] : tag[1] && tag[0] != '?' ? kScOvInk[2] : kScOvInk[1];  // TASK #137543: '?' (not detected) white like #137000
        ++n;
    }
    return n;
}
// TASK #137007: size %, x / y per-mille, opacity %, box, font, then the panel COLORREF.
void ScOverlayLookImpl(int* v) { for (int w = 0; w < kScOvN; ++w) v[w] = ScOvGet(w); v[kScOvN] = (int)kScOvInk[3]; }

// ---- keys: human #135018 F2 next / Shift+F2 previous soul core pair, a key to note the pair (none at first); TASK #137007 F3 / F4 step Yang 1 / 2 call ----
// GH #309: opt-in ([Spirit] SoulCoreHotkeys = 1) so they never overwrite a player's equipped cores or collide with other mods (Nioh3SkillMod F2).
// Every ~33 ms on the page worker (the same thread as the rows, like Boss Rematch's UI worker before), menu open or closed.
// The keys: [Hotkey] in manifest.ini, read by the Input tool (only while the game is in front). Shift turns the direction.
void KeysTick() {
    static int s_hotkeys = -1;
    if (s_hotkeys < 0) s_hotkeys = IniInt(L"Spirit", L"SoulCoreHotkeys", 0) != 0 ? 1 : 0;
    if (!s_hotkeys || !ModOn()) return;
    static N3Key kPair, kFlag, kCall1, kCall2;
    const auto hit = [](N3Key& k, const char* key) { return N3KeyPressed(&k, "SoulCores", "Spirit", key) != 0; };
    const bool f2 = hit(kPair, "SoulCorePairKey"), note = hit(kFlag, "SoulCoreFlagKey"), f3 = hit(kCall1, "SoulCoreCall1Key"), f4 = hit(kCall2, "SoulCoreCall2Key");
    if (const char* why = N3InputWhy()) Log("SoulCores: %s", why);
    const uint32_t mods = f2 || f3 || f4 ? N3KeyState(f2 ? &kPair : f3 ? &kCall1 : &kCall2) : 0;
    const bool sh = (mods & N3IN_KEY_SHIFT) != 0;
    ScPairTickImpl(f2 && !sh, f2 && sh, note);
    // TASK #137543 (regression #137316 gap 4): Alt+F4 quits the game; it must not also flip Yang 2 (and save it) on the way out.
    const bool alt = (mods & N3IN_KEY_ALT) != 0;
    if (f3 && !alt) ScCallKey(0, sh);  // TASK #138484: Shift = back a step
    if (f4 && !alt) ScCallKey(1, sh);
    if (f2 || ((f3 || f4) && !alt)) ScOverlayKick();  // the overlay redraws now, not on its next 250 ms poll
}

// ---- the tab ----
constexpr int uSoulCores = 963;  // the root page (Boss Rematch's sub page id, kept)
constexpr int kItBack = -70;
constexpr int kItCc = 0xF4202;  // human 2026-12-10 / TASK #197465: crouch cancel trainer row ([CrouchCancel] On)
constexpr int kItDmg = 0xF4203;  // + SCD_SUMMON / SCD_FORM: soul core damage in % (soul_damage_game.h)
constexpr int kItSp = 0xF4205;  // second press of a transformation core ([SecondPress] On)
bool IsDmg(int item) { return item == kItDmg + SCD_SUMMON || item == kItDmg + SCD_FORM; }

int Items(int* out, int cap) {
    int n = 0;
    auto add = [&](int id) { if (n < cap) out[n++] = id; };
    const int p = pk::Page();
    if (p == uSoulTune || p == uSoulTuneAdv) { SctAddPage(p == uSoulTuneAdv, add); pk::ResetRows(add, p); }  // human #58117
    else if (p == uScOverlay) { add(kItScOverlay); for (int i = 0; i < kScOvN; ++i) add(kItScOvBase + i); pk::ResetRows(add, p); }  // TASK #137007
    else if (p == uScEquipList) ScListAddPage(add);  // human #176523
    else {
        ScEqAddRows(add);  // human #129277: Equip core slot / Equip core. Which cores, what they do, then the trainer, and the overlay's look last
        add(kItScForms);  // human #61869: Soul core transformations ON / OFF
        SctAddCoreRows(add);  // human #81220: per-core transformation ON / OFF
        add(kItSp);  // second press, right under what the cores do
        add(kItDmg + SCD_SUMMON); add(kItDmg + SCD_FORM);
        SctAddHubRow(add);  // Soul core tuning
        add(kItCc);  // crouch cancel trainer: wholly Soul Cores' (S25 user ruling), with or without Training
        ScOvAddRows(add);  // overlay on / off, overlay look
        pk::ResetRows(add, p);
        pk::ResetRows(add, 0);
    }
    if (n >= cap) n = cap - 1;
    out[n++] = kItBack;
    return n;
}
void Title(char* b, size_t n) {
    const int p = pk::Page();
    snprintf(b, n, "%s", p == uSoulTune ? "Soul core tuning (live, saved)" : p == uSoulTuneAdv ? "Soul core tuning - Advanced (live, saved)" : p == uScOverlay ? "Soul core overlay look (live, saved)"
                         : p == uScEquipList ? ScListTitle() : "Soul cores (live, saved)");
}
const char* Group(int item) {
    if (item == kItBack) return nullptr;
    if (item == kItSctAdv) return "More";
    const int p = pk::Page();
    if (p == uSoulTune || p == uSoulTuneAdv) return SctGroupOf(p == uSoulTuneAdv, item);
    return p == uSoulCores ? "Soul cores" : nullptr;
}
void CcToggle(int dir) {
    const int v = ScCcGet();
    const int on = ScCcSet(dir > 0 ? 1 : dir < 0 ? 0 : !v);
    Log("SoulCores: menu Crouch cancel -> %d", on);
    snprintf(g_msg, 256, "%s", on ? "Crouch cancel ON: throw a Summoning Seal, crouch to cancel it, then attack. The panel shows how many frames from the crouch to the attack (fewer is better). Saved."
                                  : "Crouch cancel OFF: no panel. Saved.");
}
void SpToggle(int dir) {
    const bool on = dir > 0 ? true : dir < 0 ? false : !bosslog::SecondPressOn();
    bosslog::SecondPressSet(on);
    snprintf(g_msg, 256, "%s", on ? "Second press ON: transform, then press the same button again while the yokai glows. Samurai: a harder last hit. Ninja: you jump out. Saved."
                                  : "Second press OFF: transformations work as before. Saved.");
}
void DmgSet(int which, int pct) {
    const int v = ScDmgSet(which, pct);
    if (ScDmgState() < 0) snprintf(g_msg, 256, "%s %d %%. Saved, but it needs the Combat tool, which is not there or does not know this game version.", which == SCD_FORM ? "Soul core transform damage" : "Soul core damage", v);
    else if (which == SCD_FORM) snprintf(g_msg, 256, "Soul core transform damage %d %%: the yokai's hits while you are transformed, everywhere. 100 %% = normal. Saved.", v);
    else snprintf(g_msg, 256, "Soul core damage %d %%: the hits of a summoned yokai, everywhere. 100 %% = normal. Saved.", v);
}
// "Reset this page" / "Reset this mod" (shared/abi/reset_abi.h). Equipped cores are not a setting: they stay.
int HubDiffer() {
    int k = !bosslog::SoulCoreForms(nullptr) + bosslog::FormCoreDiffer() + (ScCcGet() > 0) + bosslog::SecondPressOn() + ScOverlayOn();
    for (int i = 0; i < SCD_N; ++i) k += ScDmgGet(i) != ScdDefault(i);
    return k;
}
int ResetDiffer(int p) {
    const pk::Quiet q;
    if (p == uSoulCores) return HubDiffer();
    if (p == uSoulTune || p == uSoulTuneAdv) return SctDiffer(p == uSoulTuneAdv);
    if (p == uScOverlay) return ScOvDiffer() + ScOverlayOn();
    return p ? -1 : HubDiffer() + SctDiffer(false) + SctDiffer(true) + ScOvDiffer();
}
int ResetSet(int p) {
    const pk::Quiet q;
    if (!p || p == uSoulCores) {
        bosslog::SoulCoreFormsSet(1, nullptr);
        bosslog::FormCoreReset();
        for (int i = 0; i < SCD_N; ++i) ScDmgSet(i, ScdDefault(i));
        ScCcSet(0);
        if (bosslog::SecondPressOn()) bosslog::SecondPressSet(false);
    }
    if (!p || p == uSoulTune) SctReset(false);
    if (!p || p == uSoulTuneAdv) SctReset(true);
    if (!p || p == uScOverlay) ScOvReset();
    if (!p || p == uSoulCores || p == uScOverlay) ScOverlayOff();
    const int left = ResetDiffer(p);
    return left > 0 ? left : 0;
}
constexpr N3ResetOwner kResetOwner = {sizeof kResetOwner, 0, "SoulCores", "Soul Cores", "Equipped cores stay.", ResetDiffer, ResetSet, nullptr};
void Row(pk::Add& add, const int* it, int i, bool sel, const char* mk) {
    const int item = it[i];
    if (item == kItBack) { add(sel ? cWhite : cGray, sel, "%s Back   B / Esc / Backspace", mk); return; }
    if (item == kItCc) {
        const int v = ScCcGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s Crouch cancel: %s   A / Left / Right", mk, v < 0 ? "?" : v ? "ON" : "OFF");
        return;
    }
    if (item == kItSp) { add(sel ? cWhite : cGray, sel, "%s Second press: %s   A / Left / Right", mk, bosslog::SecondPressOn() ? "ON" : "OFF"); return; }
    if (IsDmg(item)) {
        const int w = item - kItDmg, v = ScDmgGet(w);
        add(sel ? cWhite : v != ScdDefault(w) ? cYellow : cGray, sel, "%s %s: %d %%   Left / Right%s", mk, w == SCD_FORM ? "Soul core transform damage" : "Soul core damage", v,
            ScDmgState() < 0 ? " (needs the Combat tool)" : "");
        return;
    }
    char text[sizeof(N3PageRow::text)]; uint32_t color = cGray;
    if (SctRowText(item, sel, mk, text, sizeof text, &color)) { if (text[0]) add(color, sel, "%s", text); else add(cDim, sel, "%s", mk); return; }
    add(sel ? cWhite : cGray, sel, "%s ?", mk);
}
void Footer(char* b, size_t n, const int* it, int count) {
    const int s = pk::Sel();
    const int item = s < 0 || !count ? 0 : it[s < count ? s : count - 1];
    const char* f = nullptr;
    if (s < 0) f = nullptr;
    else if (item == kItBack) f = "Back to the previous page (B / Esc / Backspace).";
    else if (item == kItCc) f = "ON: after you cancel a Summoning Seal throw with a crouch, a panel shows how many frames passed from the crouch to your next attack (fewer is better), with your best, average and last 5. OFF by default. Saved.";
    else if (item == kItSp) f = "Transformed: press the same soul core button again while the yokai glows. Samurai (orange): a harder last hit. Ninja (blue): you jump out, the yokai finishes alone. Test: only Yasha for now (ini, Cores). OFF by default. Saved.";
    else if (item == kItDmg + SCD_SUMMON) f = "Every soul core used as a summon (fast summon or the game's own): scales the HP damage its yokai deals, everywhere. Transformations use Soul core transform damage. 100% = normal, default 200% (2x). Saved.";
    else if (item == kItDmg + SCD_FORM) f = "Every soul core used as a transformation: scales the HP damage the yokai deals while you are transformed, everywhere. Summons use Soul core damage. 100% = normal, default 400% (4x). Saved.";
    else f = SctFooter(item);
    snprintf(b, n, "%s", g_msg[0] ? g_msg : f ? f : "");
}
void Change(int item, int dir) {
    if (item == kItCc) { CcToggle(dir); return; }
    if (item == kItSp) { SpToggle(dir); return; }
    if (IsDmg(item)) { const int w = item - kItDmg; DmgSet(w, ScdStep(ScDmgGet(w), dir)); return; }
    if (item == kItBack) return;  // A only
    SctChange(item, dir);
}
bool Act(int item) {
    if (item == kItBack) return pk::detail::BackAct();
    if (item == kItCc) { CcToggle(0); return false; }
    if (item == kItSp) { SpToggle(0); return false; }
    if (IsDmg(item)) { const int w = item - kItDmg; DmgSet(w, ScdStep(ScDmgGet(w), 0)); return false; }
    SctChange(item, 0);  // human #58117: opens the page / A = one step up
    return false;
}

const pk::Pages kPages = {
    "SoulCores", 1, {{nullptr, "Soul Cores", uSoulCores}, {nullptr, nullptr, 0}}, kItBack,
    Items, Row, Title, Footer, Group, Change, Act, nullptr, nullptr, KeysTick, nullptr, nullptr,
};

void ScLogV(const char* fmt, ...) {
    char b[512];
    va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    Log("%s", b);
}
DWORD WINAPI KeysThread(void*) {  // no Core v4 = no page worker: the keys still run
    for (;;) { KeysTick(); Sleep(33); }
}
}  // namespace

#undef g_sel
#undef g_msg
#undef g_confirm
#undef g_uiPages
}  // namespace rematch

int ScOverlayLines(char (*lines)[64], uint32_t* colors, int max) { return rematch::ScOverlayLinesImpl(lines, colors, max); }
void ScOverlayLook(int* v) { rematch::ScOverlayLookImpl(v); }
bool ScMenuOpen() { return pk::MenuOpen(); }
int ScMenuStart(const Nioh3CoreApi* core) {
    const int tabs = pk::Start(&rematch::kPages, core, rematch::ScLogV);
    pk::ResetStart(&rematch::kResetOwner, rematch::ScLogV);
    if (!tabs)
        if (HANDLE t = CreateThread(nullptr, 0, rematch::KeysThread, nullptr, 0, nullptr)) CloseHandle(t);
    return tabs;
}
}  // namespace addon
