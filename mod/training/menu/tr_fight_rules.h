// tr_fight_rules.h - Training's 'Death and loot' page: the [Summon] kill rules of Training's bosses (Training sessions and the bosses
// a Training-hosted Boss Match swap spawns). Moved from Boss Rematch (audit #11, G-br; rules 2 / 4: Training's settings live on
// Training's tab, Boss Rematch hosts none of them). Same row ids, texts, footers and steps as Boss Rematch's rows were
// (rematch.cpp kItDeathCut .. kItHp0W, 'Death and loot rules' page 908). Training's own exports through TrainingExport (the
// practice_stats_menu.h pattern). Defaults: tr_page_defaults.h (uFightRules). Included by tr_pages.h inside the Training menu namespace.
#pragma once
constexpr int uFightRules = 908, kItFightRules = -50;  // the page and its open row on the Training page
constexpr int kItDeathCut = -20, kItDeathBlow = -21, kItDeathLoot = -22;  // [Summon] CutsceneOnKill / DeathBlowRequired / BossLoot
constexpr int kItNoFin = -26;  // [Summon] KiBreakNoFinisher
constexpr int kItFinT = -27, kItHp0W = -28;  // [Summon] FinisherKillTimeoutMs / KiBreakHp0WindowMs
bool FrAvailable() { return TrainingExport("Nioh3Training_SetDeathCfg") || TrainingExport("Nioh3Training_SetNoFinisher") || TrainingExport("Nioh3Training_SetTuning"); }
template <class Add> void FrAddPage(Add&& add) {
    if (TrainingExport("Nioh3Training_SetDeathCfg")) { add(kItDeathCut); add(kItDeathBlow); add(kItDeathLoot); }
    if (TrainingExport("Nioh3Training_SetNoFinisher")) add(kItNoFin);
    if (TrainingExport("Nioh3Training_SetTuning")) { add(kItFinT); add(kItHp0W); }
}
bool FrIsItem(int item) { return item == kItDeathCut || item == kItDeathBlow || item == kItDeathLoot || item == kItNoFin || item == kItFinT || item == kItHp0W; }
bool FrDeathGet(int& loot, int& blow, int& cut) {
    using Fn = void (*)(int*, int*, int*);
    const auto f = (Fn)TrainingExport("Nioh3Training_GetDeathCfg");
    if (!f) return false;
    f(&loot, &blow, &cut);
    return true;
}
int FrNoFin() { using G = int (*)(); const auto g = (G)TrainingExport("Nioh3Training_GetNoFinisher"); return g ? g() : -1; }
int FrTuneGet(int which) { using G = int (*)(int); const auto g = (G)TrainingExport("Nioh3Training_GetTuning"); return g ? g(which) : -1; }
// A (dir 0) flips / steps, Left (-1) / Right (+1). Returns true when the item was one of these rows.
bool FrChange(int item, int dir) {
    if (!FrIsItem(item)) return false;
    if (item == kItDeathCut || item == kItDeathBlow || item == kItDeathLoot) {
        using Fn = void (*)(int, int, int, int);
        const auto set = (Fn)TrainingExport("Nioh3Training_SetDeathCfg");
        int loot = 0, blow = 1, cut = 0;
        if (!set || !FrDeathGet(loot, blow, cut)) { snprintf(g_msg, sizeof g_msg, "This Training build has no kill rules."); return true; }
        int& v = item == kItDeathCut ? cut : item == kItDeathBlow ? blow : loot;
        v = dir ? (dir > 0) : !v;
        set(item == kItDeathLoot ? loot : -1, item == kItDeathBlow ? blow : -1, item == kItDeathCut ? cut : -1, 1);
        Log("Training menu: death toggle -> CutsceneOnKill %d DeathBlowRequired %d BossLoot %d", cut, blow, loot);
    } else if (item == kItNoFin) {
        using S = void (*)(int, int);
        const auto s = (S)TrainingExport("Nioh3Training_SetNoFinisher");
        const int cur = FrNoFin();
        if (!s || cur < 0) return true;
        const int v = dir ? (dir > 0) : !cur;
        s(v, 1);
        Log("Training menu: KiBreakNoFinisher -> %d", v);
    } else {  // dir > 0 longer, < 0 shorter, 0 (A) = longer, wrapping to the minimum after the maximum
        using S = int (*)(int, int, int);
        const auto set = (S)TrainingExport("Nioh3Training_SetTuning");
        const int which = item == kItFinT ? 0 : 1, step = which == 0 ? 500 : 100, lo = which == 0 ? 500 : 200, hi = which == 0 ? 30000 : 5000;
        int v = FrTuneGet(which);
        if (!set || v < 0) { snprintf(g_msg, sizeof g_msg, "This Training build has no kill / finisher sliders."); return true; }
        v = dir < 0 ? v - step : v + step;
        if (dir == 0 && v > hi) v = lo;
        v = v < lo ? lo : v > hi ? hi : v;
        v = set(which, v, 1);
        Log("Training menu: slider %s -> %d ms", which == 0 ? "FinisherKillTimeoutMs" : "KiBreakHp0WindowMs", v);
    }
    g_msg[0] = 0;
    return true;
}
// #8827 toggle matrix: No grapple ON owns the HP floor -> 'Require final blow' and 'Boss death animation' do not apply; the death
// animation also needs 'Require final blow' ON. Shown dim with the reason (values stay saved).
bool FrRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (item == kItFightRules) { snprintf(buf, n, "%s Death and loot rules   A: open", mk); *color = sel ? cWhite : cGray; return true; }
    if (!FrIsItem(item)) return false;
    int loot = 0, blow = 1, cut = 0;
    const bool ok = FrDeathGet(loot, blow, cut);
    const bool nofin = FrNoFin() > 0;
    if (item == kItDeathCut || item == kItDeathBlow || item == kItDeathLoot) {
        const int v = item == kItDeathCut ? cut : item == kItDeathBlow ? blow : loot;
        const char* why = item == kItDeathLoot ? "" : nofin ? "   (inactive: No grapple is ON)" : (item == kItDeathCut && !blow) ? "   (inactive: final blow is OFF)" : "";
        snprintf(buf, n, "%s %-24s %s   A / Left / Right%s", mk, item == kItDeathCut ? "Boss death animation:" : item == kItDeathBlow ? "Require final blow:" : "Boss loot:",
                 !ok ? "?" : v ? "ON" : "OFF", why);
        *color = sel ? cWhite : !ok || *why ? cDim : cGray;
    } else if (item == kItNoFin) {
        const int v = FrNoFin();
        snprintf(buf, n, "%s %-24s %s   A / Left / Right", mk, "No grapple in Ki break:", v < 0 ? "?" : v ? "ON" : "OFF");
        *color = sel ? cWhite : cGray;
    } else {
        const int v = FrTuneGet(item == kItFinT ? 0 : 1);
        const char* why = item == kItFinT ? (nofin ? "   (inactive: No grapple is ON)" : !blow ? "   (inactive: final blow is OFF)" : !cut && !loot ? "   (needs death animation or loot)" : "")
                                          : (!nofin ? "   (needs No grapple ON)" : "");
        char val[24];
        if (v < 0) snprintf(val, sizeof val, "?");
        else snprintf(val, sizeof val, "%d.%d s", v / 1000, (v % 1000) / 100);
        snprintf(buf, n, "%s %-24s %-7s   Left / Right%s", mk, item == kItFinT ? "Final-blow timeout:" : "Zero-HP combo timeout:", val, why);
        *color = sel ? cWhite : v < 0 || *why ? cDim : cGreen;
    }
    return true;
}
const char* FrFooter(int item) {
    switch (item) {
    case kItFightRules: return "Training and spawned Boss Matches: death animation, final blow, loot, and grapple rules. Boss Matches start with loot and No grapple OFF.";
    case kItDeathCut: return "Training / spawned Boss Matches: play the boss death animation after one final blow. No story cutscene. Needs Require final blow ON and No grapple OFF. Saved.";
    case kItDeathBlow: return "Training / spawned Boss Matches: ON requires a final blow at zero HP; OFF kills at zero HP. No grapple overrides this rule. Saved.";
    case kItDeathLoot: return "Training / spawned Boss Matches: drop boss loot and Amrita, with one final blow. No first-clear rewards. Boss Matches start this OFF; you can enable it during the match.";
    case kItNoFin: return "Training / spawned Boss Matches: block grapples during Ki break. At zero HP, keep attacking until the combo timeout expires. Boss Matches start this OFF.";
    case kItFinT: return "Death animation / Boss loot: kill when the first final-blow animation ends, or after this timeout. Left / Right: 0.5 s. Saved.";
    case kItHp0W: return "With No grapple ON, a zero-HP boss dies after this long without a hit. Left / Right: 0.1 s. Shared by Training and spawned Boss Matches. Saved.";
    default: return nullptr;
    }
}
