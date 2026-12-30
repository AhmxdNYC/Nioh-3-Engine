// user #22389: Practice stats rows. Included by menu/training_pages.cpp (Training's own tab) right after boss_vitals_menu.h (same helpers: TrainingExport,
// g_msg, Log, colours). Training side: Nioh3Training practice_stats_game.h (exports Nioh3Training_PracticeStatGet / _PracticeStatSet, constants in
// practice_stats.h). Values are saved in Nioh3Training.ini [Practice]; every one defaults OFF / 1.0x (Negative Ki meter: ON).
//   Practice > Player page : Infinite Ki (stamina), Damage I deal (x0.1 .. x10), Ki damage I deal (x0 .. x10, user #22588), Infinite ninjutsu, Player speed.
//   Boss X health and Ki page (below that boss's own infinite health / infinite Ki rows): Boss Ki drain
//   (Ki lost per second, 0 = OFF), One-hit Ki break (user #22588), Hold Ki break (user #22918), then (user #23013) Hold Ki break v2, Ki floor depth and
//   Ki break log, (user #23400) Negative Ki meter, Boss speed (notes/boss-speed-lever-22389.md). These apply to all Training bosses.
//   Time of day / Weather are global settings in the mod menu's Display Overlays (#38871), not Practice hub rows.
#include "../../practice/practice_stats.h"
#include "../../shared/hud_place.h"  // 2.0.16-test11: the place / size steps, shared with the Boss Rush HUD
constexpr int kItPstBase = 0xD0000;  // kItPstBase + PS_* (positive ids like kItBvOpenBase; no other range uses 0xD0000)
constexpr int kItPstResetFight = kItPstBase + 0x80;  // user #22592: 'Reset fight' action row on the Practice hub (not a PS_* setting)
constexpr int kItPstFreeze = kItPstBase + 0x81;  // user #22589: 'Freeze fight' toggle (Nioh3Training practice_freeze_game.h, not saved)
constexpr int kItPstStep = kItPstBase + 0x82;    // user #22589: 'Step 1 frame' action row
constexpr int kItPstAllRows = kItPstBase + 0x83;  // human #38180: master for the frame-meter rows (boss / player / i-frames)
constexpr int kItPstAllKeys = kItPstBase + 0x84;  // human #38180: master for the KEY (legend) and every KEY entry group
constexpr int kItPstDarkNow = kItPstBase + 0x85;  // human 2026-12-03: 'Enter Dark Realm now' action row (Nioh3Training_DarkRealmEnterNow)
bool IsPstItem(int item) { return (item >= kItPstBase && item < kItPstBase + PS_N) || item == kItPstResetFight || item == kItPstFreeze || item == kItPstStep || item == kItPstAllRows || item == kItPstAllKeys || item == kItPstDarkNow; }
// the settings each master covers; value 1 = all ON, 0 = all OFF, 2 = mixed, -1 = Nioh3Training too old
constexpr int kPstRowSet[] = {PS_FRAME_METER, PS_PLAYER_METER, PS_FRAME_PROW, PS_FRAME_IFR};
constexpr int kPstKeySet[] = {PS_FRAME_LEGEND, PS_KEY_STARTUP, PS_KEY_ACTIVE, PS_KEY_RECOVERY, PS_KEY_UNBLOCK, PS_KEY_GRAB, PS_KEY_OTHER, PS_KEY_TIMING, PS_KEY_KI, PS_KEY_IFR};
// Practice freeze export: op 0 off, 1 on, -1 toggle, 2 step, 3 query -> -2 not live, else bit 0 frozen, bit 1 requested, bit 2 step ok, frames << 8.
int PfzCall(int op) { using F = int (*)(int); const auto f = (F)TrainingExport("Nioh3Training_PracticeFreeze"); return f ? f(op) : -1; }
const char* PfzKey(int which, char* b, size_t n) {  // which 0 freeze, 1 step
    using F = int (*)(); const auto f = (F)TrainingExport("Nioh3Training_PracticeFreezeKeys");
    const int vk = f ? ((f() >> (which * 8)) & 0xFF) : 0;
    if (vk >= 0x70 && vk <= 0x87) snprintf(b, n, "F%d", vk - 0x6F); else if (vk) snprintf(b, n, "key 0x%X", vk); else snprintf(b, n, "no key");
    return b;
}
bool PstAvailable() { return TrainingExport("Nioh3Training_PracticeStatSet") != nullptr && TrainingExport("Nioh3Training_PracticeStatGet") != nullptr; }
int PstGet(int what) {
    using Fn = int (*)(int);
    const auto f = (Fn)TrainingExport("Nioh3Training_PracticeStatGet");
    return f ? f(what) : -1;
}
int PstSet(int what, int value) {
    using Fn = int (*)(int, int, int);
    const auto f = (Fn)TrainingExport("Nioh3Training_PracticeStatSet");
    return f ? f(what, value, 1) : -1;
}
// TASK #137249: Player > Player stats page rows (were flat on Player).
template <class Add> void PstAddPlayerStatRows(Add&& add) {
    if (!PstAvailable()) return;
    add(kItPstBase + PS_PLAYER_INF_KI); add(kItPstBase + PS_PLAYER_INF_NIN); add(kItPstBase + PS_PLAYER_INF_SOUL); if (PstGet(PS_AP_FULL) >= 0) { add(kItPstBase + PS_AP_FULL); add(kItPstBase + PS_AP_HOLD); } add(kItPstBase + PS_DMG_DEALT); add(kItPstBase + PS_KI_DEALT); add(kItPstBase + PS_PLAYER_SPEED);  // Player frame meter: Display Overlays only
}
// Practice hub rows. The frame meter switch, frame rows and KEY entries live only in the mod menu's
// Display Overlays > Frame meter settings page (human request: frame meter settings out of Practice).
template <class Add> void PstAddHubRows(Add&& add) {
    if (TrainingExport("Nioh3Training_PracticeFreeze")) { add(kItPstFreeze); add(kItPstStep); }  // user #22589
    if (TrainingExport("Nioh3Training_ResetFight")) add(kItPstResetFight);
}
// 'Reset fight': bosses full HP/Ki + back at their start, player full HP/Ki + back at the Practice start (Nioh3Training_ResetFight, bit mask 1/2/4/8).
void PstResetFight() {
    using F = int (*)();
    const auto f = (F)TrainingExport("Nioh3Training_ResetFight");
    const int rc = f ? f() : -1;
    Log("Training menu: Reset fight -> %d (#22592)", rc);
    if (rc < 0) snprintf(g_msg, sizeof g_msg, "Requires a newer Training mod with Reset fight.");
    else if (!rc) snprintf(g_msg, sizeof g_msg, "Nothing to reset: start a Training session or summon a Training boss first.");
    else {
        snprintf(g_msg, sizeof g_msg, "Fight reset: bosses %s, you %s%s.", (rc & 1) ? "at full HP and Ki" : "(none alive)", (rc & 4) ? "at full HP and Ki" : "unchanged", (rc & 8) ? ", back at your session start" : " (no session start recorded, your position is unchanged)");
        ToastF(cGreen, 2000, "Fight reset.");
    }
}
// human #156988: the Training row only for a boss that has a Dark Realm (Training reads it from the boss's own action data; older Training: hidden)
int PstBossHasRealm() { using F = int (*)(); const auto f = (F)TrainingExport("Nioh3Training_BossHasRealm"); return f ? f() : -1; }
// human 2026-12-03: 'Enter Dark Realm now' row id (0 = Training too old), shown next to the Dark Realm toggle
int PstDarkNowItem() { return PstAvailable() && TrainingExport("Nioh3Training_DarkRealmEnterNow") ? kItPstDarkNow : 0; }
void PstDarkRealmNow() {
    using F = int (*)(); const auto f = (F)TrainingExport("Nioh3Training_DarkRealmEnterNow");
    const int rc = f ? f() : -2;
    Log("Training menu: Enter Dark Realm now -> %d", rc);
    if (rc == -2) snprintf(g_msg, sizeof g_msg, "Requires a newer Training mod.");
    else if (rc == 1) { snprintf(g_msg, sizeof g_msg, "Dark Realm triggered. It ends normally unless Permanent Dark Realm is ON in Fight options."); ToastF(cGreen, 2000, "Dark Realm now."); }
    else if (rc == 0) snprintf(g_msg, sizeof g_msg, "This boss has no Dark Realm.");
    else snprintf(g_msg, sizeof g_msg, "No live boss: start the fight first.");
}
template <class Add> void PstAddBossRows(Add&& add) { if (PstAvailable()) { if (PstBossHasRealm() == 1) { if (const int dn = PstDarkNowItem()) add(dn); } add(kItPstBase + PS_BOSS_KI_DRAIN); add(kItPstBase + PS_ONE_HIT_KI); add(kItPstBase + PS_HOLD_KI_BREAK); add(kItPstBase + PS_HOLD_KI_V2); add(kItPstBase + PS_KI_FLOOR); add(kItPstBase + PS_KI_LOG); } }
int PstMasterState(const int* set, int n) {
    int on = 0, off = 0;
    for (int i = 0; i < n; ++i) { const int v = PstGet(set[i]); if (v < 0) return -1; (v ? on : off)++; }
    return !off ? 1 : !on ? 0 : 2;
}
const char* PstLabel(int what) {
    if (what >= PS_KEY_STARTUP && what <= PS_KEY_IFR) { static const char* const k[] = {"Key: Startup:", "Key: Active:", "Key: Recovery:", "Key: Unblockable:", "Key: Grab:", "Key: No hit/Pending/Empty:", "Key: Action start/Total/Stun:", "Key: Ki Pulse/Ki debt/Perfect:", "Key: I-frames:"}; return k[what - PS_KEY_STARTUP]; }
    switch (what) {  // #137544: ids past PS_KEY_IFR have their own case; k[] above holds only the 9 keys
    case PS_PLAYER_INF_SOUL: return "Infinite soul cores:";  // pc #57367
    case PS_AP_FULL: return "Arts Proficiency always full:";
    case PS_AP_HOLD: return "Arts Proficiency never ends:";
    case PS_FRAME_SIZE: return "Ring size:";
    case PS_FRAME_STYLE: return "Frame meter style:";
    case PS_FRAME_PROW: return "Player attack lane:";  // human #38180
    case PS_FRAME_IFR: return "Invincibility lane:";
    case PS_HOLD_KI_V2: return "Hold with negative Ki:";  // user #23013
    case PS_KI_FLOOR: return "Negative Ki depth:";
    case PS_KI_LOG: return "Log Ki breaks:";
    case PS_NEG_KI_METER: return "Negative Ki meter:";  // user #23400
    case PS_TIME_OF_DAY: return "Time of day:";
    case PS_WEATHER: return "Weather:";
    case PS_HOLD_KI_BREAK: return "Hold Ki break:";
    case PS_PLAYER_METER: return "Player frame meter:";
    case PS_KI_DEALT: return "Player Ki damage:";
    case PS_ONE_HIT_KI: return "One-hit Ki break:";
    case PS_FRAME_METER: return "Frame meter:";
    case PS_BOSS_SPEED: return "Boss speed:";
    case PS_PLAYER_SPEED: return "Player speed:";
    case PS_PLAYER_INF_NIN: return "Infinite ninjutsu:";
    case PS_PLAYER_INF_KI: return "Infinite Ki:";
    case PS_DMG_DEALT: return "Player damage:";
    case PS_DMG_TAKEN: return "Boss damage:";
    case PS_FRAME_SCALE: return "Meter size:";  // human #156704, same names as EngineFix menu_pages.h (fell through to 'Boss Ki drain:', #181957)
    case PS_FRAME_X: return "Position X:";
    case PS_FRAME_Y: return "Position Y:";
    case PS_BOSS_NUMBERS: return "Boss HP / Ki numbers:";  // human 2026-12-03 (past the key table)
    case PS_DARK_REALM: return "Permanent Dark Realm:";  // human #156969/#156988
    default: return "Boss Ki drain:";
    }
}
void PstValueText(int what, int v, char* buf, size_t n) {
    if (v < 0) snprintf(buf, n, "?");
    else if (what == PS_FRAME_SIZE) snprintf(buf,n,"%s",v==0?"Small":v==1?"Medium":"Large");
    else if (what == PS_FRAME_STYLE) snprintf(buf, n, "%s", v ? "Ring" : "Row");
    else if (PstIsToggle(what)) snprintf(buf, n, "%s", v ? "ON" : "OFF");
    else if (what == PS_TIME_OF_DAY) { const int m = PstTodMinutes(v); if (m < 0) snprintf(buf, n, "Stock"); else snprintf(buf, n, "%02d:%02d", m / 60, m % 60); }
    else if (what == PS_WEATHER) snprintf(buf, n, "%s", PstWeatherName(v));
    else if (what == PS_BOSS_KI_DRAIN) { if (v) snprintf(buf, n, "%d Ki / s", v); else snprintf(buf, n, "OFF"); }
    else snprintf(buf, n, "%d %%", v);
}
// A (dir 0) / Left (-1) / Right (+1). Returns true when the item was ours.
// PstChange helpers (split #164625)
static __forceinline void PstMsg(int what, int v, const char* t) {
    if (what == PS_BOSS_NUMBERS) snprintf(g_msg, sizeof g_msg, "%s", v ? "Boss HP / Ki numbers ON: each boss's HP and Ki are shown as numbers right of its bars (missions too). Shift + = toggles it. Saved." : "Boss HP / Ki numbers OFF. Saved.");
    else if (what == PS_PLAYER_INF_SOUL) snprintf(g_msg, sizeof g_msg, v ? "Infinite soul cores ON: soul-core uses are not used up, anywhere. Saved." : "Infinite soul cores OFF: normal uses. Saved.");
    else if (what == PS_FRAME_PROW || what == PS_FRAME_IFR || (what >= PS_KEY_STARTUP && what <= PS_KEY_IFR) || what == PS_FRAME_STYLE || what == PS_FRAME_SIZE) snprintf(g_msg, sizeof g_msg, "%s %s. Saved.", PstLabel(what), t);
    else if (what == PS_PLAYER_METER) snprintf(g_msg, sizeof g_msg, v ? "Player frame meter ON: show player timing in the selected Row or Ring style. Close the menu to view. Saved." : "Player frame meter OFF. Saved.");
    else if (what == PS_FRAME_METER) snprintf(g_msg, sizeof g_msg, v ? "Frame meter ON: show the first spawned boss in the selected Row or Ring style. Close the menu to view. Saved." : "Frame meter OFF. Saved.");
    else if (what == PS_PLAYER_INF_KI) snprintf(g_msg, sizeof g_msg, v ? "Infinite Ki ON: your Ki stays full against bosses the mods bring. Saved." : "Infinite Ki OFF: normal Ki. Saved.");
    else if (what == PS_KI_DEALT) snprintf(g_msg, sizeof g_msg, "Player Ki damage %s: on top of Player damage. Saved.", t);
    else if (what == PS_TIME_OF_DAY) snprintf(g_msg, sizeof g_msg, v ? "Sky time %s during gameplay. Stock restores the area time. Saved." : "Time of day Stock: the area's own time again. Saved.", t);
    else if (what == PS_WEATHER) snprintf(g_msg, sizeof g_msg, v ? "Weather %s during gameplay. Stock restores the area weather. Saved." : "Weather Stock: the area's own weather again. Saved.", t);
    else if (what == PS_DARK_REALM) snprintf(g_msg, sizeof g_msg, v ? "Dark Realm ON: bosses that have a Dark Realm stay in it the whole fight. Saved." : "Dark Realm OFF: bosses enter and leave the Dark Realm as normal. Saved.");
    else if (what == PS_HOLD_KI_BREAK) snprintf(g_msg, sizeof g_msg, v ? "Hold Ki break ON: hold broken bosses and stop attacks. Turn OFF to release; grapples or death can end the break. Boss Practice only. Saved." : "Hold Ki break OFF: a held boss recovers normally now. Boss Practice only. Saved.");
    else if (what == PS_HOLD_KI_V2) snprintf(g_msg, sizeof g_msg, v ? "Hold with negative Ki ON: use the Ki floor to hold breaks. Needs Hold Ki break ON. Experimental. Boss Practice only. Saved." : "Hold with negative Ki OFF: use the timer hold. Boss Practice only. Saved.");
    else if (what == PS_KI_FLOOR) snprintf(g_msg, sizeof g_msg, v == 100 ? "Negative Ki depth %s: normal depth for spawned bosses. Boss Practice only. Saved." : "Negative Ki depth %s of normal for spawned bosses. Experimental. Boss Practice only. Saved.", t);
    else if (what == PS_NEG_KI_METER) snprintf(g_msg, sizeof g_msg, v ? "Negative Ki meter ON: when a Training boss's Ki goes below 0, a thin red bar under its Ki bar shows how deep (close the menu). Saved." : "Negative Ki meter OFF. Saved.");
    else if (what == PS_KI_LOG) snprintf(g_msg, sizeof g_msg, v ? "Ki break log ON: Ki-break details of Training bosses are written to the Training log. Saved." : "Ki break log OFF. Saved.");
    else if (what == PS_ONE_HIT_KI) snprintf(g_msg, sizeof g_msg, v ? "One-hit Ki break ON: eligible hits empty spawned bosses' Ki. Boss Practice only. Saved." : "One-hit Ki break OFF. Boss Practice only. Saved.");
    else if (what == PS_PLAYER_INF_NIN) snprintf(g_msg, sizeof g_msg, v ? "Infinite ninjutsu ON: gauges stay full against bosses the mods bring. Saved." : "Infinite ninjutsu OFF. Saved.");
    else if (what == PS_AP_FULL) snprintf(g_msg, sizeof g_msg, v ? "Arts Proficiency always full ON: the gauge stays full in Boss Practice. Saved." : "Arts Proficiency always full OFF: the gauge drains as normal. Saved.");
    else if (what == PS_AP_HOLD) snprintf(g_msg, sizeof g_msg, v ? "Arts Proficiency never ends ON: once started, its time does not run out in Boss Practice. Saved." : "Arts Proficiency never ends OFF: normal time. Saved.");
    else if (what == PS_PLAYER_SPEED) snprintf(g_msg, sizeof g_msg, "Player animation speed %s, from your next move. Saved.", t);
    else if (what == PS_BOSS_SPEED) snprintf(g_msg, sizeof g_msg, "Boss animation speed %s, from their next move. All spawned bosses. Boss Practice only. Saved.", t);
    else if (what == PS_BOSS_KI_DRAIN) snprintf(g_msg, sizeof g_msg, v ? "Boss Ki drain %s: all spawned bosses lose Ki, stopping just above zero. Boss Practice only. Saved." : "Boss Ki drain OFF. Boss Practice only. Saved.", t);
    else snprintf(g_msg, sizeof g_msg, "%s %s: scales HP and Ki damage of hits%s. Saved.", PstLabel(what), t, what == PS_DMG_DEALT ? " you land" : " spawned bosses land");
}
bool PstChange(int item, int dir) {
    if (!IsPstItem(item)) return false;
    if (item == kItPstAllRows || item == kItPstAllKeys) {  // human #38180: set every setting of the group
        const bool rows = item == kItPstAllRows;
        const int* set = rows ? kPstRowSet : kPstKeySet; const int n = rows ? (int)(sizeof kPstRowSet / sizeof *kPstRowSet) : (int)(sizeof kPstKeySet / sizeof *kPstKeySet);
        const int st = PstMasterState(set, n);
        if (st < 0) { snprintf(g_msg, sizeof g_msg, "Requires a newer Training mod."); return true; }
        const int want = dir > 0 ? 1 : dir < 0 ? 0 : st == 1 ? 0 : 1;
        for (int i = 0; i < n; ++i) PstSet(set[i], want);
        Log("Training menu: %s -> %d (#38180)", rows ? "All frame rows" : "All key indicators", want);
        snprintf(g_msg, sizeof g_msg, rows ? "All meter lanes %s (boss, player, invincibility). Saved." : "All legend entries %s. Applies to Row and Ring styles. Saved.", want ? "ON" : "OFF");
        return true;
    }
    if (item == kItPstResetFight) { if (!dir) PstResetFight(); return true; }  // action row: Left / Right do nothing
    if (item == kItPstDarkNow) { if (!dir) PstDarkRealmNow(); return true; }  // human 2026-12-03, action row
    if (item == kItPstFreeze || item == kItPstStep) {  // user #22589
        char kf[16], ks[16]; PfzKey(0, kf, sizeof kf); PfzKey(1, ks, sizeof ks);
        const int op = item == kItPstStep ? (dir ? -9 : 2) : dir > 0 ? 1 : dir < 0 ? 0 : -1;
        if (op == -9) return true;
        const int r = PfzCall(op);
        Log("Training menu: Practice freeze op %d -> %d (#22589)", op, r);
        if (r == -1) snprintf(g_msg, sizeof g_msg, "Requires a newer Training mod with Practice freeze.");
        else if (r == -2) snprintf(g_msg, sizeof g_msg, "Freeze works in a Training session or with a Training boss alive.");
        else if (item == kItPstStep && (r & 1)) snprintf(g_msg, sizeof g_msg, "Step 1 frame requested (was +%d since the freeze). %s = step in game, hold = repeat; the meter shows it with the menu closed.", r >> 8, ks);
        else if (item == kItPstStep) snprintf(g_msg, sizeof g_msg, "Fight freezing first; press again to step 1 frame. %s = step in game.", ks);
        else snprintf(g_msg, sizeof g_msg, (r & 2) ? "Fight FROZEN (boss + you). Close the menu: %s = step 1 frame (hold = repeat), %s = resume. Auto-released on a load, boss despawn or death." : "Fight running again (%s / %s).", ks, kf);
        return true;
    }
    const int what = item - kItPstBase, cur = PstGet(what);
    if (cur < 0) { snprintf(g_msg, sizeof g_msg, what == PS_FRAME_METER ? "Requires a newer Training mod with the frame meter." : "Update the Training mod to use player and boss settings."); return true; }
    const int want = PstStep(what, cur, dir);
    if (!PstIsToggle(what) && want == cur && dir) return true;
    const int v = PstSet(what, want);
    char t[24]; PstValueText(what, v, t, sizeof t);
    Log("Training menu: Practice %s -> %d (#22389)", PstLabel(what), v);
    PstMsg(what, v, t);
    return true;
}
bool PstRowText(int item, bool sel, const char* mk, char* buf, size_t n, uint32_t* color) {
    if (!IsPstItem(item)) return false;
    if (item == kItPstAllRows || item == kItPstAllKeys) {
        const bool rows = item == kItPstAllRows;
        const int st = rows ? PstMasterState(kPstRowSet, (int)(sizeof kPstRowSet / sizeof *kPstRowSet)) : PstMasterState(kPstKeySet, (int)(sizeof kPstKeySet / sizeof *kPstKeySet));
        snprintf(buf, n, "%s %-28s %s", mk, rows ? "All meter lanes:" : "All legend entries:", st < 0 ? "?" : st == 2 ? "MIXED" : st ? "ON" : "OFF");
        *color = sel ? cWhite : st < 0 ? cDim : st == 1 ? cGray : cGreen;
        return true;
    }
    if (item == kItPstResetFight) { snprintf(buf, n, "%s Reset fight", mk); *color = sel ? cWhite : cGreen; return true; }
    if (item == kItPstDarkNow) { snprintf(buf, n, "%s Enter Dark Realm now", mk); *color = sel ? cWhite : cGreen; return true; }  // human 2026-12-03
    if (item == kItPstFreeze || item == kItPstStep) {  // user #22589
        const int r = PfzCall(3); char kf[16], ks[16]; PfzKey(0, kf, sizeof kf); PfzKey(1, ks, sizeof ks);
        if (item == kItPstFreeze) snprintf(buf, n, "%s %-22s %s (%s)", mk, "Freeze fight:", r < 0 ? "?" : (r & 1) ? "FROZEN" : (r & 2) ? "freezing..." : "OFF", kf);
        else if (r >= 0 && (r & 1)) snprintf(buf, n, "%s Step 1 frame (%s)   +%d frames", mk, ks, r >> 8);
        else snprintf(buf, n, "%s Step 1 frame (%s)", mk, ks);
        *color = sel ? cWhite : r < 0 ? cDim : (r & 1) ? cYellow : cGray;
        return true;
    }
    const int what = item - kItPstBase, v = PstGet(what);
    char t[24]; PstValueText(what, v, t, sizeof t);
    const bool changed = v >= 0 && v != PstDefault(what);
    snprintf(buf, n, PstIsToggle(what) ? "%s %-28s %s" : "%s %-28s < %s >", mk, PstLabel(what), t);
    *color = sel ? cWhite : v < 0 ? cDim : changed && !PstIsToggle(what) ? cYellow : cGray;
    return true;
}
// PstFooter's per-setting footers (the item - kItPstBase switch; the default is the boss Ki drain row).
static __forceinline const char* PstFooterSwitch(int item) {
    switch (item - kItPstBase) {
    case PS_FRAME_STYLE: return "Choose straight rows or concentric rings for the frame meter. Saved.";
    case PS_FRAME_SIZE: return "Ring size (Small, Medium, or Large) when using Ring style. Saved.";
    case PS_PLAYER_INF_KI: return "Keeps your Ki full in Boss Practice, Boss Rush, and Roguelike. Also synced with Fight options.";
    case PS_DMG_DEALT: return "Scales your HP and Ki damage in Boss Practice, Boss Rush, and Roguelike (100% = normal). Synced with Fight options.";
    case PS_KI_DEALT: return "Extra multiplier on your Ki damage in Boss Practice, Boss Rush, and Roguelike (100% = normal; stacks with Player damage).";
    case PS_ONE_HIT_KI: return "Your next eligible hit empties any Training boss's Ki bar. Skips bosses already broken or with infinite Ki.";
    case PS_TIME_OF_DAY: return "Overrides sky time during gameplay in 30-minute steps (Stock uses the area's default time). Saved.";
    case PS_WEATHER: return "Overrides gameplay weather (Stock, Clear, Overcast, Rain, Storm, or Snow). Saved.";
    case PS_HOLD_KI_BREAK: return "Freezes Training bosses in their Ki-broken state until turned OFF, grappled, or killed. Saved.";
    case PS_HOLD_KI_V2: return "Experimental: holds Ki breaks by locking Ki at the negative floor and blocking regen. Requires Hold Ki break ON.";
    case PS_KI_FLOOR: return "Scales negative Ki depth for Training bosses (100% = normal, 0% = none). Experimental.";
    case PS_NEG_KI_METER: return "Displays a red sub-bar showing negative Ki depth beneath Training bosses' Ki bars. Display only.";
    case PS_KI_LOG: return "Logs Training bosses' Ki-break data to the Training log for diagnostics. Does not affect gameplay.";
    case PS_PLAYER_INF_SOUL: return "Prevents Soul Core uses from being consumed anywhere in gameplay. Saved.";
    case PS_PLAYER_INF_NIN: return "Keeps your Ninjutsu gauges full in Boss Practice, Boss Rush, and Roguelike. Saved.";
    case PS_AP_FULL: return "Keeps your Arts Proficiency gauge permanently full in Boss Practice. Saved.";
    case PS_AP_HOLD: return "Prevents active Arts Proficiency duration from draining in Boss Practice. Saved.";
    case PS_PLAYER_SPEED: return "Scales your attack and dodge animation speed (10-300%) in Boss Practice, Boss Rush, and Roguelike. Saved.";
    case PS_PLAYER_METER: return "Shows your attack timing in the frame meter (1 cell = 1 frame at 60 fps). Saved.";
    case PS_FRAME_METER: return "Shows timing for the first spawned boss in the frame meter (1 cell = 1 frame at 60 fps). Saved.";
    default: return "Continuously drains Ki from all Training bosses, stopping just above zero. OFF disables extra drain.";
    }
}
const char* PstFooter(int item) {
    if (!IsPstItem(item)) return nullptr;
    if (item == kItPstFreeze || item == kItPstStep) {  // user #22589
        static char f[400]; char kf[16], ks[16]; PfzKey(0, kf, sizeof kf); PfzKey(1, ks, sizeof ks);
        if (item == kItPstFreeze) snprintf(f, sizeof f, "Pauses both you and the boss in Training (%s toggles, %s steps 1 frame). Releases on load or session end.", kf, ks);
        else snprintf(f, sizeof f, "Advances the frozen fight by 1 game frame (%s in game; hold to repeat). Freezes first if running.", ks);
        return f;
    }
    if (item == kItPstAllRows) return "Show or hide the boss, player, and invincibility frame-meter lanes together. Saved.";
    if (item == kItPstAllKeys) return "Show or hide all frame-meter legend entries together. Saved.";
    if (item - kItPstBase == PS_FRAME_PROW) return "Shows player attack timing lane when Player frame meter is ON. Saved.";
    if (item - kItPstBase == PS_FRAME_IFR) return "Shows a separate gold lane for player invincibility frames when Player frame meter is ON. Saved.";
    if (item - kItPstBase >= PS_KEY_STARTUP && item - kItPstBase <= PS_KEY_IFR) return "Shows or hides this frame-meter legend entry. Saved.";
    if (item == kItPstResetFight) return "Refills player and boss HP/Ki and resets everyone to their starting positions.";
    if (item == kItPstDarkNow) return "Triggers the boss's Dark Realm immediately. Enable Permanent Dark Realm in Fight options to keep it active.";
    return PstFooterSwitch(item);
}
