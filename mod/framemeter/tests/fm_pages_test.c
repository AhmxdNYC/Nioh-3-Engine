// fm_pages_test.c - the Frame Meter's settings page (frame_meter/fm_pages.h) through its Page Provider table, on a fake settings
// table (fm_settings_calc.h FmsApply): rows, order and values as 2.0.27's EngineFix Frame Meter page, steps, masters, help.
#include <assert.h>
#include <stdio.h>
#include "../../n3engine/src/core_api.h"
#include "../../frame_meter/fm_pages.h"

static int g_n, g_fail;
#define CHECK(c) do { ++g_n; if (!(c)) { ++g_fail; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static PstCfg g_c;
static int FGet(int id) { return FmsIsKey(id) ? g_c.v[id] : -1; }
static int FSet(int id, int v) { int t[4]; return FmsApply(&g_c, id, v, t); }
static N3PageSnapshot g_s;
static uint64_t g_sess;
static void Snap(void) { memset(&g_s, 0, sizeof g_s); g_s.size = sizeof g_s; g_s.version = N3PAGES_SNAPSHOT_VERSION; CHECK(FmPages_provider.copy_snapshot(g_sess, &g_s, sizeof g_s) == N3PG_OK); }
static void Post(uint32_t a) { CHECK(FmPages_provider.post(g_sess, g_s.generation, a) == N3PG_OK); Snap(); }
static int Sel(void) { for (uint32_t i = 0; i < g_s.row_count; ++i) if (g_s.rows[i].selected) return (int)i; return -1; }
static int Row(const char* label) { size_t n = strlen(label); for (uint32_t i = 0; i < g_s.row_count; ++i) if (!strncmp(g_s.rows[i].text, label, n) && g_s.rows[i].text[n] == '\t') return (int)i; return -1; }
static const char* Val(const char* label) { int r = Row(label); const char* t = r >= 0 ? strchr(g_s.rows[r].text, '\t') : 0; return t ? t + 1 : ""; }
static void Goto(const char* label) { int guard = 40; while (Sel() != Row(label) && guard--) Post(N3PG_DOWN); CHECK(Sel() == Row(label)); }

static int32_t FakePress(int32_t id, int32_t page, char* say, int32_t n) { (void)id; snprintf(say, (size_t)n, "said"); return kFmpReset.reset(page) ? N3RESET_PART : N3RESET_DONE; }
static const char* FakeText(int32_t row, int32_t part) { return part == N3RESET_HELP ? "help" : part == N3RESET_VALUE ? "A: reset" : row == N3RESET_MOD ? "Reset this mod" : "?"; }
static const N3ResetApi kFakeReset = {N3_SVC_HDR(N3ResetApi, N3_RESET_VERSION), 0, FakePress, FakeText};
int main(void) {
    FmsDefaults(&g_c);
    (void)FmPagesPublish;  // the real publish needs Core v4 (framemeter.c)
    const FmPagesData d = {FGet, FSet, 0};
    g_fmpData = d; n3pk_init(&g_fmpKit, &kFmpDef);
    CHECK(!strcmp(FmPages_provider.mod, "FrameMeter") && !strcmp(FmPages_provider.title, "Frame Meter"));
    CHECK((FmPages_provider.caps & N3PAGES_REQUIRED_CAPS) == N3PAGES_REQUIRED_CAPS);
    CHECK(FmPages_provider.attach(7, &g_sess) == N3PG_OK && g_sess);
    Snap();
    Post(N3PG_OPEN);
    CHECK(g_s.flags & N3PG_F_OPEN);
    // 1 title + 5 look rows + All frame rows + Ki window + 16 toggles + All key indicators = 24 (= the snapshot's 24 rows)
    CHECK(g_s.row_count == 24 && !strcmp(g_s.rows[0].text, "Frame Meter"));
    static const char* order[] = {"Display Style", "All Frame Rows", "Full Ki Pulse Window",
        "Player Frame Meter", "Invulnerability Lane", "Player Attack Row", "Negative Ki Bar", "Color Legend", "Numeric Frame Readout", "Ki Pulse Lane",
        "All Legend Entries", "Legend: Startup", "Legend: Active", "Legend: Recovery", "Legend: Unblockable", "Legend: Grab", "Legend: Other States", "Legend: Timing Marks",
        "Legend: Ki Pulse", "Legend: Invulnerability", "Ring Size", "Meter Scale", "Horizontal Position", "Vertical Position"};
    for (int i = 0; i < 23; ++i) CHECK(Row(order[i]) == i + 1);
    Post(N3PG_UP); CHECK(Row("Vertical Position") == Sel() && Row("Horizontal Position") == Sel() - 1 && Row("Meter Scale") == Sel() - 2 && Row("Ring Size") == Sel() - 3 && Row("Legend: Invulnerability") == Sel() - 4);  // the place is last
    CHECK(!strcmp(Val("Vertical Position"), "< Auto >")); Post(N3PG_DOWN);
    CHECK(!strcmp(Val("Display Style"), "< Row >") && !strcmp(Val("Ring Size"), "< Small >") && !strcmp(Val("Meter Scale"), "< 100% >"));
    CHECK(!strcmp(Val("Horizontal Position"), "< Auto >") && !strcmp(Val("Full Ki Pulse Window"), "OFF"));
    CHECK(!strcmp(Val("All Frame Rows"), "MIXED") && !strcmp(Val("All Legend Entries"), "ON") && !strcmp(Val("Player Frame Meter"), "OFF"));
    CHECK(Sel() == 1 && strstr(g_s.footer, "horizontal Row bars or circular Player and Boss Rings") && !strstr(g_s.footer, ".ini"));
    Post(N3PG_RIGHT); CHECK(g_c.v[PS_FRAME_STYLE] == 1 && !strcmp(Val("Display Style"), "< Ring >") && strstr(g_s.footer, "Switched to Ring style."));
    Post(N3PG_ACCEPT); CHECK(g_c.v[PS_FRAME_STYLE] == 0);
    Goto("Ring Size"); Post(N3PG_RIGHT); Post(N3PG_RIGHT); Post(N3PG_RIGHT); CHECK(g_c.v[PS_FRAME_SIZE] == 2 && !strcmp(Val("Ring Size"), "< Large >"));
    Post(N3PG_ACCEPT); CHECK(g_c.v[PS_FRAME_SIZE] == 0);
    Goto("Meter Scale"); Post(N3PG_LEFT); CHECK(g_c.v[PS_FRAME_SCALE] == 90); Post(N3PG_ACCEPT); CHECK(g_c.v[PS_FRAME_SCALE] == 100);
    Goto("Horizontal Position"); Post(N3PG_RIGHT); CHECK(g_c.v[PS_FRAME_X] == 55 && !strcmp(Val("Horizontal Position"), "< 55% >")); Post(N3PG_ACCEPT); CHECK(g_c.v[PS_FRAME_X] == -1);
    Goto("Vertical Position"); Post(N3PG_LEFT); CHECK(g_c.v[PS_FRAME_Y] == 60);
    Goto("All Frame Rows"); Post(N3PG_ACCEPT);  // mixed -> all on
    CHECK(g_c.v[PS_PLAYER_METER] && g_c.v[PS_FRAME_PROW] && g_c.v[PS_FRAME_IFR] && !strcmp(Val("All Frame Rows"), "ON") && strstr(g_s.footer, "All frame rows ON."));
    Post(N3PG_LEFT); CHECK(!g_c.v[PS_PLAYER_METER] && !g_c.v[PS_FRAME_PROW] && !g_c.v[PS_FRAME_IFR]);
    Goto("Full Ki Pulse Window"); Post(N3PG_LEFT); CHECK(g_c.v[PS_KI_WINDOW] == 1 && strstr(g_s.footer, "Full Ki Pulse window ON")); Post(N3PG_RIGHT); CHECK(g_c.v[PS_KI_WINDOW] == 0);
    Goto("Negative Ki Bar"); Post(N3PG_RIGHT); CHECK(g_c.v[PS_NEG_KI_METER] == 1 && strstr(g_s.footer, "Negative Ki Bar ON."));
    Goto("All Legend Entries"); Post(N3PG_ACCEPT); CHECK(!g_c.v[PS_FRAME_LEGEND] && !g_c.v[PS_KEY_IFR] && !strcmp(Val("All Legend Entries"), "OFF"));
    Goto("Legend: Grab"); Post(N3PG_ACCEPT); CHECK(g_c.v[PS_KEY_GRAB] == 1 && !strcmp(Val("All Legend Entries"), "MIXED"));
    CHECK(strstr(g_s.footer, "Legend: Grab ON.") && !strstr(g_s.footer, "A / Left / Right") && !strstr(g_s.footer, ".ini"));
    {   // pages v2: snapshot v3 carries the value colors (2.0.27: gray labels, ON green, MIXED yellow, other values gray)
        static N3PageSnapshotV3 v3;
        CHECK(FmPages_provider.caps & N3PG_CAP_VALUE_COLOR);
        memset(&v3, 0, sizeof v3); v3.v2.size = sizeof v3; v3.v2.version = N3PAGES_SNAPSHOT_VERSION_VC;
        CHECK(FmPages_provider.copy_snapshot(g_sess, &v3.v2, sizeof v3) == N3PG_OK);
        const int ki = Row("Full Ki Pulse Window"), keys = Row("All Legend Entries"), grab = Row("Legend: Grab"), style = Row("Vertical Position");  // the window scrolled: 25 lines, 24 shown (the title stays)
        CHECK(style > 0 && v3.v2.row_count == g_s.row_count && !strcmp(v3.v2.rows[ki].text, g_s.rows[ki].text));
        CHECK(v3.value_color[ki] == FMP_GRAY && v3.value_color[keys] == FMP_YELLOW && v3.value_color[grab] == FMP_GREEN && v3.value_color[style] == FMP_GRAY);
        CHECK(v3.v2.rows[grab].color == FMP_GRAY && v3.value_color[0] == 0);
        v3.v2.version = 9; CHECK(FmPages_provider.copy_snapshot(g_sess, &v3.v2, sizeof v3) == N3PG_BAD_VERSION);
    }
    {   // "Reset this mod" (shared/abi/reset_abi.h): the row, its words and the question are the menu's; the meter counts and sets
        CHECK(Row("Reset this mod") < 0);  // no Menu tool: no row
        g_c.v[PS_FRAME_METER] = 1;
        const int n = FmpDiffer(0);
        CHECK(n > 3 && FmpDiffer(1) == -1);
        g_fmpKit.reset.api = &kFakeReset; g_fmpKit.reset.id = 1; g_fmpKit.reset.owner = &kFmpReset;
        Goto("Reset this mod"); CHECK(!strcmp(Val("Reset this mod"), "A: reset") && !strcmp(g_s.footer, "help"));
        Post(N3PG_LEFT); CHECK(FmpDiffer(0) == n && !g_s.toast[0]);
        Post(N3PG_ACCEPT); CHECK(!FmpDiffer(0) && g_c.v[PS_FRAME_METER] == 1 && !strcmp(g_s.toast, "said"));  // the master is the Mods page switch
        g_c.v[PS_FRAME_METER] = 0;
    }
    Post(N3PG_BACK); CHECK(!(g_s.flags & N3PG_F_OPEN));
    CHECK(FmPages_provider.detach(g_sess) == N3PG_OK);
    // pure steps
    CHECK(FmsStep(PS_FRAME_SCALE, 150, 1) == 150 && FmsStep(PS_FRAME_SCALE, 50, -1) == 50 && FmsStep(PS_FRAME_Y, 5, -1) == 0 && FmsStep(PS_FRAME_Y, 90, 1) == 90);
    CHECK(FmsStep(PS_FRAME_X, -1, -1) == 45 && FmsStep(PS_FRAME_Y, -1, 1) == 70 && FmsStep(PS_FRAME_SIZE, 0, -1) == 0 && FmsStep(PS_FRAME_SIZE, 2, 0) == 0);
    printf("fm_pages: %d checks, %d failed\n", g_n, g_fail);
    return g_fail != 0;
}
