// human #58117: 'Soul core tuning' page (LEFT soul core form start / exit look). Included by mod/soulcores/sc_menu.cpp inside addon::rematch (S25; was rematch.cpp, right after
// practice_stats_menu.h). Same helpers: g_msg, g_sel, g_uiPages, Log, colours. Game side: bosslog::SoulTune (soulcores/forms_api.inc) = the live globals the
// effect reads at use time (next LEFT use picks a change up) + WritePrivateProfileStringW to Nioh3SoulCores.ini [Spirit].
//   Player > Soul core tuning: A opens the page; on it Left / Right (A = Right) step the value.
constexpr int uSoulTune = 950, uSoulTuneAdv = 953;  // the values most players change / all others
constexpr int kItSctOpen = 0xE0000, kItSctBase = 0xE0010, kSctN = 35;
constexpr int kItSctAdv = 0xE00F1;  // opens uSoulTuneAdv
constexpr int kItSctBody = 0xE00F0;  // #177762 yokai body opacity (SealBodyOpacity). Not an overlay row.  // human #143831: row 34 = Fast summon yokai earlier  // human #143826: row 33 = Fast summon spawn left/right  // human #143782: row 32 = Fast summon spawn distance  // human #143572: row 31 = Fast summon your speed  // human #143486: row 30 = Extra shrink, huge forms  // human #143437: row 29 = Speed after last hit  // human #143310: see-through attacks row (29 Attack opacity) hidden from the menu  // TASK #143133 (human #143083/#143099/#143119/#143086): +4 form size rows (26 shrink, 27 shrink %, 28 scale attacks, 29 attack opacity)  // TASK #137323: +2 Fast summon startup / end pose speed rows (22, 23); TASK #136502: +1 Fast summon speed row (21); TASK #136492: +1 move sensitivity row (20); TASK #136113: +1 after-last-projectile row (19); TASK #135613: +4 exit rows (15-18);  // human #128855: +3 throw layers; #129070: row 14 = start + end speed together (menu-only, steps 11 and 6);  // kItSctBase + bosslog::SoulTune 'which' (0xE0000: no other range uses it)
bool IsSctItem(int item) { return item == kItSctOpen || (item >= kItSctBase && item < kItSctBase + kSctN); }
// human #61869: Player settings row 'Soul core transformations: ON/OFF' (bosslog::SoulCoreFormsSet, [Spirit] SoulCoreForms, default ON).
// OFF = the game's own soul cores, as if the form code were not there; live from the next use (a form already up ends normally).
constexpr int kItScForms = 0xE0100;
template <class Add> void SctAddHubRow(Add&& add) { add(kItSctOpen); }
// human #81220: per-core 'Soul transformation' rows (cores seen so far, id + d-pad direction): A / Left / Right flips transform ON / OFF
// (OFF = the game's own summon for that core). [Spirit] FormCoresOff.
constexpr int kItScCore = 0xE0200, kScCoreN = 12;  // two equipped + eight learned IDs + two pending unknown seals
bool IsScCoreItem(int item) { return item >= kItScCore && item < kItScCore + kScCoreN; }
// The two tuning pages: rows by value (kSctLabel), -1 = yokai body opacity. Every value is on one of them (last_hit_exit_offline.py).
struct SctGroup { const char* name; int n, rows[16]; };
const SctGroup kSctMain[] = {{"Fast summon", 8, {21, 31, 22, 23, 25, 34, 32, 33}}, {"Big forms", 3, {26, 27, 30}}, {"Moving", 1, {24}}};
const SctGroup kSctAdv[] = {{"Look and moving", 3, {-1, 28, 20}}, {"Transform", 7, {14, 11, 12, 5, 4, 7, 10}}, {"Turning back", 14, {6, 13, 29, 9, 16, 17, 18, 19, 15, 0, 1, 2, 3, 8}}};
int SctRowItem(int w) { return w < 0 ? kItSctBody : kItSctBase + w; }
template <class F> void SctEach(bool adv, F&& f) {  // f(group, item)
    const SctGroup* const g = adv ? kSctAdv : kSctMain;
    for (int k = 0; k < 3; ++k) for (int i = 0; i < g[k].n; ++i) f(g[k].name, SctRowItem(g[k].rows[i]));
}
template <class Add> void SctAddPage(bool adv, Add&& add) { SctEach(adv, [&](const char*, int item) { add(item); }); if (!adv) add(kItSctAdv); }
const char* SctGroupOf(bool adv, int item) { const char* n = nullptr; SctEach(adv, [&](const char* g, int it) { if (it == item) n = g; }); return n; }
// Two selectable seal placeholders exist immediately; learning replaces them with rows keyed by core ID.
template <class Add> void SctAddCoreRows(Add&& add) {
    uint32_t ids[kScCoreN]; int dirs[kScCoreN];
    const int n = bosslog::FormCoreSeen(ids, dirs, kScCoreN);
    for (int i = 0; i < n; ++i) add(kItScCore + i);
}
int ScCoreAt(int slot, uint32_t* id, int* dir) {
    uint32_t ids[kScCoreN]; int dirs[kScCoreN];
    const int n = bosslog::FormCoreSeen(ids, dirs, kScCoreN);
    if (slot < 0 || slot >= n) return 0;
    *id = ids[slot]; *dir = dirs[slot];
    return 1;
}
const char* const kSctLabel[kSctN] = {"Player reappears after:", "Exit smoke forward:", "Exit smoke sideways:", "Exit smoke repeat after:",
                                      "Player hides after:", "Transform speed:", "Exit tail speed:", "Freeze start smoke:", "Freeze end smoke:", "Exit after last hit starts:",
                                      "Crouch cancel window:", "Core toss speed:", "Toss speed-up max time:", "Exit speed blend time:", "Start + end speed:",
                                      "Hidden yokai exit:", "Exit no earlier than:", "Exit after a projectile:", "Exit at % of attack:", "After last projectile:", "Move sensitivity:", "Fast summon speed:",
                                      "Fast summon startup:", "Fast summon end pose:", "Move speed:", "Fast summon pose hold:",
                                      "Shrink big forms:", "Shrink by:", "Shrink attacks too:", "Speed after last hit:", "Extra shrink, huge:", "Fast summon your speed:", "Fast summon spawn distance:", "Fast summon spawn left/right:", "Fast summon yokai earlier:"};  // TASK #142639 (25)  // human #141255 Move speed (24)  // TASK #137323  // TASK #136502  // TASK #136492  // TASK #136113  // TASK #135613  // human #122288, #128855, #129054 plain names
const double kSctDefault[kSctN] = {100, 100, 0, 0, 400, 1.6, 2, 0, 0, 0, 200, 8, 1200, 250, 0, 1, 0, 0, 100, 0, 5, 0, 1, 6, 1500, 200, 1, 20, 1, 3, 15, 2, 0, 0, 0};
// The values of one page. 14 has none of its own.
template <class F> void SctValues(bool adv, F&& f) { SctEach(adv, [&](const char*, int item) { if (item != kItSctBase + 14) f(item == kItSctBody ? -1 : item - kItSctBase); }); }
int SctDiffer(bool adv) {  // of these: not at their default
    int k = 0;
    SctValues(adv, [&](int w) {
        const double d = w < 0 ? bosslog::SealBodyOpacityMenu(0) - 80 : bosslog::SoulTune(w, 0, nullptr) - kSctDefault[w];
        k += d > 1e-6 || d < -1e-6;
    });
    return k;
}
void SctReset(bool adv) { SctValues(adv, [](int w) { if (w < 0) bosslog::SealBodyOpacityMenu(2); else bosslog::SoulTune(w, 2, nullptr); }); }
// human #129070: row 14 has no own value; it steps Core toss speed (11) and Exit tail speed (6) one notch each, same direction.
constexpr int kSctBoth = 14;
void SctBothText(bool* live, bool* changed, char* b, size_t n) {
    bool l1 = true, l2 = true;
    const double toss = bosslog::SoulTune(11, 0, &l1), tail = bosslog::SoulTune(6, 0, &l2);
    if (live) *live = l1 && l2;
    if (changed) *changed = toss > kSctDefault[11] + 1e-6 || toss < kSctDefault[11] - 1e-6 || tail > kSctDefault[6] + 1e-6 || tail < kSctDefault[6] - 1e-6;
    snprintf(b, n, "toss x%d, exit x%.1f", toss <= 1 ? 1 : (int)toss, tail);
}
void SctValueText(int w, double v, char* b, size_t n) {
    if (w == 9 && v == -9999) snprintf(b, n, "Legacy close");
    else if (w == 10 && v <= 0) snprintf(b, n, "OFF");  // human #122288
    else if (w == 7 || w == 8 || w == 15) snprintf(b, n, "%s", v > 0 ? "ON" : "OFF");
    else if ((w == 17 && v < 0) || (w == 18 && v <= 0) || (w == 19 && v < 0)) snprintf(b, n, "OFF");  // TASK #135613 / #136113
    else if (w == 18) snprintf(b, n, "%d %%", (int)v);
    else if (w == 5 || w == 6) snprintf(b, n, "x%.1f", v);
    else if (w == 20) { if (v <= 1) snprintf(b, n, "x1 (game)"); else snprintf(b, n, "x%d", (int)v); }  // TASK #136492
    else if (w == 22 || w == 23) { if (v <= 1) snprintf(b, n, "OFF"); else snprintf(b, n, "x%.1f", v); }  // TASK #137323
    else if (w == 21) { if (v <= 0) snprintf(b, n, "90%% of Transform"); else snprintf(b, n, "x%.1f", v); }  // TASK #136502
    else if (w == 11) { if (v <= 1) snprintf(b, n, "x1 (off)"); else snprintf(b, n, "x%d", (int)v); }
    else if (w == 12 && v <= 0) snprintf(b, n, "OFF");
    else if (w == 25 && v <= 0) snprintf(b, n, "OFF (game)");  // TASK #142639
    else if (w == 26 || w == 28) snprintf(b, n, "%s", v > 0 ? "ON" : "OFF");  // TASK #143133
    else if (w == 27 || w == 30) snprintf(b, n, "%d %%", (int)v);  // human #143486
    else if (w == 31) { if (v <= 1) snprintf(b, n, "OFF"); else snprintf(b, n, "x%.1f", v); }  // human #143572
    else if (w == 34) { if (v <= 0) snprintf(b, n, "OFF (game)"); else snprintf(b, n, "%d frames earlier", (int)v); }  // human #143939
    else if (w == 33) { if (v == 0) snprintf(b, n, "game"); else snprintf(b, n, "%.0f cm %s", v < 0 ? -v : v, v < 0 ? "left" : "right"); }  // human #143826
    else if (w == 32) { if (v <= 0) snprintf(b, n, "game"); else snprintf(b, n, "+%.0f cm", v); }  // human #143782
    else if (w == 29) { if (v <= 1) snprintf(b, n, "OFF"); else snprintf(b, n, "x%.1f", v); }  // human #143437  // TASK #143133
    else if (w == 24) { if (v <= 0) snprintf(b, n, "OFF"); else snprintf(b, n, "%d cm/s", (int)v); }  // human screenshot #143867: Move speed is cm/s (FormSteerSpeed), was shown as ms
    else if (w == 1 || w == 2) snprintf(b, n, "%+d", (int)v);
    else if (w == 3 && v <= 0) snprintf(b, n, "OFF (once)");
    else snprintf(b, n, "%d ms", (int)v);
}
// human #129277: 'Equip core' rows (Player > Soul cores). Nioh3SoulCores.dll runs the shrine's own equip order on the game thread
// (SoulCoreEquip / SoulCoreEquipItem, soul_core_swap_game.h, looked up by ScSwapFn: Soul Cores' own code, never Training); these rows only pick a slot and a core and send one request on A.
// TASK #136129: when SoulCoreCatalog is present the picker is every soul core in the item master, not only ones this save owns.
#include "soul_core_swap.h"
constexpr int kItScEqSlot = 0xE0300, kItScEqCore = 0xE0301, kItScOverlay = 0xE0302;
constexpr int kItScEqYang2 = 0xE0304;  // human #176598. 0xE0303 is the overlay-look row.
bool IsScEqItem(int item) { return item == kItScEqSlot || item == kItScEqCore || item == kItScEqYang2 || item == kItScOverlay; }
bool IsScYangOpen(int item) { return item == kItScEqCore || item == kItScEqYang2; }
// TASK #137000 (human #136998 / #137004): small bottom-left gameplay overlay, one line per Yang slot '<yokai name> | S / FS / T / TM' ('Core <item>' until the name is known, #137305)
// (S = the game's own summon, FS = Fast summon (TASK #138484, human #138482), T = Transform, TM = Transform whose yokai the detection has seen move). [Menu] SoulCoreOverlay.
std::atomic<int> g_scOverlay{-1};
bool ScOverlayOn() { int v = g_scOverlay.load(); if (v < 0) { v = IniInt(L"Menu", L"SoulCoreOverlay", 0) ? 1 : 0; g_scOverlay.store(v); } return v != 0; }
const char* ScOverlayTag(uint32_t chr, bool formsOn) {
    if (!chr) return "?";
    const int c = bosslog::FormCoreCallGet(chr);
    if (c == SC_CALL_FAST_SUMMON) return "FS";  // TASK #138484: Fast summon runs on the game's summon path, forms ON or OFF
    if (!formsOn || sc_call_game_path(c)) return "S";
    return bosslog::FormCoreMoved(chr) ? "TM" : "T";
}
// TASK #137007 (human #137004): the overlay's look, on its own page (Player > Soul core overlay look), styled like the style meter rows.
// [Menu] SoulCoreOverlay* keys, live (the overlay thread reads them every repaint) and saved.
constexpr int uScOverlay = 951;
constexpr int kItScOvOpen = 0xE0303, kItScOvBase = 0xE0310, kScOvN = 6;
enum { kScOvSize = 0, kScOvX, kScOvY, kScOvAlpha, kScOvBox, kScOvFont };
struct ScOvRow { const char* label; const wchar_t* key; int def, kind, lo, hi; int steps[12]; const char* foot; };  // kind 0 on/off, 1 %, 4 per-mille (1% steps), 5 choice
const ScOvRow kScOv[kScOvN] = {
    {"Overlay size:", L"SoulCoreOverlaySize", 130, 1, 50, 400, {50, 60, 75, 85, 100, 115, 130, 150, 200, 260, 400, -1}, "Size of the soul core overlay text. 100% = the mod menu's text size; default 130%, up to 400% (human #144997: the test script uses 2x). Applies at once. Saved."},
    // TASK #138501 (human #138497): the overlay is centred under the game's left item HUD (its diamond centre is 9.2% across at 16:9, measured
    // live at 2560x1440); the key changed from SoulCoreOverlayX (left edge) so an old left-edge value is not read as a centre.
    {"Overlay left/right:", L"SoulCoreOverlayCenterX", 92, 4, 0, 1000, {}, "Where the overlay's centre sits across the screen: 0% = left edge, 100% = right edge; default 9.2% = under the item HUD on the left. 1% steps. Applies at once. Saved."},
    {"Overlay up/down:", L"SoulCoreOverlayY", 970, 4, 0, 1000, {}, "Where the overlay sits down the screen (its bottom edge): 0% = top, 100% = bottom. 1% steps. Applies at once. Saved."},
    {"Overlay opacity:", L"SoulCoreOverlayOpacity", 92, 1, 20, 100, {20, 30, 40, 50, 60, 70, 80, 90, 92, 100, -1}, "How see-through the whole overlay is. 100% = solid; default 92%. Applies at once. Saved."},
    {"Overlay background:", L"SoulCoreOverlayBox", 0, 0, 0, 1, {}, "ON = text on a dark panel. OFF = outlined text only, nothing behind it (like the style meter). Applies at once. Saved."},
    {"Overlay font:", L"SoulCoreOverlayFont", 3, 5, 0, 3, {}, "Letter style: Game (the style meter's letters: cream with a soft shadow, default), Normal (the menu's), Wide (more space between letters) or Bold (heavier strokes). Applies at once. Saved."},
};
const char* const kScOvFontName[4] = {"Normal", "Wide", "Bold", "Game"};  // TASK #138501: font 3 = Game
std::atomic<int> g_scOv[kScOvN];  // value + 1 (0 = not read from the ini yet)
bool IsScOvItem(int item) { return item == kItScOvOpen || (item >= kItScOvBase && item < kItScOvBase + kScOvN); }
int ScOvClamp(int w, int v) { return v < kScOv[w].lo ? kScOv[w].lo : v > kScOv[w].hi ? kScOv[w].hi : v; }
int ScOvGet(int w) {
    if (w < 0 || w >= kScOvN) return 0;
    int v = g_scOv[w].load();
    if (!v) { v = ScOvClamp(w, IniInt(L"Menu", kScOv[w].key, kScOv[w].def)) + 1; g_scOv[w].store(v); }
    return v - 1;
}
int ScOvSet(int w, int v) {
    v = ScOvClamp(w, v);
    g_scOv[w].store(v + 1);
    wchar_t t[16]; swprintf(t, 16, L"%d", v);
    WritePrivateProfileStringW(L"Menu", kScOv[w].key, t, IniPath());
    return v;
}
int ScOvDiffer() { int k = 0; for (int w = 0; w < kScOvN; ++w) k += ScOvGet(w) != kScOv[w].def; return k; }
void ScOvReset() { for (int w = 0; w < kScOvN; ++w) ScOvSet(w, kScOv[w].def); }
void ScOverlayOff() {  // default off (user 2026-11-26)
    g_scOverlay.store(0); WritePrivateProfileStringW(L"Menu", L"SoulCoreOverlay", L"0", IniPath()); }
int ScOvStep(int w, int v, int dir) {
    const int k = kScOv[w].kind;
    if (k == 0) return dir > 0 ? 1 : dir < 0 ? 0 : !v;
    if (k == 5) { const int span = kScOv[w].hi - kScOv[w].lo + 1, d = dir < 0 ? -1 : 1; return kScOv[w].lo + ((v - kScOv[w].lo + d) % span + span) % span; }
    if (k == 4) { const int x = (v + 5) / 10 * 10 + (dir < 0 ? -10 : 10); return ScOvClamp(w, x); }
    const int* st = kScOv[w].steps; int cnt = 0; while (cnt < 12 && st[cnt] >= 0) ++cnt;
    if (dir >= 0) { for (int i = 0; i < cnt; ++i) if (st[i] > v) return st[i]; return dir ? st[cnt - 1] : st[0]; }  // A past the top wraps
    for (int i = cnt - 1; i >= 0; --i) if (st[i] < v) return st[i];
    return st[0];
}
void ScOvValueText(int w, int v, char* b, size_t n) {
    const int k = kScOv[w].kind;
    if (k == 0) snprintf(b, n, "%s", v ? "ON" : "OFF");
    else if (k == 5) snprintf(b, n, "%s", kScOvFontName[v < 0 ? 0 : v > kScOv[w].hi ? kScOv[w].hi : v]);
    else if (k == 4) snprintf(b, n, "%d.%d %%", v / 10, v % 10);
    else snprintf(b, n, "%d %%", v);
}
// Overlay colours (COLORREF), the mod menu's: gray S, white T, green TM lines on its dark panel
const uint32_t kScOvInk[4] = {0xB4B4B4, 0xFFFFFF, 0x6CFF6C, 0x181210};
int g_scEqSlot = 0;
// human #176523: the 117-name chart as its own page. Ids sit above the overlay rows (0xE0310) and below sub-page opens (0xF1000).
constexpr int uScEquipList = 952;
constexpr int kItScListBase = 0xE2000, kScListMax = 256;
bool IsScListItem(int item) { return item >= kItScListBase && item < kItScListBase + kScListMax; }
uint32_t g_scEqPick = SCW_EMPTY;
int g_scEqSeq = -1;  // finished-request count when our request was sent (-1 = none outstanding)
struct ScEqState { uint32_t slots[SCW_NSLOT]; uint32_t idx[64]; uint16_t item[64]; int n; };
bool ScEqRead(ScEqState* st) {
    using F = int (*)(uint32_t*, uint32_t*, uint16_t*, int);
    const auto f = (F)ScSwapFn("SoulCoreState");
    st->n = f ? f(st->slots, st->idx, st->item, 64) : -1;
    return st->n >= 0;
}
template <class Add> void ScOvAddRows(Add&& add) {
    add(kItScOverlay);  // TASK #137000
    add(kItScOvOpen);  // TASK #137007: overlay look page
}
template <class Add> void ScEqAddRows(Add&& add) {
    if (!ScSwapFn("SoulCoreEquip")) return;  // swap engine not built in: no rows
    add(kItScEqCore); add(kItScEqYang2);  // human #176598: Yang 1 and Yang 2 each open the list
}
int ScEqItemOf(const ScEqState& st, uint32_t idx) { for (int i = 0; i < st.n; ++i) if (st.idx[i] == idx) return st.item[i]; return -1; }
struct ScCat { uint16_t ids[SCW_MAX_IDS]; int n; uint16_t slotItem[SCW_NSLOT]; };
bool ScCatRead(ScCat* c) {
    using F = int (*)(uint16_t*, int, uint16_t*);
    const auto f = (F)ScSwapFn("SoulCoreCatalog");
    if (!f) return false;
    const int n = f(c->ids, SCW_MAX_IDS, c->slotItem);
    if (n <= 0) return false;
    c->n = n > SCW_MAX_IDS ? SCW_MAX_IDS : n;
    return true;
}
// TASK #137305: the yokai name of a soul core item (SoulCoreName: the game's own tables + text). false = not known (yet).
bool ScCoreName(uint16_t item, char* out, int cap) {
    using F = int (*)(int, char*, int);
    const auto f = (F)ScSwapFn("SoulCoreName");
    if (cap > 0) out[0] = 0;
    return f && item && item != 0xFFFF && f(item, out, cap) > 0 && out[0];
}
// TASK #175369 (human #175367): Equip core and the per-core rows. Cache only, same table the overlay uses.
// SoulCoreName walks game tables on a miss (ScnFindChr). These rows redraw on the menu thread, so they must not (#65085).
// The game-thread prefetch fills SoulCoreNameCached. bySpawn 0 = soul-core item id, 1 = seal spawn id.
// No name yet: "core HEX", the same fallback the overlay uses.
void ScCoreMenuName(unsigned id, int bySpawn, char* out, int cap) {
    using F = int (*)(unsigned, int, char*, int);
    const auto f = (F)ScSwapFn("SoulCoreNameCached");
    char nm[48];
    if (cap < 2) { if (cap > 0) out[0] = 0; return; }
    if (id && id != 0xFFFFu && f && f(id, bySpawn, nm, (int)sizeof nm) > 0 && nm[0]) snprintf(out, (size_t)cap, "%s", nm);
    else snprintf(out, (size_t)cap, "core %X", id);
}
// Item id of the core in Yang slot y (0/1), 0xFFFF = empty or not readable.
uint16_t ScSlotItem(int y) {
    ScCat cat;
    if (ScCatRead(&cat)) return cat.slotItem[y];
    ScEqState st;
    if (!ScEqRead(&st)) return 0xFFFF;
    const int it = st.slots[y] != SCW_EMPTY ? ScEqItemOf(st, st.slots[y]) : -1;
    return it >= 0 ? (uint16_t)it : 0xFFFF;
}
// human #176523: chart order. Every core in the game, the one already in the chosen slot last (the chart's gold row).
// Cache-only names (ScCoreMenuName). This runs on the menu thread and must not walk game tables (#65085).
int ScListOrder(uint16_t* out, int cap) {
    if (!out || cap <= 0) return 0;
    uint16_t inItem = 0xFFFF;
    int nsrc = 0;
    const uint16_t* src = nullptr;
    uint16_t owned[64];
    ScCat cat;
    if (ScCatRead(&cat)) {
        src = cat.ids;
        nsrc = cat.n;
        if (g_scEqSlot >= 0 && g_scEqSlot < SCW_NSLOT) inItem = cat.slotItem[g_scEqSlot];
    } else {
        ScEqState st;
        if (!ScEqRead(&st) || st.n <= 0) return 0;
        nsrc = st.n < 64 ? st.n : 64;
        for (int i = 0; i < nsrc; ++i) owned[i] = st.item[i];
        src = owned;
        if (g_scEqSlot >= 0 && g_scEqSlot < SCW_NSLOT && st.slots[g_scEqSlot] != SCW_EMPTY) {
            const int it = ScEqItemOf(st, st.slots[g_scEqSlot]);
            if (it >= 0) inItem = (uint16_t)it;
        }
    }
    int n = 0;
    bool saw = false;
    for (int i = 0; i < nsrc && n < cap; ++i) {
        if (inItem != 0xFFFF && src[i] == inItem) { saw = true; continue; }
        out[n++] = src[i];
    }
    if (saw && inItem != 0xFFFF && n < cap) out[n++] = inItem;
    return n;
}
const char* ScListTitle() {
    static char b[64];
    uint16_t ids[kScListMax];
    const int n = ScListOrder(ids, kScListMax);
    char sn[16]; ScwSlotName(g_scEqSlot, sn, sizeof sn);
    if (n > 0) snprintf(b, sizeof b, "%s soul cores (%d)", sn, n);
    else snprintf(b, sizeof b, "%s soul cores", sn);
    return b;
}
int ScListSlotOf(uint16_t id) {
    ScCat cat;
    if (ScCatRead(&cat)) {
        for (int s = 0; s < SCW_NSLOT; ++s) if (cat.slotItem[s] == id) return s;
        return -1;
    }
    ScEqState st;
    if (!ScEqRead(&st)) return -1;
    for (int s = 0; s < SCW_NSLOT; ++s) {
        if (st.slots[s] == SCW_EMPTY) continue;
        const int it = ScEqItemOf(st, st.slots[s]);
        if (it >= 0 && (uint16_t)it == id) return s;
    }
    return -1;
}
const char* ScListDlcFor(int item) {
    if (!IsScListItem(item)) return nullptr;
    uint16_t ids[kScListMax];
    const int n = ScListOrder(ids, kScListMax);
    const int ix = item - kItScListBase;
    return (ix >= 0 && ix < n) ? DlcLockCoreItem((int)ids[ix]) : nullptr;
}
bool ScEqSendItem(uint16_t itemId) {
    if (const char* dlc = DlcLockCoreItem((int)itemId)) {
        snprintf(g_msg, 256, "%s", dlc);
        Log("Rematch: Equip core item %X refused: %s", (unsigned)itemId, dlc);
        return true;
    }
    char sn[16]; ScwSlotName(g_scEqSlot, sn, sizeof sn);
    char nm[48]; ScCoreMenuName(itemId, 0, nm, sizeof nm);
    if (ScListSlotOf(itemId) == g_scEqSlot) {
        snprintf(g_msg, 256, "%s is already in %s.", nm, sn);
        Log("Rematch: menu Equip core list %s (%X) already in %s (human #176523)", nm, (unsigned)itemId, sn);
        return true;
    }
    using E = int (*)(int, int); using R = int (*)(int*);
    const auto eq = (E)ScSwapFn("SoulCoreEquipItem");
    const auto res = (R)ScSwapFn("SoulCoreEquipResult");
    int seq = 0; if (res) res(&seq);
    int q = eq ? eq(g_scEqSlot, (int)itemId) : -1;
    if (q < 0) {
        ScEqState st;
        const auto eqi = (E)ScSwapFn("SoulCoreEquip");
        int idx = -1;
        if (eqi && ScEqRead(&st)) {
            for (int i = 0; i < st.n; ++i) if (st.item[i] == itemId) { idx = (int)st.idx[i]; break; }
        }
        if (idx >= 0) q = eqi(g_scEqSlot, idx);
    }
    if (q == 1) g_scEqSeq = seq;
    Log("Rematch: menu Equip core list %s (%X) into %s -> %d (human #176523)", nm, (unsigned)itemId, sn, q);
    if (q == 1) snprintf(g_msg, 256, "Equipping %s into %s...", nm, sn);
    else snprintf(g_msg, 256, "%s", q == 0 ? "A core change is already running; try again in a moment." : "Soul Cores cannot equip cores on this game version.");
    return true;
}
template <class Add> void ScListAddPage(Add&& add) {
    uint16_t ids[kScListMax];
    const int n = ScListOrder(ids, kScListMax);
    for (int i = 0; i < n; ++i) add(kItScListBase + i);
}
// TASK #137007: overlay look rows (A / Left / Right). The open row enters uScOverlay.
bool ScOvChange(int item, int dir) {
    if (!IsScOvItem(item)) return false;
    if (item == kItScOvOpen) {
        if (dir) return true;  // the open row has no value
        EnterPage(uScOverlay);
        Log("Rematch: Soul core overlay look page opened (TASK #137007)");
        return true;
    }
    const int w = item - kItScOvBase, cur = ScOvGet(w);
    const int v = ScOvSet(w, ScOvStep(w, cur, dir));
    char t[24]; ScOvValueText(w, v, t, sizeof t);
    Log("Rematch: menu %s -> %d (TASK #137007)", kScOv[w].label, v);
    snprintf(g_msg, 256, "%s %s. Applies now. Saved.", kScOv[w].label, t);
    return true;
}
bool ScOvRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsScOvItem(item)) return false;
    if (item == kItScOvOpen) { snprintf(buf, n, "%s Soul core overlay look   A: open", mk); *color = sel ? cWhite : cGray; return true; }
    const int w = item - kItScOvBase, v = ScOvGet(w);
    char t[24]; ScOvValueText(w, v, t, sizeof t);
    snprintf(buf, n, "%s %-22s %-12s Left / Right", mk, kScOv[w].label, t);
    *color = sel ? cWhite : v != kScOv[w].def ? cYellow : cGray;
    return true;
}
const char* ScOvFooter(int item) {
    if (item == kItScOvOpen) return "Size, place, opacity, background and letters of the soul core overlay (bottom left while you play). F2 changes the core pair, F3 / F4 step Yang 1 / Yang 2 through Summon, Transform and Fast summon (Shift+F3 / Shift+F4 step back).";
    if (item >= kItScOvBase && item < kItScOvBase + kScOvN) return kScOv[item - kItScOvBase].foot;
    return nullptr;
}
// TASK #137007 (human #137004): F3 / F4 change the call of the core in Yang slot 1 / 2. Transform never picks 'moves': the detection decides
// (TASK #136987). TASK #141276 (human #141268: 'I don't think it toggles fast summon and sometimes toggles don't change stuff'): F3 / F4 used to
// flip Transform <-> a summon kind remembered per core ([Spirit] FormCoreSummonKinds), so one core flipped Transform <-> Summon and the next
// Transform <-> Fast summon, and Fast summon was only reachable with Shift. Now every core steps through the same three calls as the menu row
// (sc_call_step): F3 / F4 = Summon -> Transform -> Fast summon -> Summon, Shift+F3 / Shift+F4 = the other way. No per-core memory.
void ScCallKey(int y, bool back = false) {
    uint32_t chr[2] = {};
    const bool eq = bosslog::FormCoreEquippedIds(chr);
    const uint16_t item = ScSlotItem(y);
    if (!eq || !chr[y]) {
        if (item == 0xFFFF || !item) ToastF(cYellow, 3000, "Yang %d: no soul core in this slot.", y + 1);
        else ToastF(cYellow, 3000, "Yang %d (core %X): not detected yet. Load into the game first, then press F%d again.", y + 1, item, y + 3);
        Log("Rematch: F%d soul core call: Yang %d not detected (eq=%d id=%X core item %X, TASK #137007)", y + 3, y + 1, eq ? 1 : 0, chr[y], item);
        return;
    }
    const uint32_t id = chr[y];
    const int cur = bosslog::FormCoreCallGet(id);
    const int want = sc_call_step(cur, back ? -1 : 1);
    const int now = bosslog::FormCoreCallSet(id, want);
    const bool forms = bosslog::SoulCoreForms(nullptr);
    Log("Rematch: %sF%d Yang %d core %X (core item %X): %s -> %s (TASK #137007/#138484)", back ? "Shift+" : "", y + 3, y + 1, id, item, sc_call_name(cur), sc_call_name(now));
    const char* what = sc_call_forms(now) ? "Transform" : now == SC_CALL_FAST_SUMMON ? "Fast summon" : "Summon";
    if (sc_call_forms(now) && !forms) ToastF(cYellow, 4000, "Yang %d core %X: Transform (saved), but Soul core transformations is OFF in the menu.", y + 1, item);
    else if (now == want) ToastF(sc_call_forms(now) ? cGreen : cWhite, 3000, "Yang %d core %X: %s from the next use.", y + 1, item, what);
    else ToastF(cYellow, 4000, "Yang %d core %X: stays %s (the saved core list is full).", y + 1, item, what);
}
bool ScEqChange(int item, int dir) {
    if (ScOvChange(item, dir)) return true;  // TASK #137007
    if (IsScListItem(item)) {  // human #176523: A on a name equips it. Left / Right do nothing. Opening the page does not.
        if (dir) return true;
        uint16_t ids[kScListMax];
        const int n = ScListOrder(ids, kScListMax);
        const int ix = item - kItScListBase;
        if (ix < 0 || ix >= n) return true;
        return ScEqSendItem(ids[ix]);
    }
    if (!IsScEqItem(item)) return false;
    if (item == kItScOverlay) {  // TASK #137000: A flips, Left OFF, Right ON
        const bool v = dir > 0 ? true : dir < 0 ? false : !ScOverlayOn();
        g_scOverlay.store(v ? 1 : 0);
        WritePrivateProfileStringW(L"Menu", L"SoulCoreOverlay", v ? L"1" : L"0", IniPath());
        Log("Rematch: soul core overlay %s (TASK #137000)", v ? "ON" : "OFF");
        snprintf(g_msg, 256, v ? "Soul core overlay ON: bottom left, one line per Yang slot. Saved." : "Soul core overlay OFF. Saved.");
        return true;
    }
    if (IsScYangOpen(item)) {  // human #176598: A on Yang 1 or Yang 2 opens that slot's list. Left / Right do not equip.
        if (dir) return true;
        g_scEqSlot = item == kItScEqYang2 ? 1 : 0;
        if (!g_uiPages.Enter(uScEquipList, g_sel)) return true;
        uint16_t ids[kScListMax];
        const int n = ScListOrder(ids, kScListMax);
        g_sel = n > 0 ? n - 1 : 0;
        g_msg[0] = 0; g_confirm = -9;
        char sn[16]; ScwSlotName(g_scEqSlot, sn, sizeof sn);
        Log("Rematch: Equip Soul Cores list opened for %s (%d cores, human #176598)", sn, n);
        return true;
    }
    ScEqState st;
    if (!ScEqRead(&st)) { snprintf(g_msg, 256, "Soul cores cannot be read right now (load a save first)."); return true; }
    if (item == kItScEqSlot) {
        g_scEqSlot = ((g_scEqSlot + (dir ? dir : 1)) % SCW_NSLOT + SCW_NSLOT) % SCW_NSLOT;
        g_scEqPick = SCW_EMPTY; g_msg[0] = 0;
        return true;
    }
    return false;
}
void ScEqPoll() {  // finished request -> message (called from the row text, menu thread)
    if (g_scEqSeq < 0) return;
    using R = int (*)(int*);
    const auto res = (R)ScSwapFn("SoulCoreEquipResult");
    int seq = 0; const int r = res ? res(&seq) : SCW_FAULT;
    if (res && seq == g_scEqSeq) return;
    g_scEqSeq = -1; g_scEqPick = SCW_EMPTY;
    if (r == SCW_DONE) {  // TASK #137000: finish like F2 (full spirit gauge, a toast), so a menu pick is ready to use at once
        char rep[256]; Command("spirit gauge max", rep, sizeof rep);
        Log("Rematch: menu Equip core done; %s (TASK #137000)", rep);
        ToastF(cGreen, 4000, "Soul core equipped. Spirit gauge full.");
    }
    snprintf(g_msg, 256, "%s", r == SCW_DONE ? "Core equipped. The d-pad shortcut moved to the new core." : r == SCW_REFUSED ? "The game refused that core for this slot (same as at a shrine)."
             : r == SCW_SAME ? "That core is already in this slot." : r == SCW_NO_GAME ? "No save loaded: nothing changed."
             : r == SCW_NO_ADD ? "That core is not in this save, and it could not be added, so nothing was equipped."
             : "Core change failed: nothing more was done (see Nioh3SoulCores.log).");
}
bool ScEqRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (ScOvRowText(item, sel, mk, buf, n, color)) return true;  // TASK #137007
    if (IsScListItem(item)) {  // human #176523: one numbered name. Gold = already equipped, same mark as the chart.
        ScEqPoll();
        uint16_t ids[kScListMax];
        const int cnt = ScListOrder(ids, kScListMax);
        const int ix = item - kItScListBase;
        if (ix < 0 || ix >= cnt) { snprintf(buf, n, "%s", mk); *color = cDim; return true; }
        char nm[48]; ScCoreMenuName(ids[ix], 0, nm, sizeof nm);
        const char* dlc = DlcLockCoreItem((int)ids[ix]);
        const int where = ScListSlotOf(ids[ix]);
        if (dlc) {
            if (where >= 0) {
                char sn[16]; ScwSlotName(where, sn, sizeof sn);
                snprintf(buf, n, "%s X %3d. %s   equipped in %s", mk, ix + 1, rcore::DlcLockRowName(), sn);
            } else {
                snprintf(buf, n, "%s X %3d. %s", mk, ix + 1, rcore::DlcLockRowName());
            }
            *color = sel ? cWhite : cDim;
        } else if (where >= 0) {
            char sn[16]; ScwSlotName(where, sn, sizeof sn);
            snprintf(buf, n, "%s %3d. %s   equipped in %s", mk, ix + 1, nm, sn);
            *color = where == g_scEqSlot ? cYellow : cGreen;
        } else {
            snprintf(buf, n, "%s %3d. %s", mk, ix + 1, nm);
            *color = sel ? cWhite : cGray;
        }
        return true;
    }
    if (!IsScEqItem(item)) return false;
    if (item == kItScOverlay) {  // TASK #137000
        const bool v = ScOverlayOn();
        snprintf(buf, n, "%s Soul core overlay: %s   A / Left / Right", mk, v ? "ON" : "OFF");
        *color = sel ? cWhite : v ? cGray : cYellow;
        return true;
    }
    ScEqPoll();
    ScEqState st; const bool ok = ScEqRead(&st);
    char sn[16]; ScwSlotName(g_scEqSlot, sn, sizeof sn);
    ScCat cat; const bool catOk = ScCatRead(&cat);
    if (IsScYangOpen(item)) {  // human #176598: the name in this slot, then A opens the list for it
        const int slot = item == kItScEqYang2 ? 1 : 0;
        char slotName[16]; ScwSlotName(slot, slotName, sizeof slotName);
        char now[48];
        if (catOk && cat.slotItem[slot] != 0xFFFF) ScCoreMenuName(cat.slotItem[slot], 0, now, sizeof now);
        else if (ok && st.slots[slot] != SCW_EMPTY) {
            const int it = ScEqItemOf(st, st.slots[slot]);
            if (it >= 0) ScCoreMenuName((unsigned)it, 0, now, sizeof now);
            else snprintf(now, sizeof now, "?");
        } else snprintf(now, sizeof now, "%s", ok ? "empty" : "not readable");
        snprintf(buf, n, "%s %s   %s   A: open", mk, slotName, now);
        *color = sel ? cWhite : cGray;
        return true;
    }
    if (item == kItScEqSlot) {
        const uint32_t cur = ok ? st.slots[g_scEqSlot] : SCW_EMPTY;
        const int it = ok && cur != SCW_EMPTY ? ScEqItemOf(st, cur) : -1;
        char now[48];
        if (catOk && cat.slotItem[g_scEqSlot] != 0xFFFF) ScCoreMenuName(cat.slotItem[g_scEqSlot], 0, now, sizeof now);
        else if (it >= 0) ScCoreMenuName((unsigned)it, 0, now, sizeof now);
        else snprintf(now, sizeof now, "%s", cur == SCW_EMPTY ? "empty" : "?");
        snprintf(buf, n, "%s Equip core slot: %s (now %s)   Left / Right", mk, sn, ok ? now : "not readable");
        *color = sel ? cWhite : ok ? cGray : cDim;
        return true;
    }
    snprintf(buf, n, "%s", mk);
    *color = cDim;
    return true;
}
// human #135018: hands-on pair stepping from the keyboard (no menu, no chat). F2 = next pair (TASK #136451: every soul core in the game when
// SoulCoreCatalog when ready, else owned cores; distinct items, list order, wraps after the last)
// into Yang 1 + Yang 2, Shift+F2 = previous pair, F6 = flag the pair now equipped (Nioh3SoulCores.log + Nioh3SoulCores_flags.txt).
// Uses the same SoulCoreEquip request as the menu rows, one slot at a time; then fills the spirit gauge.
struct ScPairList { uint32_t idx[256]; uint16_t item[256]; int n; uint32_t slots[SCW_NSLOT]; };
bool ScPairRead(ScPairList* L) {
    using F = int (*)(uint32_t*, uint32_t*, uint16_t*, int);
    const auto f = (F)ScSwapFn("SoulCoreState");
    uint32_t idx[1024]; uint16_t item[1024];
    int n = f ? f(L->slots, idx, item, 1024) : -1;
    for (int k = 0; f && n < 0 && k < 6; ++k) { Sleep(100); n = f(L->slots, idx, item, 1024); }  // first read after a load resolves the list
    L->n = 0;
    if (n < 0) return false;
    for (int i = 0; i < n && L->n < 256; ++i) {
        bool dup = false;
        for (int j = 0; j < L->n; ++j) if (L->item[j] == item[i]) { dup = true; break; }
        if (!dup) { L->idx[L->n] = idx[i]; L->item[L->n] = item[i]; ++L->n; }
    }
    return true;
}
int ScPairItemAt(const ScPairList& L, uint32_t idx) {
    for (int i = 0; i < L.n; ++i) if (L.idx[i] == idx) return i;
    return -1;
}
int g_scPairStage = 0;        // 0 idle, 1 first slot request out, 2 second slot pending, 3 second slot request out
int g_scPairSeq = 0, g_scPairOrder[2] = {0, 1};
uint32_t g_scPairWant[2] = {SCW_EMPTY, SCW_EMPTY};
uint16_t g_scPairItems[2] = {0, 0};
int g_scPairNo = 0, g_scPairOf = 0;
ULONGLONG g_scPairT0 = 0;
int g_scPairWaitDir = 0; ULONGLONG g_scPairWaitT = 0;  // TASK #141276: F2 pressed before Training's catalog is built
bool g_scPairCat = false;
int g_scPairCatP = -1, g_scPairCatDir = 1, g_scPairSkips = 0;  // last catalog pair tried; a refused one is skipped, the next F2 counts from it  // TASK #136451 (human #136449): this step walks every soul core in the item master (SoulCoreCatalog), not only owned ones
// Send one slot's request; 1 sent, 0 busy (retry), 2 nothing to do (already there), -1 failed.
int ScPairSend(int slot) {
    if (slot >= 0 && slot < 2 && g_scPairItems[slot]) {
        if (const char* dlc = DlcLockCoreItem(g_scPairItems[slot])) {
            Log("Rematch: soul core item %X not swapped: %s", g_scPairItems[slot], dlc);
            return -1;
        }
    }
    using E = int (*)(int, int); using R = int (*)(int*);
    const auto eq = (E)ScSwapFn("SoulCoreEquip"); const auto res = (R)ScSwapFn("SoulCoreEquipResult");
    if (!eq || !res) return -1;
    if (g_scPairCat) {  // catalog step: equip by item id (an unowned core is added by the game's own item add, as the menu row does)
        // human #143767 ('F2 still cycles thru items as well as soul cores'): the plain item equip falls back to a Yin slot + d-pad shortcut
        // when a Yang equip makes no usable item (#140431, live 26 of 53 F2 steps moved a d-pad item). F2 asks the Yang-only equip: slots 2-7
        // and the shortcuts are never touched, such a core is refused and F2 skips it. Older Training without it: the plain call.
        auto eqi = (E)ScSwapFn("SoulCoreEquipItemYang");
        if (!eqi) eqi = (E)ScSwapFn("SoulCoreEquipItem");
        ScCat c; if (!eqi || !ScCatRead(&c)) return -1;
        if (c.slotItem[slot] == g_scPairItems[slot]) return 2;
        int sq = 0; res(&sq);
        const int qi = eqi(slot, (int)g_scPairItems[slot]);
        if (qi == 1) g_scPairSeq = sq;
        return qi == 1 ? 1 : qi == 0 ? 0 : -1;
    }
    ScPairList L; if (!ScPairRead(&L)) return -1;
    const uint32_t want = g_scPairWant[slot];
    if (L.slots[slot] == want) return 2;
    int seq = 0; res(&seq);
    const int q = eq(slot, (int)want);
    if (q == 1) g_scPairSeq = seq;
    return q == 1 ? 1 : q == 0 ? 0 : -1;
}
bool ScPairDone(int* r) {  // request we sent finished?
    using R = int (*)(int*);
    const auto res = (R)ScSwapFn("SoulCoreEquipResult");
    int seq = 0; *r = res ? res(&seq) : SCW_FAULT;
    return !res || seq != g_scPairSeq;
}
void ScPairStep(int dir);
void ScPairFinish(bool ok, int r) {
    g_scPairStage = 0;
    if (!ok && g_scPairCat && g_scPairSkips < 8) {  // TASK #136451: a core the game will not put in a Yang slot must not stop the walk
        ++g_scPairSkips;
        Log("Rematch: F2 pair %d/%d (core item %X + core item %X) refused by the game r=%d: skipped, next pair (TASK #136451)", g_scPairNo, g_scPairOf, g_scPairItems[0], g_scPairItems[1], r);
        ScPairStep(g_scPairCatDir);
        return;
    }
    g_scPairSkips = 0;
    if (!ok) {
        Log("Rematch: pair step %d/%d failed r=%d (human #135018)", g_scPairNo, g_scPairOf, r);
        ToastF(cYellow, 4000, "Soul core pair change failed (%d). F2 tries the next pair.", r);
        return;
    }
    char rep[256]; Command("spirit gauge max", rep, sizeof rep);
    Log("Rematch: pair %d/%d on: Yang 1 core item %X, Yang 2 core item %X; %s (human #135018)", g_scPairNo, g_scPairOf, g_scPairItems[0], g_scPairItems[1], rep);
    ToastF(cGreen, 5000, "Pair %d of %d: core %X (Yang 1) + core %X (Yang 2). F6 flag, F2 next", g_scPairNo, g_scPairOf, g_scPairItems[0], g_scPairItems[1]);
}
// Start a pair change: the core for Yang 1 sitting in Yang 2 now (swapFirst) changes Yang 2 first so the two do not trade places;
// sends the first slot (2 sent, 0 busy: the tick retries it, < 0 failed).
void ScPairStart(bool swapFirst) {
    g_scPairOrder[0] = swapFirst ? 1 : 0; g_scPairOrder[1] = swapFirst ? 0 : 1;
    g_scPairStage = 1; g_scPairT0 = Ms();
    const int s = ScPairSend(g_scPairOrder[0]);
    if (s == 2) g_scPairStage = 2;
    else if (s == 0) g_scPairStage = 4;  // busy: retry the first slot from the tick
    else if (s < 0) ScPairFinish(false, s);
}
// Catalog pairs: entries (2p, 2p+1) of the item-master list, so F2 reaches the last core in the game, then wraps to pair 1.
int ScPairCatPick(const uint16_t* ids, int n, uint16_t inYang1, int dir, int* a, int* b, int lastP = -1) {
    const int npairs = (n + 1) / 2;
    int cur = -1;
    for (int i = 0; i < n; ++i) if (ids[i] == inYang1) { cur = i; break; }
    if (lastP >= 0 && lastP < npairs && (cur < 0 || cur / 2 != lastP)) cur = lastP * 2;  // the last pair tried did not land: go on from it
    const int p = cur < 0 ? (dir > 0 ? 0 : npairs - 1) : ((cur / 2 + dir) % npairs + npairs) % npairs;
    *a = p * 2; *b = *a + 1 < n ? *a + 1 : (*a ? 0 : -1);
    return p;
}
// ScPairStep helpers (split #164678)
static __forceinline void ScPairDedup(ScCat& cat) {
    static uint32_t chr[SCW_MAX_IDS];
    const int mapped = bosslog::FormCoreChrOf(cat.ids, cat.n, chr);
    int k = 0;
    if (mapped > 0) {
        for (int i = 0; i < cat.n; ++i) {
            int dup = -1;
            if (chr[i]) for (int j = 0; j < k; ++j) if (chr[j] == chr[i]) { dup = j; break; }
            const bool eq = cat.ids[i] == cat.slotItem[0] || cat.ids[i] == cat.slotItem[1];
            if (dup < 0) { cat.ids[k] = cat.ids[i]; chr[k] = chr[i]; ++k; }
            else if (eq) cat.ids[dup] = cat.ids[i];  // keep the id that is in a Yang slot, so F2 continues from it
        }
        if (k != cat.n) Log("Rematch: F2 list %d core ids -> %d yokai (one id per yokai, human #143767)", cat.n, k);
        if (k >= 2) cat.n = k;
    }
}
static __forceinline void ScPairOwned(int dir) {
    g_scPairCat = false;
    ScPairList L;
    if (!ScSwapFn("SoulCoreEquip") || !ScPairRead(&L)) { ToastF(cYellow, 3000, "Soul cores cannot be read right now (load a save first)."); return; }
    if (L.n < 2) { ToastF(cYellow, 3000, "Fewer than 2 soul cores owned."); return; }
    const int npairs = (L.n + 1) / 2;
    int cur = L.slots[0] == SCW_EMPTY ? -1 : ScPairItemAt(L, L.slots[0]);
    int p = cur < 0 ? (dir > 0 ? 0 : npairs - 1) : ((cur / 2 + dir) % npairs + npairs) % npairs;
    int a = 0, b = 0, guard = 0;
    while (guard < npairs) {
        a = p * 2; b = a + 1 < L.n ? a + 1 : 0;
        const bool lockA = L.item[a] && DlcLockCoreItem(L.item[a]);
        const bool lockB = b != a && L.item[b] && DlcLockCoreItem(L.item[b]);
        if (!lockA && !lockB) break;
        p = (p + (dir > 0 ? 1 : -1) + npairs) % npairs;
        ++guard;
    }
    if (guard >= npairs) { ToastF(cYellow, 4000, "Buy DLC support Team Ninja!"); return; }
    g_scPairWant[0] = L.idx[a]; g_scPairWant[1] = L.idx[b];
    g_scPairItems[0] = L.item[a]; g_scPairItems[1] = L.item[b];
    g_scPairNo = p + 1; g_scPairOf = npairs;
    ScPairStart(L.slots[1] == g_scPairWant[0]);
    ToastF(cWhite, 3000, "Changing to pair %d of %d: core %X + core %X...", g_scPairNo, g_scPairOf, g_scPairItems[0], g_scPairItems[1]);
}
// TASK #141276 (live 06:34:57: the first F2 after a load equipped by owned inventory idx): Training builds the item-master list on the game
// thread only after the first ask, so the first F2 found no catalog and walked the owned cores instead. While Training has the catalog
// export, F2 waits for the list (the tick retries, up to 5 s) and only then falls back to the owned cores.
void ScPairStep(int dir) {
    if (g_scPairStage) { ToastF(cYellow, 2000, "Still changing cores..."); return; }
    ScCat cat = {};
    const bool catApi = ScSwapFn("SoulCoreEquipItem") && ScSwapFn("SoulCoreCatalog");
    const bool catOk = catApi && ScCatRead(&cat);
    if (catApi && !catOk) {
        if (!g_scPairWaitDir) { g_scPairWaitT = Ms(); ToastF(cWhite, 2000, "Reading the soul core list..."); }
        if (Ms() - g_scPairWaitT < 5000) { g_scPairWaitDir = dir; return; }
        Log("Rematch: F2 soul core list not ready after 5 s: owned cores only (TASK #141276)");
    }
    g_scPairWaitDir = 0;
    if (catOk && cat.n >= 2) {
        // human #143767: the item master holds one yokai under many core ids (live 117 ids, 29 of 105 F2 steps were Gaki DB2B5). F2 walks
        // one id per yokai (BR's core map: seal spawn chr): the equipped id of that yokai if any, else the first. Unmapped ids stay as they are.
        ScPairDedup(cat);
        int a = 0, b = 0;
        int p = ScPairCatPick(cat.ids, cat.n, cat.slotItem[0], dir, &a, &b, g_scPairCatP);
        const int npairsCat = (cat.n + 1) / 2;
        int guard = 0;
        while (guard < npairsCat) {
            const bool lockA = a >= 0 && a < cat.n && DlcLockCoreItem(cat.ids[a]);
            const bool lockB = b >= 0 && b < cat.n && DlcLockCoreItem(cat.ids[b]);
            if (!lockA && !lockB) break;
            p = ScPairCatPick(cat.ids, cat.n, cat.slotItem[0], dir, &a, &b, p);
            ++guard;
        }
        if (guard >= npairsCat) { ToastF(cYellow, 4000, "Buy DLC support Team Ninja!"); return; }
        g_scPairCat = true; g_scPairCatP = p; g_scPairCatDir = dir;
        g_scPairItems[0] = cat.ids[a]; g_scPairItems[1] = cat.ids[b];
        g_scPairWant[0] = g_scPairWant[1] = SCW_EMPTY;
        g_scPairNo = p + 1; g_scPairOf = (cat.n + 1) / 2;
        Log("Rematch: F2 pair %d/%d of every core in the game (%d cores): Yang 1 core item %X, Yang 2 core item %X (TASK #136451)", g_scPairNo, g_scPairOf, cat.n, g_scPairItems[0], g_scPairItems[1]);
        ScPairStart(cat.slotItem[1] == g_scPairItems[0]);
        ToastF(cWhite, 3000, "Changing to pair %d of %d (all %d cores): core %X + core %X...", g_scPairNo, g_scPairOf, cat.n, g_scPairItems[0], g_scPairItems[1]);
        return;
    }
    ScPairOwned(dir);
}
void ScPairFlag() {
    ScPairList L;
    if (!ScPairRead(&L)) { ToastF(cYellow, 3000, "Soul cores cannot be read right now."); return; }
    int it[2] = {-1, -1};
    for (int s = 0; s < 2; ++s) { const int k = L.slots[s] == SCW_EMPTY ? -1 : ScPairItemAt(L, L.slots[s]); if (k >= 0) it[s] = L.item[k]; }
    SYSTEMTIME t; GetLocalTime(&t);
    Log("Rematch: FLAG pair Yang 1 core item %X, Yang 2 core item %X (human #135018)", it[0], it[1]);
    wchar_t path[MAX_PATH]; const DWORD m = N3P_EngineExeW(path, MAX_PATH);
    if (m && m < MAX_PATH) {
        wchar_t* sl = wcsrchr(path, L'\\'); if (sl) wcscpy_s(sl + 1, MAX_PATH - (sl + 1 - path), L"Nioh3SoulCores_flags.txt");
        FILE* f = nullptr;
        if (!_wfopen_s(&f, path, L"a") && f) {
            fprintf(f, "%04u-%02u-%02u %02u:%02u:%02u flag Yang1=%X Yang2=%X\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, it[0], it[1]);
            fclose(f);
        }
    }
    ToastF(cYellow, 4000, "Flagged: core %X + core %X", it[0], it[1]);
}
void ScPairTickImpl(bool next, bool prev, bool flag) {
    if (flag) ScPairFlag();
    if (next || prev) ScPairStep(next ? 1 : -1);
    else if (g_scPairWaitDir) ScPairStep(g_scPairWaitDir);  // TASK #141276: catalog being built
    if (!g_scPairStage) return;
    if (Ms() - g_scPairT0 > 20000) { ScPairFinish(false, SCW_FAULT); return; }
    int r = 0;
    if (g_scPairStage == 4) {  // first slot was busy
        const int s = ScPairSend(g_scPairOrder[0]);
        if (s == 1) g_scPairStage = 1; else if (s == 2) g_scPairStage = 2; else if (s < 0) ScPairFinish(false, s);
        return;
    }
    if (g_scPairStage == 1 || g_scPairStage == 3) {
        if (!ScPairDone(&r)) return;
        if (r != SCW_DONE && r != SCW_SAME) { ScPairFinish(false, r); return; }
        if (g_scPairStage == 3) { ScPairFinish(true, r); return; }
        g_scPairStage = 2;
    }
    if (g_scPairStage == 2) {
        const int s = ScPairSend(g_scPairOrder[1]);
        if (s == 1) g_scPairStage = 3; else if (s == 2) ScPairFinish(true, SCW_SAME); else if (s < 0) ScPairFinish(false, s);
    }
}
// A (dir 0) / Left (-1) / Right (+1). Returns true when the item was ours.
bool SctChange(int item, int dir) {
    if (ScEqChange(item, dir)) return true;  // human #129277
    if (IsScCoreItem(item)) {  // human #81220
        uint32_t id = 0; int d = 0;
        if (!ScCoreAt(item - kItScCore, &id, &d)) return true;
        if (!id) {
            const bool cur = bosslog::FormCorePendingTransforms(d);
            const bool want = dir ? dir > 0 : !cur;
            // Save explicit Left/Right even when it matches the displayed default: the next core may differ from the cached one.
            const bool v = bosslog::FormCorePendingSet(d, want);
            if (v != want) { snprintf(g_msg, 256, "The saved core list is full. Enable another core before disabling this seal."); return true; }
            snprintf(g_msg, 256, "%s seal: %s on the next use. Saved; follows the core once identified.",
                d == 1 ? "LEFT" : "DOWN", v ? "transform" : "game summon");
            return true;
        }
        // TASK #136197 (human #136194): each detected core picks its call. A / Right = next, Left = previous.
        const int cur = bosslog::FormCoreCallGet(id);
        const int v = bosslog::FormCoreCallSet(id, sc_call_step(cur, dir < 0 ? -1 : 1));
        Log("Rematch: menu soul core %X call -> %s (TASK #136197)", id, sc_call_name(v));
        char nm[48]; ScCoreMenuName(id, 1, nm, sizeof nm);
        snprintf(g_msg, 256, "%s: %s from the next use. Saved.", nm,
                 sc_call_forms(v) ? "transform (moves if the yokai can move, detected)"  // TASK #136987
                 : v == SC_CALL_FAST_SUMMON ? "fast summon (the game's own summon, sped up)" : "the game's own summon");  // TASK #136502
        return true;
    }
    if (item == kItScForms) {  // human #61869: A flips, Left OFF, Right ON
        bool up = false;
        const bool v = bosslog::SoulCoreFormsSet(dir, &up);
        Log("Rematch: menu Soul core transformations -> %s (human #61869)", v ? "ON" : "OFF");
        snprintf(g_msg, 256, "%s", v ? "Soul core transformations ON: soul cores transform again from the next use. Saved."
                 : up ? "Soul core transformations OFF: the form now up ends normally, then the game's own soul cores. Saved."
                      : "Soul core transformations OFF: the game's own soul cores from the next use. Saved.");
        return true;
    }
    if (item == kItSctBody) {  // #177762 yokai body, not the overlay
        const int v = bosslog::SealBodyOpacityMenu(dir == 2 ? 2 : dir ? dir : 1);
        snprintf(g_msg, 256, "Yokai body opacity %d%%. The body draws at this now. Saved.", v);
        return true;
    }
    if (item == kItSctAdv) { if (!dir) EnterPage(uSoulTuneAdv); return true; }
    if (!IsSctItem(item)) return false;
    if (item == kItSctOpen) {
        if (dir) return true;  // the open row has no value
        EnterPage(uSoulTune);
        Log("Rematch: Soul core tuning page opened (human #58117)");
        return true;
    }
    const int w = item - kItSctBase;
    bool live = true;
    if (w == kSctBoth) {  // human #129070
        const int d = dir ? dir : 1;
        bosslog::SoulTune(11, d, nullptr); bosslog::SoulTune(6, d, nullptr);
        char bt[40]; SctBothText(&live, nullptr, bt, sizeof bt);
        Log("Rematch: menu Soul core Start + end speed %s -> %s (human #129070)", d > 0 ? "up" : "down", bt);
        snprintf(g_msg, 256, live ? "Start + end speed: %s. Applies on the next LEFT soul core use. Saved."
                 : "Start + end speed: %s. Saved; the speed hooks are off this session, applies next launch.", bt);
        return true;
    }
    const double v = bosslog::SoulTune(w, dir ? dir : 1, &live);
    char t[24]; SctValueText(w, v, t, sizeof t);
    Log("Rematch: menu Soul core %s -> %s (human #58117)", kSctLabel[w], t);
    if (w == 9) { snprintf(g_msg, 256, "%s %s. Live and saved; hidden yokai finishes its attack.", kSctLabel[w], t); return true; }
    if (w == 10) { snprintf(g_msg, 256, "%s %s. Live from the next soul core press. Saved.", kSctLabel[w], t); return true; }  // human #122288
    if (w >= 15) { snprintf(g_msg, 256, "%s %s. Live from the next soul core use. Saved.", kSctLabel[w], t); return true; }  // TASK #135613
    snprintf(g_msg, 256, live ? "%s %s. Applies on the next LEFT soul core use. Saved." : "%s %s. Saved; the speed hooks are off this session, applies next launch.",
             kSctLabel[w], t);
    return true;
}
bool SctRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (ScEqRowText(item, sel, mk, buf, n, color)) return true;  // human #129277
    if (IsScCoreItem(item)) {  // human #81220
        uint32_t id = 0; int d = 0;
        if (!ScCoreAt(item - kItScCore, &id, &d)) { buf[0] = 0; *color = cDim; return true; }
        if (!id) {
            const bool v = bosslog::FormCorePendingTransforms(d);
            const char* why = v ? bosslog::SoulCoreFormsWhy() : nullptr;  // a tab: the menu puts what follows in the value column (a ':' after brackets it does not)
            snprintf(buf, n, "%s %s seal (not used yet)\t%s   A / Left / Right", mk, d == 1 ? "LEFT" : "DOWN", why ? why : v ? "transforms" : "game summon");
            *color = sel ? cWhite : v ? cGray : cYellow;
            return true;
        }
        const int c = bosslog::FormCoreCallGet(id);  // TASK #136197
        const bool v = c != SC_CALL_GAME;
        const char* label = (d & 12) == 12 ? "(Yang 1 + 2)" : (d & 4) ? "(Yang 1)" : (d & 8) ? "(Yang 2)" :
            d == 1 ? "(LEFT last used)" : d == 2 ? "(DOWN last used)" : d == 3 ? "(LEFT/DOWN last used)" : "";
        char nm[48]; ScCoreMenuName(id, 1, nm, sizeof nm);
        const char* why = sc_call_forms(c) ? bosslog::SoulCoreFormsWhy() : nullptr;
        snprintf(buf, n, "%s %s %s\t%s   A / Left / Right", mk, nm, label, why ? why : sc_call_name(c));
        *color = sel ? cWhite : v ? cGray : cYellow;
        return true;
    }
    if (item == kItScForms) {  // human #61869
        bool hooked = true;
        const bool v = bosslog::SoulCoreForms(&hooked);
        const char* why = bosslog::SoulCoreFormsWhy();
        snprintf(buf, n, "%s Soul core transformations: %s   A / Left / Right%s%s%s", mk, v ? "ON" : "OFF", why ? "   (" : "", why ? why : "", why ? ")" : "");
        *color = sel ? cWhite : !hooked ? cDim : v ? cGray : cYellow;
        return true;
    }
    if (item == kItSctBody) {
        const int v = bosslog::SealBodyOpacityMenu(0);
        snprintf(buf, n, "%s %-26s %d %%        Left / Right", mk, "Yokai body opacity:", v);
        *color = sel ? cWhite : v == 80 ? cGray : cYellow;
        return true;
    }
    if (item == kItSctAdv) { snprintf(buf, n, "%s Advanced   A: open", mk); *color = sel ? cWhite : cGray; return true; }
    if (!IsSctItem(item)) return false;
    if (item == kItSctOpen) { snprintf(buf, n, "%s Soul core tuning   A: open", mk); *color = sel ? cWhite : cGray; return true; }
    const int w = item - kItSctBase;
    bool live = true;
    if (w == kSctBoth) {  // human #129070
        bool ch = false; char bt[40]; SctBothText(&live, &ch, bt, sizeof bt);
        snprintf(buf, n, "%s %-26s %-20s Left / Right%s", mk, kSctLabel[w], bt, live ? "" : "  (next launch)");
        *color = sel ? cWhite : !live ? cDim : ch ? cYellow : cGray;
        return true;
    }
    const double v = bosslog::SoulTune(w, 0, &live);
    char t[24]; SctValueText(w, v, t, sizeof t);
    snprintf(buf, n, "%s %-26s %-11s Left / Right%s", mk, kSctLabel[w], t, live ? "" : "  (next launch)");
    *color = sel ? cWhite : !live ? cDim : (v > kSctDefault[w] + 1e-6 || v < kSctDefault[w] - 1e-6) ? cYellow : cGray;
    return true;
}
// SctFooter helpers (split #162643)
static __forceinline const char* SctTuneFooter(int item) {
    switch (item - kItSctBase) {
    case 0: return "Exit: delay between the exit smoke and the player showing again. 50 ms steps, 0-2000. [Spirit] SealExitRevealMs. Live, saved.";
    case 1: return "Exit and start smoke: units in front of the player (minus = behind). 10-unit steps, -200..200. [Spirit] SealExitSmokeFwd. Live, saved.";
    case 2: return "Exit and start smoke: units to the side of the player (minus = other side). 10-unit steps, -200..200. [Spirit] SealExitSmokeSide. Live, saved.";
    case 3: return "Exit smoke spawned once more this long after the first (longer smoke). OFF = once. 100 ms steps, 0-2000. [Spirit] SealExitSmokeRepeatMs. Live, saved.";
    case 4: return "Form start: delay before the player is hidden (after the LEFT press / seal capture). 0 = at once. 50 ms steps, 0-1000. [Spirit] FormHideDelayMs. Live, saved.";
    case 5: return "Yokai form animation speed from the transform to the last hit. x0.1 steps, x0.5-x3.0. [Spirit] SealSpeed (needs FormHide = 4). Live, saved.";
    case 6: return "Exit: yokai animation speed after its last hit (ramps up from Transform speed). x0.5 steps, x1-x8 (x1 = off). [Spirit] SealTailSpeed. Live, saved.";
    case 7: return "ON: the start smoke stays up on you (spawned again and again); the forward / sideways rows move it live. OFF = normal.";
    case 8: return "ON: the end smoke stays up on you (spawned again and again); the forward / sideways rows move it live. OFF = normal.";
    case 10: return "Crouch (L3) this soon after a soul core press cancels the transformation (no real crouch); the core is not spent. OFF = no cancel. 50 ms steps, 0-1000. [Spirit] FormCrouchCancel. Live, saved.";
    case 11: return "How fast you toss the soul core before you turn into the yokai (standing or running). Higher = you transform sooner. x1 = the game's speed. 1 steps, x1-x16. [Spirit] FastThrow. Live, saved.";
    case 12: return "Safety cap for the row above: the faster toss never lasts longer than this after you press the core; it also ends as soon as the throw ends. OFF = no throw speed-up. 100 ms steps, 0-3000. [Spirit] RunThrowMaxMs. Live, saved.";
    case 14: return "Speeds up the start and the end together: each step moves Core toss speed (the throw before you transform) and Exit tail speed (after the last hit) one notch. Change either row on its own to fine-tune. Live, saved.";
    case 13: return "After the yokai's last hit, how long it takes to speed up from Transform speed to Exit tail speed (smooth vs sudden). 0 = jump at once. 50 ms steps, 0-1000. [Spirit] SealTailRampMs. Live, saved.";
    case 15: return "ON: at the exit the yokai turns invisible and finishes its attack (projectiles keep flying) while you are back. OFF = the form waits for the yokai. [Spirit] SealGhostExit. Live, saved.";
    case 16: return "The yokai's idle pose ends the form only this long after it appeared (shorter = earlier possible exit). 50 ms steps, 0-3000. [Spirit] SealIdleMinMs. Live, saved.";
    case 17: return "A core whose last hit is a projectile / helper: the form ends this long after that hit starts, the projectile stays visible. OFF = wait for the yokai. 50 ms steps, 0-5000. [Spirit] SealExitOnHelperMs. Live, saved.";
    case 18: return "A core whose hit count is not certain from game data exits no earlier than this % of its attack (bind to the yokai's own end, seen on a full use this session; the first use plays in full). OFF = exit at the last hit. 5 % steps, 0-100. [Spirit] SealExitEndPct. Live, saved.";
    case 19: return "A core with a certain hit count turns back this long after its last hit or projectile (0 = the same tick). OFF = the older wait. 50 ms steps, 0-3000. [Spirit] SealExitAfterShotMs. Live, saved.";
    case 20: return "Every soul core yokai that moves (detected): how far the left stick carries the yokai once it steers. One value for all cores. x1 = the game's own step. 1 steps, x1-x8. [Spirit] FormSteerMove. Live, saved.";  // TASK #136492
    case 21: return "Every Fast summon soul core: the yokai's animation speed (the game's own summon, the game ends it). 90% of Transform: a tiny bit slower than Transform speed, and no smoke ([Spirit] FastSummonSmoke=1 keeps it). x0.1 steps, x1.0-x3.0. [Spirit] FastSummonSpeed. Live, saved.";  // TASK #136502
    case 22: return "Every Fast summon soul core: speed of the yokai's startup (appear / wind-up before its first hit, from the game's own action data). Its attack keeps Fast summon speed. OFF (x1) = no skip. x0.5 steps, x1-x12. [Spirit] FastSummonStartSpeed. Live, saved.";  // TASK #137323
    case 23: return "Every Fast summon soul core: speed of the yokai's end pose: the recovery after its last hit (past the hit's data frames) and its end action, until the game removes it. Hit frames never change. OFF (x1) = no skip. x0.5 steps, x1-x12. [Spirit] FastSummonEndSpeed. Live, saved.";
    case 26: return "Every soul core form whose body is more than FormSizeTriggerX (default 2.5) times your width or height is drawn smaller by Shrink by. Body size is read from the game. ON / OFF. [Spirit] FormShrink. Live, saved.";  // TASK #143133 (human #143083/#143119)
    case 27: return "How much a big form shrinks: 30 % = drawn at 70 % size. 5 % steps, 5-90. [Spirit] FormShrinkPct. Live, saved.";  // TASK #143133 (human #143099)
    case 28: return "NOT ACTIVE YET (saved only): shrink a shrunk form's attacks too. Its attack effects and hit range keep their full size for now. [Spirit] FormScaleAttacks.";  // TASK #143133 (human #143083)
    case 29: return "Every soul core with a known hit count (game data or learned), from its first use: from the moment its last hit ends until you turn back (a later hit puts it back to normal speed), its animation plays this fast (never slower than Transform speed), so the wait after the last hit is shorter. x0.5 steps, x1-x8 (x1 = off). [Spirit] FormAfterHitSpeed. Live, saved.";  // human #143437
    case 34: return "Every Fast summon soul core: the yokai appears at an earlier point of your own Fast summon arm animation, so the two overlap more. Your animation keeps its speed; only the moment the game spawns the yokai moves this many animation frames earlier. 0 = the game's moment, 1-60. [Spirit] FastSummonSpawnEarlyF. Live, saved.";  // human #143939 (was FastSummonEarlySpeed, #143831)
    case 33: return "Every Fast summon soul core: moves the yokai left (minus) or right (plus) of where it appears, seen from you, right after it appears, in cm. Works with Fast summon spawn distance. 0 = the game's spot, 25 cm steps, -300 to 300. [Spirit] FastSummonSpawnSideCm. Live, saved.";  // human #143826
    case 32: return "Every Fast summon soul core: moves the yokai farther out from you right after it appears (the game puts it about 1.4 m away, almost inside you), along the same line, in cm. 0 = the game's spot, 25 cm steps up to 600. [Spirit] FastSummonSpawnCm. Live, saved.";  // human #143782
    case 31: return "Every Fast summon soul core: speed of YOUR OWN animation from the press through the hand-out toss (core in your arm with its glow), so the hand comes out sooner. Transform's throw speed (FastThrow) no longer applies to Fast summon. The yokai's speed is Fast summon speed. x0.5 steps, x1-x8 (x1 = off), default x2. [Spirit] FastSummonPlayerSpeed. Live, saved.";  // human #143572
    case 30: return "Huge forms (more than FormHugeTriggerX, default 6, times your width or height, read from the game, e.g. Otoroshi) shrink this much more on top of Shrink by. 0 = off. 5 % steps, 0-85 (total capped at 90 %). [Spirit] FormHugeShrinkPct. Live from the next form, saved.";  // human #143486  // TASK #143133 (human #143086)
    case 25: return "Every Fast summon soul core: how long the player holds the body pose after the toss, in ms. OFF (0) = the game's own toss, default 200. 100 ms steps, 0-3000. [Spirit] FastSummonPoseMs. Live, saved.";  // TASK #142639 (human #142609)
    case 24: return "Every soul core yokai that moves: the speed the left stick moves it at, in cm/s. Each core is scaled from its own live speed toward this one value (Move sensitivity is the most it may boost). OFF (0) = the flat Move sensitivity step. 100 steps, 0-5000, default 1500. [Spirit] FormSteerSpeed. Live, saved.";  // human #141255
    case 9: return "Exit smoke when the final hit starts, plus this delay. 50 ms steps, -500..1000. Negative values fire at the observed start; no prediction. Unknown counts use idle fallback. Live, saved.";
    default: return "A: open. Fast summon speeds and place, how much big forms shrink, how fast you move as a yokai. The rest is under Advanced there. Saved to Nioh3SoulCores.ini [Spirit].";
    }
}
const char* SctFooter(int item) {
    if (const char* f = ScOvFooter(item)) return f;  // TASK #137007
    if (item == kItSctAdv) return "A: open. How the transformation starts and ends, its smoke, the yokai's body, and other values that rarely need a change.";
    if (item == kItSctBody) return "How solid the transformed yokai body is. 100% is the game's full body. 80% is the current look. The overlay is a different row. Applies now. Saved.";
    if (item == kItScOverlay) return "Small text at the bottom left while you play: each Yang slot's core and how it plays. S = summon (the game's own or Fast summon), T = Transform, TM = Transform whose yokai has been seen moving (detected, nothing to set). Updates at once. [Menu] SoulCoreOverlay. Saved.";  // TASK #137000
    if (IsScListItem(item)) {
        if (const char* dlc = ScListDlcFor(item)) return dlc;
        static char b[220];
        char sn[16]; ScwSlotName(g_scEqSlot, sn, sizeof sn);
        snprintf(b, sizeof b, "A equips the highlighted core into %s. One already in %s stays. Up and Down move. PgUp and PgDn jump. Esc goes back without equipping.", sn, sn);
        return b;
    }
    if (IsScYangOpen(item)) {
        static char b[200];
        const int slot = item == kItScEqYang2 ? 1 : 0;
        char sn[16]; ScwSlotName(slot, sn, sizeof sn);
        snprintf(b, sizeof b, "Opens every soul core. A on a name equips it into %s. Esc goes back without equipping.", sn);
        return b;
    }
    if (IsScEqItem(item)) return "Which soul core slot to change (Yang 1-2, then Yin). Shows the yokai name in it now (the id until the name is known).";
    if (IsScCoreItem(item)) return "Each core: Game's own / Transform (the left stick steers only if that yokai moves, detected; still cores stay locked) / Fast summon (the game's own summon, faster toss and yokai; the game ends it). [Spirit] FormCoreCalls. Yang rows show equipped cores. Choices follow the core. If equipment cannot be read, choose an unidentified seal's next use; its choice follows the core once identified. Saved.";
    if (item == kItScForms)  // human #61869
        return "ON: soul cores transform you into the yokai (mod forms). OFF: the game's original soul cores. Live from the next use. [Spirit] SoulCoreForms. Saved.";
    if (!IsSctItem(item)) return nullptr;
    return SctTuneFooter(item);
}
