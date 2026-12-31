// carnage_page.h - the Carnage Select tab (Page Provider "page.Carnage", common/page_kit.h). The rows 'Carnage floor', 'Depths layout'
// and 'Carnage start' that were on Training's Player tab (human 2026-12-18, Zack7214 a62fc58e9 / 285313c8b): same texts, same keys.
// Shown only with DLC2 confirmed owned (2026-12-19), else one line says why. Offline / solo only (CarnageWhy). Nothing runs until
// A on 'Carnage start'. The picks are kept in Nioh3Carnage.ini [Carnage] Floor / Layout / Target /
// DepthsAllBosses (written when they change).
// Every callback runs on page_kit's UI worker. Included by carnage.cpp inside namespace carnage.
constexpr int uCarnage = 1;
constexpr int kItBack = -5;
constexpr int kItDepths = 0xF4211;  // 'Depths: all floor bosses' (Zack7214, public v2.0.28)
constexpr int kItCwFloor = 0xF420C, kItCwLayout = 0xF420D, kItCwGo = 0xF420E, kItCwNoDlc = 0xF420F, kItCwTarget = 0xF4210;  // the ids the rows had on Training's tab
int g_cwFloor = 1, g_cwLayout = 0, g_cwTarget = 6;
char (&g_msg)[pk::kMsgSize] = *reinterpret_cast<char (*)[pk::kMsgSize]>(pk::Msg());

// ---- Nioh3Carnage.ini beside the DLL ----
char g_ini[MAX_PATH] = "";
void PicksLoad() {
    snprintf(g_ini, sizeof g_ini, "%s\\Nioh3Carnage.ini", g_dir);
    g_cwFloor = carn::ClampFloor((int)GetPrivateProfileIntA("Carnage", "Floor", 1, g_ini));
    g_cwLayout = carn::ClampLayout((int)GetPrivateProfileIntA("Carnage", "Layout", 0, g_ini));
    g_dpOn.store(GetPrivateProfileIntA("Carnage", "DepthsAllBosses", 0, g_ini) == 1);
    g_cwTarget = carn::ClampTarget((int)GetPrivateProfileIntA("Carnage", "Target", 6, g_ini));
    Log("Carnage: picks from %s: floor %d, layout %d, %s, Depths all floor bosses %s", g_ini, g_cwFloor, g_cwLayout, CwTargetName(g_cwTarget), g_dpOn.load() ? "ON" : "OFF");
}
void PickSave(const char* key, int v) {
    char b[16];
    snprintf(b, sizeof b, "%d", v);
    if (g_ini[0]) WritePrivateProfileStringA("Carnage", key, b, g_ini);
}

void CwFloorStep(int dir) { g_cwFloor = carn::FloorStep(g_cwFloor, dir); PickSave("Floor", g_cwFloor); g_msg[0] = 0; }  // Left / Right 1, A +10
void CwLayoutStep(int dir) { g_cwLayout = carn::LayoutStep(g_cwLayout, dir); PickSave("Layout", g_cwLayout); g_msg[0] = 0; }
void CwTargetStep(int dir) { g_cwTarget = carn::TargetStep(g_cwTarget, dir); PickSave("Target", g_cwTarget); g_msg[0] = 0; }
void CwGo() {
    const int layout = g_cwFloor > 20 ? g_cwLayout : 0;
    Log("Carnage: menu pick: floor %d, layout %d, %s", g_cwFloor, layout, CwTargetName(g_cwTarget));
    if (const char* no = N3CarnageDlcWhy(g_cwFloor, OwnsDlcBit(8), OwnsDlcBit(9))) {  // 2026-12-19: fail-closed, checked again by the Trips tool
        snprintf(g_msg, sizeof g_msg, "Not started: %s.", no);
        return;
    }
    if (const char* no = CwNoStart()) {
        snprintf(g_msg, sizeof g_msg, "Not available: %s. Nothing started.", no);
        return;
    }
    g_cwPendAt.store(GetTickCount64());
    g_cwPend.store(carn::PackPick(g_cwFloor, layout, g_cwTarget));
    snprintf(g_msg, sizeof g_msg, "Starting Carnage floor %d (%s)... If nothing happens, the toast says why (offline, outside a fight, not paused).", g_cwFloor, CwTargetName(g_cwTarget));
}

// 'Depths: all floor bosses': A flips, Left = off, Right = on. The first ON looks the game code up and patches its two calls (here, on
// the menu's worker, not on the game thread).
void DepthsPress(int dir) {
    const int cur = g_dpOn.load(), on = dir == 0 ? !cur : dir > 0;
    if (on != cur) { g_dpOn.store(on); PickSave("DepthsAllBosses", on); Log("Carnage: menu: Depths all floor bosses %s", on ? "ON" : "OFF"); }
    if (!on) snprintf(g_msg, sizeof g_msg, "OFF: the Floor Bosses of the Depths are the game's own again (14 bosses). Saved.");
    else if (DepthsInstall(pk::detail::CoreTable())) snprintf(g_msg, sizeof g_msg, "ON: the Floor Boss of a Depths floor (21-100) is any of 50 bosses, from the next floor you enter. Offline, with both DLCs. Saved.");
    else snprintf(g_msg, sizeof g_msg, "Saved as ON, but it can't work now: %s.", g_dpWhy[0] ? g_dpWhy : "the game is still starting");
}
// "Reset this page" / "Reset this mod" (shared/abi/reset_abi.h): one page, so both are the same settings
int32_t PickDiffer(int32_t) { const pk::Quiet q; return (g_cwFloor != 1) + (g_cwLayout != 0) + (g_cwTarget != 6) + (g_dpOn.load() != 0); }
int32_t PickReset(int32_t) {
    const pk::Quiet q;
    if (g_cwFloor != 1) PickSave("Floor", g_cwFloor = 1);
    if (g_cwLayout) PickSave("Layout", g_cwLayout = 0);
    if (g_cwTarget != 6) PickSave("Target", g_cwTarget = 6);
    if (g_dpOn.load()) { g_dpOn.store(0); PickSave("DepthsAllBosses", 0); }
    return 0;
}
constexpr N3ResetOwner kResetOwner = {sizeof kResetOwner, 0, "Carnage", "Carnage Select", nullptr, PickDiffer, PickReset, nullptr};
bool DepthsOn() { return g_dpOn.load() == 1 && g_dpState.load() >= 0; }

// ---- page_kit callbacks ----
int PgItems(int* out, int cap) {
    int n = 0;
    auto add = [&](int id) { if (n < cap) out[n++] = id; };
    if (carn::RowsShown(OwnsDlcBit(9))) {  // 2026-12-19: DLC2 content: rows only with DLC2 confirmed owned
        add(kItCwFloor);
        if (g_cwFloor > 20) add(kItCwLayout);
        add(kItDepths);
        add(kItCwTarget);
        add(kItCwGo);  // last: what the rows above picked
        pk::ResetRows(add, 0);
    } else {
        add(kItCwNoDlc);
    }
    return n;
}
void PgRow(pk::Add& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] == kItCwFloor) {  // human 2026-12-18
        const int r = CwReached();
        char val[96];
        if (g_cwFloor <= 20) snprintf(val, sizeof val, "%d (Floor Boss %s)", g_cwFloor, CwWho(g_cwFloor, 6));
        else snprintf(val, sizeof val, "%d (Depths)", g_cwFloor);
        add(sel ? cWhite : cGray, sel, "%s Carnage floor: %s%s   Left / Right, A = +10", mk, val, r >= 0 && g_cwFloor > r ? "  [above your reached floor]" : "");
    } else if (it[i] == kItCwLayout) {  // human 2026-12-18
        if (g_cwLayout) add(sel ? cWhite : cGray, sel, "%s Depths layout: floor %d's (Floor Boss %s)   Left / Right", mk, g_cwLayout, DepthsOn() ? "random, any boss" : CwWho(g_cwLayout, 6));
        else add(sel ? cWhite : cGray, sel, "%s Depths layout: random (the game's pick)   Left / Right", mk);
    } else if (it[i] == kItCwTarget) {
        const int lay = g_cwFloor <= 20 ? g_cwFloor : g_cwLayout;
        const char* who = g_cwTarget == 6 && g_cwFloor > 20 && DepthsOn() ? "any boss" : g_cwTarget && lay ? CwWho(lay, g_cwTarget) : "";
        add(sel ? cWhite : cGray, sel, "%s Target: %s%s%s   Left / Right", mk, CwTargetName(g_cwTarget), who[0] ? " - " : "", who);
    } else if (it[i] == kItCwGo) {  // human 2026-12-18
        add(sel ? cWhite : cGray, sel, "%s Carnage start: floor %d, %s   A = go", mk, g_cwFloor, CwTargetName(g_cwTarget));
    } else if (it[i] == kItDepths) {
        const bool on = g_dpOn.load() == 1, off = g_dpState.load() < 0;
        add(sel ? cWhite : off ? cDim : cGray, sel, "%s Depths: all floor bosses: %s%s   A / Left / Right", mk, on ? "ON" : "OFF", off ? " (not on this game version)" : "");
    } else if (it[i] == kItCwNoDlc) {
        const int o = OwnsDlcBit(9);
        add(sel ? cWhite : cDim, sel, "%s %s", mk, o == 0 ? "Battlefield of Carnage needs the DLC2 Bloody Insurrection." : "Checking DLC2 ownership (the game's DLC check is not readable yet)...");
    }
}
void PgTitle(char* b, size_t n) { snprintf(b, n, "Carnage Select v" CARNAGE_VERSION " - by Zack7214"); }
void PgFooter(char* footer, size_t nf, const int* it, int n) {
    const int sel = pk::Sel();
    const int item = sel >= 0 && sel < n ? it[sel] : 0;
    if (item == kItCwLayout)
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Depths floors (21-100) use the 5 Commanders and the Floor Boss of one floor 1-20. Random = the game's pick; or pick the floor whose bosses you want.");
    else if (item == kItCwTarget)
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Where Carnage start puts you: at the start of the floor, straight at Commander 1-5, or at the Floor Boss.");
    else if (item == kItCwFloor || item == kItCwGo)
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Starts Battlefield of Carnage at any floor (Depths 21-100 too), the game's own way: at the start of the floor, straight at Commander 1-5, or at the Floor Boss. Offline, outside fights. A win counts as normal.");
    else if (item == kItDepths)
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "ON: the Floor Boss of a Depths floor (21-100) is picked from 50 bosses, each as likely as the next, instead of the game's 14. Arena, level, rewards and progress stay the game's. Offline only, needs both DLCs. OFF by default.");
    else if (item == kItCwNoDlc)
        snprintf(footer, nf, "Carnage Select starts DLC2 content, so its rows show only once the game confirms you own DLC2 (floor 5 and up also need DLC1).");
    else
        snprintf(footer, nf, "%s", g_msg);
}
const char* PgGroup(int item) { return item == kItCwFloor || item == kItCwLayout || item == kItDepths || item == kItCwTarget || item == kItCwGo || item == kItCwNoDlc ? "Battlefield of Carnage" : nullptr; }
void PgChange(int item, int dir) {
    if (item == kItCwFloor) CwFloorStep(dir);  // human 2026-12-18
    else if (item == kItCwLayout) CwLayoutStep(dir);
    else if (item == kItCwTarget) CwTargetStep(dir);
    else if (item == kItDepths) DepthsPress(dir);
}
bool PgAct(int item) {
    if (item == kItCwFloor) CwFloorStep(0);  // human 2026-12-18 (A = +10)
    else if (item == kItCwLayout) CwLayoutStep(1);
    else if (item == kItCwTarget) CwTargetStep(1);
    else if (item == kItCwGo) CwGo();  // the only row that starts anything
    else if (item == kItDepths) DepthsPress(0);
    return false;
}
const pk::Pages kPages = {
    "Carnage", 1, {{nullptr, "Carnage Select", uCarnage}, {nullptr, nullptr, 0}}, kItBack,
    PgItems, PgRow, PgTitle, PgFooter, PgGroup, PgChange, PgAct, nullptr, nullptr, nullptr, nullptr, nullptr};
