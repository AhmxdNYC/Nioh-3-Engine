// fm_pages.h - the Frame Meter's settings page as a Page Provider ("page.FrameMeter", shared/abi/pages_abi.h + shared/page_kit.h).
// Tools batch B, user rule 2: the Frame Meter draws its own page; the mod menu only hosts the tab (HUD & Meters > Frame Meter, the
// manifest's Category). The rows, their order, labels, values and help are 2.0.27's EngineFix "Frame Meter" page (menu/items.h
// pOvFrameMeter, draw.h PutMeterLookRows / PutMeterSwitchRows / kPsToggles, actions.h); only the "Saved in Training" texts now name
// Nioh3FrameMeter.ini. Values go through FmPagesData (the meter's SettingGet / SettingSet) so the offline test runs the real page
// on a fake table (framemeter/tests/fm_pages_test.c). Pure step rules: fm_settings_calc.h (FmsStep / FmsMaster*).
#ifndef N3_FM_PAGES_H
#define N3_FM_PAGES_H
#include "../shared/page_kit.h"
#include "fm_settings_calc.h"

typedef struct FmPagesData {
    int (*get)(int id);                   // the setting's value (fm_settings_calc.h ids)
    int (*set)(int id, int value);        // set + save; returns the stored value
    void (*log)(const char* fmt, ...);
} FmPagesData;

enum { FMP_PAGE = 1 };
enum {  // row ids (the page's own; never saved)
    FMP_STYLE = 1, FMP_SIZE, FMP_SCALE, FMP_X, FMP_Y, FMP_ALL_ROWS, FMP_KI_WINDOW, FMP_ALL_KEYS,
    FMP_TOGGLE = 100  // + index into kFmpToggles
};
#define FMP_GRAY 0x0098A3AAu    // mod menu colors without alpha (menu/items.h cGray / cGreen / cYellow): 2.0.27's labels are gray
#define FMP_GREEN 0x00B0D98Au   // (the host draws the selected row bright), ON values green, MIXED yellow, other values gray
#define FMP_YELLOW 0x0067B5E5u

typedef struct { int id; const char* label; const char* note; } FmpToggle;
static const FmpToggle kFmpToggles[] = {  // 2.0.27 kPsToggles, same order
    {PS_PLAYER_METER, "Player frame meter", "Second bar under the boss meter for your own attacks."},
    {PS_FRAME_IFR, "I-frame lane", "Own I-FR row under the PLAYER row showing only the i-frame cells in gold."},
    {PS_FRAME_PROW, "Player row", "Draw the PLAYER row. Off keeps the I-FR row."},
    {PS_NEG_KI_METER, "Negative Ki meter", "Thin bar under a Training boss's Ki bar while its Ki is below 0. Off by default."},
    {PS_FRAME_LEGEND, "Colour key (legend)", "Show the KEY legend under the meter."},
    {PS_FRAME_READOUT, "Readout line", "The top readout with the frame counts."},
    {PS_FRAME_KI, "Ki lane", "Ki pulse / Ki debt lane on the meter."},
    {PS_KEY_STARTUP, "Key: Startup", "Legend entry for startup frames."},
    {PS_KEY_ACTIVE, "Key: Active", "Legend entry for active frames."},
    {PS_KEY_RECOVERY, "Key: Recovery", "Legend entry for recovery frames."},
    {PS_KEY_UNBLOCK, "Key: Unblockable", "Legend entry for unblockable moves."},
    {PS_KEY_GRAB, "Key: Grab", "Legend entry for grabs."},
    {PS_KEY_OTHER, "Key: Other", "Legend entries No hit / Pending / Empty."},
    {PS_KEY_TIMING, "Key: Timing", "Legend entries Action start / Total frames / Stun."},
    {PS_KEY_KI, "Key: Ki", "Legend entries Ki Pulse / Ki debt / Perfect."},
    {PS_KEY_IFR, "Key: I-frames", "The four I-FR legend entries."},
};
#define FMP_TOGGLES ((int)(sizeof kFmpToggles / sizeof kFmpToggles[0]))
#define FMP_KEYS_AT 7  // 'All key indicators' sits before 'Key: Startup' (kFmpToggles[7])

static FmPagesData g_fmpData;
static N3Pk g_fmpKit;
static char g_fmpNote[200];  // the last change's note (2.0.27 g_psNote / g_kiWindowNote): shown in place of the row's text
static int g_fmpNoteRow;

static int FmpGet(int id) { return g_fmpData.get ? g_fmpData.get(id) : -1; }
static int FmpSet(int id, int v) { return g_fmpData.set ? g_fmpData.set(id, v) : -1; }
static void FmpNote(int row, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt); vsnprintf(g_fmpNote, sizeof g_fmpNote, fmt, a); va_end(a);
    g_fmpNoteRow = row;
}
static PstCfg FmpCfg(void) { PstCfg c; memset(&c, 0, sizeof c); for (int i = 0; i < FMS_KEYS; ++i) c.v[kFmsSpec[i].id] = FmpGet(kFmsSpec[i].id); return c; }
static void FmpPlaceText(int id, int v, char* out, size_t n) {  // 2.0.27 FrameMeterPlaceText
    if (id == PS_FRAME_SCALE) { snprintf(out, n, "< %d%% >", v); return; }
    if (v < 0) snprintf(out, n, "< Auto >"); else snprintf(out, n, "< %d%% >", v);
}

static void FmpOnOff(N3PkSink* s, int id, const char* label, int v) { n3pk_row_vc(s, id, FMP_GRAY, label, v ? "ON" : "OFF", v ? FMP_GREEN : FMP_GRAY); }
static void FmpMasterRow(N3PkSink* s, const PstCfg* c, int keys) {
    const int st = FmsMasterState(c, keys);
    n3pk_row_vc(s, keys ? FMP_ALL_KEYS : FMP_ALL_ROWS, FMP_GRAY, keys ? "All key indicators" : "All frame rows", st == 2 ? "MIXED" : st ? "ON" : "OFF",
                st == 1 ? FMP_GREEN : st == 2 ? FMP_YELLOW : FMP_GRAY);
}
static void FmpRows(N3Pk* k, int page, N3PkSink* s) {
    (void)page;
    char t[32];
    const PstCfg c = FmpCfg();
    n3pk_title(s, "Frame Meter");
    n3pk_row_vc(s, FMP_STYLE, FMP_GRAY, "Frame meter style", c.v[PS_FRAME_STYLE] ? "< Ring >" : "< Row >", FMP_GRAY);
    FmpMasterRow(s, &c, 0);
    FmpOnOff(s, FMP_KI_WINDOW, "Ki window", c.v[PS_KI_WINDOW]);
    for (int i = 0; i < FMP_TOGGLES; ++i) {
        if (i == FMP_KEYS_AT) FmpMasterRow(s, &c, 1);
        FmpOnOff(s, FMP_TOGGLE + i, kFmpToggles[i].label, c.v[kFmpToggles[i].id]);
    }
    n3pk_row_vc(s, FMP_SIZE, FMP_GRAY, "Ring size", c.v[PS_FRAME_SIZE] == 0 ? "< Small >" : c.v[PS_FRAME_SIZE] == 1 ? "< Medium >" : "< Large >", FMP_GRAY);
    FmpPlaceText(PS_FRAME_SCALE, c.v[PS_FRAME_SCALE], t, sizeof t); n3pk_row_vc(s, FMP_SCALE, FMP_GRAY, "Meter size", t, FMP_GRAY);
    FmpPlaceText(PS_FRAME_X, c.v[PS_FRAME_X], t, sizeof t); n3pk_row_vc(s, FMP_X, FMP_GRAY, "Left-right", t, FMP_GRAY);
    FmpPlaceText(PS_FRAME_Y, c.v[PS_FRAME_Y], t, sizeof t); n3pk_row_vc(s, FMP_Y, FMP_GRAY, "Up-down", t, FMP_GRAY);  // size and place last, named as on the other meters
    n3pk_reset_row(s, k, 0);
}

static void FmpMaster(int keys, int dir) {
    const PstCfg c = FmpCfg();
    const int want = FmsMasterWant(FmsMasterState(&c, keys), dir);
    const int* set = keys ? kFmsKeySet : kFmsRowSet;
    const int n = keys ? (int)(sizeof kFmsKeySet / sizeof *kFmsKeySet) : (int)(sizeof kFmsRowSet / sizeof *kFmsRowSet);
    for (int i = 0; i < n; ++i) FmpSet(set[i], want);
    FmpNote(keys ? FMP_ALL_KEYS : FMP_ALL_ROWS, keys ? "All key indicators %s (the KEY under the meter and every entry). Saved."
                                                    : "All frame rows %s (player, i-frames). Saved.", want ? "ON" : "OFF");
}
static void FmpAct(N3Pk* k, int page, int id, uint32_t a) {
    (void)k; (void)page;
    const int dir = a == N3PG_LEFT ? -1 : a == N3PG_RIGHT ? 1 : 0;
    if (a != N3PG_LEFT && a != N3PG_RIGHT && a != N3PG_ACCEPT) return;
    if (id == FMP_STYLE) {
        const int v = FmpSet(PS_FRAME_STYLE, FmsStep(PS_FRAME_STYLE, FmpGet(PS_FRAME_STYLE), dir));
        FmpNote(id, v < 0 ? "Could not change frame meter style." : v ? "Ring style. Saved." : "Row style. Saved.");
    } else if (id == FMP_SIZE) {
        const int v = FmpSet(PS_FRAME_SIZE, FmsStep(PS_FRAME_SIZE, FmpGet(PS_FRAME_SIZE), dir));
        FmpNote(id, v < 0 ? "Could not change ring size." : "Ring size saved.");
    } else if (id == FMP_SCALE || id == FMP_X || id == FMP_Y) {
        const int what = id == FMP_SCALE ? PS_FRAME_SCALE : id == FMP_X ? PS_FRAME_X : PS_FRAME_Y;
        const int v = FmpSet(what, FmsStep(what, FmpGet(what), dir));
        FmpNote(id, v < -1 ? "Could not change the frame meter." : "Saved.");
    } else if (id == FMP_ALL_ROWS || id == FMP_ALL_KEYS) {
        FmpMaster(id == FMP_ALL_KEYS, dir);
    } else if (id == FMP_KI_WINDOW) {  // A / Left / Right flip (2.0.27 ChangeKiWindow)
        const int v = FmpSet(PS_KI_WINDOW, !FmpGet(PS_KI_WINDOW));
        FmpNote(id, v ? "Ki window ON. Dark blue on the player frame meter. Saved." : "Ki window OFF. The dark blue is hidden. Saved.");
    } else if (id >= FMP_TOGGLE && id < FMP_TOGGLE + FMP_TOGGLES) {  // A / Left / Right flip (2.0.27 ChangePs)
        const FmpToggle* t = &kFmpToggles[id - FMP_TOGGLE];
        const int v = FmpSet(t->id, !FmpGet(t->id));
        FmpNote(id, "%s %s. Saved.", t->label, v ? "ON" : "OFF");
    } else return;
    if (g_fmpData.log) g_fmpData.log("FRAME METER PAGE: row %d action %u -> %s", id, a, g_fmpNote);
}

// Footer: what the row does (or the last change's note on that row), then how it changes and where it is saved (2.0.27 draw.h).
static const char* FmpHelp(N3Pk* k, int page, int id) {
    (void)k; (void)page;
    static char out[240];
    const char* what = "";
    const char* how = "";
    if (id >= FMP_TOGGLE && id < FMP_TOGGLE + FMP_TOGGLES) { what = kFmpToggles[id - FMP_TOGGLE].note; how = "Saved in Nioh3FrameMeter.ini. A / Left / Right flips it."; }
    else if (id == FMP_ALL_KEYS) { what = "Turns the KEY under the meter and all of its entries ON or OFF together. The Key rows below switch single entries."; how = "A flips; Left = all OFF, Right = all ON. Saved in Nioh3FrameMeter.ini."; }
    else if (id == FMP_ALL_ROWS) { what = "Turns the frame-meter rows (boss, player, i-frames) ON or OFF together. The rows below keep only some."; how = "A flips; Left = all OFF, Right = all ON. Saved in Nioh3FrameMeter.ini."; }
    else if (id == FMP_SCALE) { what = "Size of the whole frame meter (Row or Ring): bars, text, rings and key together. 100% = the normal size."; how = "Left / Right: 50% .. 150%. A: back to 100%. Live. Saved in Nioh3FrameMeter.ini."; }
    else if (id == FMP_X) { what = "Where the frame meter sits left to right (centre of the meter, % of the screen width). Auto = centred."; how = "Left / Right: 5% steps. A: back to Auto. Live. Saved in Nioh3FrameMeter.ini."; }
    else if (id == FMP_Y) { what = "Where the frame meter sits top to bottom (top of the meter, % of the screen height). Auto = just above your health bars."; how = "Left / Right: 5% steps (0 top .. 90). A: back to Auto. Live. Saved in Nioh3FrameMeter.ini."; }
    else if (id == FMP_SIZE) { what = "Size of the circular frame meter: Small, Medium or Large."; how = "Small is the compact default. Row layout is unchanged. Saved in Nioh3FrameMeter.ini."; }
    else if (id == FMP_STYLE) { what = "Row bars or separate PLAYER and BOSS rings. Same lanes, colours, Ki marks and legend."; how = "Left: Row. Right: Ring. A / Enter switches. Saved in Nioh3FrameMeter.ini."; }
    else if (id == FMP_KI_WINDOW) { what = "Whole Ki window in dark blue on the player frame meter. The perfect Ki Pulse part (teal) always shows."; how = "Off by default: only the perfect Ki Pulse frames (teal) show. On adds the rest of the window in dark blue. Saved in Nioh3FrameMeter.ini."; }
    if (g_fmpNote[0] && g_fmpNoteRow == id) what = g_fmpNote;
    snprintf(out, sizeof out, "%s %s", what, how);
    return out;
}
// Reset to defaults (shared/abi/reset_abi.h). Not the master: that is the switch on the Mods page.
static int32_t FmpDiffer(int32_t page) {
    int n = 0;
    if (page) return -1;
    for (int i = 0; i < FMS_KEYS; ++i) n += kFmsSpec[i].id != PS_FRAME_METER && FmpGet(kFmsSpec[i].id) != kFmsSpec[i].def;
    return n;
}
static int32_t FmpReset(int32_t page) {
    int failed = 0;
    (void)page;
    for (int i = 0; i < FMS_KEYS; ++i)
        if (kFmsSpec[i].id != PS_FRAME_METER && FmpGet(kFmsSpec[i].id) != kFmsSpec[i].def) failed += FmpSet(kFmsSpec[i].id, kFmsSpec[i].def) != kFmsSpec[i].def;
    g_fmpNote[0] = 0;
    return failed;
}
static const N3ResetOwner kFmpReset = {sizeof kFmpReset, N3RESET_F_HARMLESS, "FrameMeter", "Frame Meter", NULL, FmpDiffer, FmpReset, NULL};
static const N3PkDef kFmpDef = {FmpRows, FmpAct, FmpHelp, FMP_PAGE};
N3PK_PROVIDER(FmPages, g_fmpKit, "FrameMeter", "Frame Meter")

// Call once from Nioh3Mod_Init. Returns 1 when published (Core v4), 0 = no Core v4 (no page; the meter still runs).
static int FmPagesPublish(const Nioh3CoreApi* api, const FmPagesData* d) {
    g_fmpData = *d;
    n3pk_init(&g_fmpKit, &kFmpDef);
    if (!N3ResetStart(&g_fmpKit.reset, api, &kFmpReset) && d->log) d->log("FRAME METER PAGE: " N3_RESET_NONE);
    if (!NIOH3_CORE_HAS_V4(api) || !api->svc_publish) return 0;
    return api->svc_publish("page.FrameMeter", N3PAGES_VERSION, &FmPages_provider, (uint32_t)sizeof FmPages_provider, "FrameMeter");
}
#endif
