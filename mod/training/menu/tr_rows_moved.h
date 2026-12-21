// tr_rows_moved.h - the Training and Player tab row texts and footers, moved verbatim from Boss Rematch (boss_rematch/rematch.cpp
// UiFillRowMove / UiFillRowBoss / UiFillRowNavTools / UiFillFooterTraining). Included by menu/tr_pages.h.
// ---- F boss and move rows (moved from boss_rematch/rematch.cpp) ----
static __forceinline void UrmSeq(UiAdd& add, const int* const& it, const int& i, const bool& sel, const char* const& mk) {
    const auto& m = kN3Moves[it[i] - kItSeqBase];
    const bool rpt = MoveRepeating(m) && RepeatIsSeq(m.chr);
    char seq[72]; SeqText(m, seq, sizeof seq);
    add(sel ? cWhite : rpt ? cYellow : cGray, sel, "%s %-44s %.24s   Repeat %s", mk, seq, MoveName(m), rpt ? "ON" : "OFF");
}
static __forceinline void UrmCat(UiAdd& add, const int* const& it, const int& i, const bool& sel, const char* const& mk) {
    const int c = kItMoveCatBase - it[i];
    int off = 0, cnt = 0;
    const N3Move* rpt = nullptr;
    if (c == kMcSeq) { cnt = SeqCount(g_uiMoveChr); for (int j = 0; j < N3_MOVE_COUNT; ++j) if (kN3Moves[j].chr == g_uiMoveChr && SeqHead(g_uiMoveChr, kN3Moves[j].id) && MoveRepeating(kN3Moves[j])) rpt = &kN3Moves[j]; }
    else cnt = MoveCatCount(g_uiMoveChr, c, &off, &rpt);
    char extra[48] = "";
    if (off > 0 && rpt) snprintf(extra, sizeof extra, ", %d OFF, repeating 0x%04X", off, rpt->id);
    else if (off > 0) snprintf(extra, sizeof extra, ", %d OFF", off);
    else if (rpt) snprintf(extra, sizeof extra, ", repeating 0x%04X", rpt->id);
    add(sel ? cWhite : rpt ? cYellow : cGray, sel, "%s %-24s %3d %s%s%s   A: open", mk, CatName(c), cnt, c == kMcSeq ? "sequence" : "move", cnt == 1 ? "" : "s", extra);
}
// one list row: it[i] is the item, sel / mk its cursor state (group headers, Reset to defaults and Staged start stay in UiFill)
// ---- UiFillRow chain parts (M12 #159740: split out of UiFillRow, same order, same text) ----
// UiFillRowBoss tail (M12m #161328: split out verbatim, same order): Sequences / move / move-category rows; false = none
static bool UiFillRowMove(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (IsSeqItem(it[i])) {  // user #14317: '0x4E5C > 0x4E60 > 0x4E61 (loops)   Repeat ON'
        UrmSeq(add, it, i, sel, mk);
    }
    else if (IsMoveItem(it[i])) {  // #14336 item 4: one 'Repeat ON / OFF' per row, 'Used ON / OFF' = the boss may pick it
        const auto& move = kN3Moves[it[i] - kItMoveBase];
        const int allowed = MoveAllowed(move);
        const bool rpt = MoveRepeating(move) && !RepeatIsSeq(move.chr);  // #14423: a sequence repeat shows on its Sequences row
        char msTxt[12] = "";  // user #13786: typical natural run time from the Training logs
        if (move.ms && !N3MoveProtected(move.id)) snprintf(msTxt, sizeof msTxt, "%u.%us", move.ms / 1000u, (move.ms % 1000u) / 100u);
        if (N3MoveProtected(move.id)) add(sel ? cWhite : cDim, sel, "%s 0x%04X  Idle / initialization (required, always used)", mk, move.id);
        else {
            // human #44361: LEFT '<N> : Anim <x.y>s' (N = running number in this group) + the player-facing id (1Hit3) and the 0x id when it fits;
            // a TAB starts the RIGHT column (EF host right-aligns it): the move type and one state marker [ON] / [OFF] / [REPEAT]. No colour
            // carries the state (the selected row is white), no 'static move / attack family' label text; the name is in the footer.
            int num = 0;
            for (int j = 0; j <= i; ++j) num += IsMoveItem(it[j]) && !N3MoveProtected(kN3Moves[it[j] - kItMoveBase].id);
            char lid[24], left[64], right[48];
            N3MoveLabelId(&move, lid, sizeof lid);
            snprintf(left, sizeof left, "%d : Anim %s", num, msTxt[0] ? msTxt : "?");
            if (lid[0]) { const size_t l = strlen(left); snprintf(left + l, sizeof left - l, "  %s", lid); }
            if (strlen(left) + 8 <= 30) { const size_t l = strlen(left); snprintf(left + l, sizeof left - l, "  0x%04X", move.id); }
            char type[32];
            MoveTypeTag(move, type, sizeof type);
            snprintf(right, sizeof right, "%s  %s", type, rpt ? "[REPEAT]" : allowed < 0 ? "[?]" : allowed ? "[ON]" : "[OFF]");
            add(sel ? cWhite : rpt ? cYellow : allowed == 0 ? cDim : cGray, sel, "%s %s\t%s", mk, left, right);
        }
    } else if (IsMoveCatItem(it[i])) {  // user #14291: 'Attacks   24 moves, 2 OFF, repeating 0x4E64   A: open'
        UrmCat(add, it, i, sel, mk);
    }
    else return false;
    return true;
}
// UiFillRow: the Training boss / move rows (user #14309 / #14291 / #14317); false = not one of these rows
static bool UiFillRowBoss(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (IsBossOpenItem(it[i])) {  // user #14309: 'Boss C: Minamoto no Yoritomo   Stand still (idle)   A: open'
        const int sl = it[i] - kItBossOpenBase, stn = SlotStance(sl);
        add(sel ? cWhite : stn == 0 ? cGreen : stn >= 1 ? cYellow : cGray, sel, "%s Boss %c: %.40s   %s   A: open", mk, 'A' + sl, SlotBossName(SlotChr(sl)), StanceName(stn));
    } else if (it[i] == kItSumAnother) {
        const int fs = FreeSlot();
        add(sel ? cWhite : cGray, sel, "%s Add a boss (slot %c)   A: choose", mk, fs >= 0 ? 'A' + fs : '?');
    } else if (it[i] == kItStanceTimer) {  // user #14313
        int toIdle = 0; const int left = StanceTimerLeft(&toIdle);
        if (left > 0) add(sel ? cWhite : cYellow, sel, "%s Switching every boss to %s in %d.%d s   A: cancel", mk, toIdle ? "Stand still" : "Fight (CPU)", left / 1000, (left % 1000) / 100);
        else add(sel ? cWhite : cGray, sel, "%s Switch every boss to %s after: %2d s   Left / Right 1-10 s, A: start", mk, StanceTimerTarget() ? "Stand still" : "Fight (CPU)", g_stSec);
    } else if (it[i] == kItBossStance) {
        const int stn = SlotStance(g_bossSlot);
        add(sel ? cWhite : stn == 0 ? cGreen : stn >= 1 ? cYellow : cDim, sel, "%s Behavior: %s   Left: fight / Right: wait", mk, StanceName(stn));
    } else if (it[i] == kItBossAggro) {
        const int v = BossAggroGet();
        const char* need = nullptr;  // 2.0.28: aggro is Training's own code again: nothing else to load
        add(sel ? cWhite : v < 0 || need ? cDim : cGray, sel, "%s Follow and target me: %s   A / Left / Right%s%s", mk, need || v < 0 ? "?" : v ? "ON" : "OFF", need ? "   " : "", need ? need : "");
    } else if (it[i] == kItBossLast) {  // human #68578: 'Repeat last move: Last move (0x4E21 Overhead slash)   A / Left / Right'
        const uint32_t lchr = MoveBoss(); uint32_t ids[3] = {0};
        const int have = LastMovesGet(lchr, ids, 3), v = RepeatLastGet(lchr);
        static const char* kLm[] = {"Off", "Last move", "Last 2 moves", "Last 3 moves"};
        char lcap[96];
        if (!have) snprintf(lcap, sizeof lcap, "(no attack seen yet)");
        else if (v >= 2) snprintf(lcap, sizeof lcap, "(%s ... %s)", LastMoveText(lchr, ids[v - 1]), LastMoveText(lchr, ids[0]));
        else snprintf(lcap, sizeof lcap, "(last: %s)", LastMoveText(lchr, ids[0]));
        add(sel ? cWhite : v ? cYellow : have ? cGray : cDim, sel, "%s Repeat last move: %-12s %.60s   A / Left / Right", mk, kLm[v < 0 ? 0 : v > 3 ? 3 : v], lcap);
    } else if (it[i] == kItRepFlow) {  // human #122193
        const int v = RepFlowGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s Between repeated moves: %s   A / Left / Right", mk, v < 0 ? "?" : v ? "Flow (chain like the boss)" : "Pause (back to idle)");
    } else if (it[i] == kItBossGap) {
        const int v = BossGapGet();
        char val[24];
        if (v < 0) snprintf(val, sizeof val, "?"); else snprintf(val, sizeof val, "%d.%02d s", v / 1000, (v % 1000) / 10);
        add(sel ? cWhite : v < 0 ? cDim : cYellow, sel, "%s Repeat delay: %-7s   Left / Right", mk, val);
    } else if (it[i] == kItBossReset) add(sel ? cWhite : cGray, sel, "%s Reset boss position   A: apply", mk);
    else if (it[i] == kItBossRemove) add(sel ? cWhite : cGray, sel, "%s Remove this boss   press A", mk);
    else return UiFillRowMove(add, it, i, sel, mk);
    return true;
}
// ---- G tool rows (moved from boss_rematch/rematch.cpp) ----
static bool UiFillRowNavTools(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] == kItSumPassive) {
        const int v = SumPassiveGet();
        char val[24];
        if (v < 0) snprintf(val, sizeof(val), "?");
        else snprintf(val, sizeof(val), "%d s", v / 1000);
        add(sel ? cWhite : v < 0 ? cDim : cYellow, sel, "%s Wait before attacking: %-5s  Left / Right", mk, val);
    }
    else if (it[i] == kItSumSlot)
        add(sel ? cWhite : cGray, sel, "%s Summon into: Boss %c (now: %.20s)", mk, 'A' + g_sumSlot, SlotBossName(SlotChr(g_sumSlot)));
    else if (it[i] == kItIdleHold) {
        const int hold = IdleHoldStatus();
        add(sel ? cWhite : hold == 2 ? cGreen : hold ? cYellow : cGray, sel,
            "%s Boss stance: %s   A / Left fight / Right stand still", mk,  // user #13529: no 'CPU' / 'IDLE' jargon
            hold == 2 ? (RepeatingMove() ? "Stand still + drill" : "Stand still (idle)") : hold == 1 ? "Stand still (getting ready)" : hold < 0 ? "Fight normally (stand still failed)" : "Fight normally");
    }
    else if (it[i] == kItRepNow) {  // user #13293 / #13618: names the move and says what the boss does with it
        const N3Move* m = RepeatingMove();
        char what[96];
        if (m) RepeatWhat(*m, what, sizeof what);
        if (m) add(sel ? cWhite : cYellow, sel, "%s Repeating move: 0x%04X %.24s   %s", mk, m->id, MoveName(*m), what);
        else add(sel ? cWhite : cGray, sel, "%s Repeating move: none   A on a move starts a repeat", mk);
    }
    else if (it[i] == kItRepSel) {  // user #13618: explicit row, A repeats the move shown (no guessing Right)
        const N3Move* m = RepeatCandidate();
        if (m) add(sel ? cWhite : cGreen, sel, "%s Repeat selected move: 0x%04X %.36s   press A", mk, m->id, MoveName(*m));
        else add(sel ? cWhite : cDim, sel, "%s Repeat selected move: none   choose a move first", mk);
    }
    else if (it[i] == kItAggro) {  // user #13787
        const int v = AggroGet();
        const char* need = nullptr;  // 2.0.28: aggro is Training's own code again: nothing else to load
        add(sel ? cWhite : v < 0 || need ? cDim : cGray, sel, "%s Follow and target me: %s   A / Left / Right%s%s", mk, need || v < 0 ? "?" : v ? "ON" : "OFF", need ? "   " : "", need ? need : "");
    }
    else if (it[i] == kItCantDie) {  // user #14150
        const int v = CantDieGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s Infinite health: %s   A / Left / Right", mk, CantDieName(v));
    }
    else if (it[i] == kItAiMaster) {  // AI overhaul
        const int v = AiMasterGet();
        add(sel ? cWhite : v < 0 ? cDim : v ? cGreen : cGray, sel, "%s Enemy AI overhaul: %s   A / Left / Right", mk, v < 0 ? "?" : v ? "ON" : "OFF (stock)");
    }
    else if (it[i] == kItBif) {  // human 2026-12-15
        const int v = BifGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s Beyond Infinity timing: %s   A / Left / Right", mk, v < 0 ? "?" : v ? "ON" : "OFF");
    }
    else if (it[i] == kItKp) {  // human 2026-12-15
        const int v = KptGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s Ki Pulse timing: %s   A / Left / Right", mk, v < 0 ? "?" : v ? "ON" : "OFF");
    }
    else if (it[i] == kItCwFloor) {  // human 2026-12-18
        const int r = CwReached();
        char val[96];
        if (g_cwFloor <= 20) snprintf(val, sizeof val, "%d (Floor Boss %s)", g_cwFloor, CwWho(g_cwFloor, 6));
        else snprintf(val, sizeof val, "%d (Depths)", g_cwFloor);
        add(sel ? cWhite : cGray, sel, "%s Carnage floor: %s%s   Left / Right, A = +10", mk, val, r >= 0 && g_cwFloor > r ? "  [above your reached floor]" : "");
    }
    else if (it[i] == kItCwLayout) {  // human 2026-12-18
        if (g_cwLayout) add(sel ? cWhite : cGray, sel, "%s Depths layout: floor %d's (Floor Boss %s)   Left / Right", mk, g_cwLayout, CwWho(g_cwLayout, 6));
        else add(sel ? cWhite : cGray, sel, "%s Depths layout: random (the game's pick)   Left / Right", mk);
    }
    else if (it[i] == kItCwGo) {  // human 2026-12-18
        const int lay = g_cwFloor <= 20 ? g_cwFloor : g_cwLayout;
        const char* who = g_cwTarget && lay ? CwWho(lay, g_cwTarget) : "";
        add(sel ? cWhite : cGray, sel, "%s Carnage start: %s%s%s   Left / Right, A = go", mk, CwTargetName(g_cwTarget), who[0] ? " - " : "", who);
    }
    else if (it[i] == kItSop) {  // human 2026-12-17
        int o[6] = {0, -1, 0, 0, -1, -1};
        const int ok = SopInfo(o) > 0;
        char val[96];
        if (!ok) snprintf(val, sizeof val, "?");
        else if (!o[0]) snprintf(val, sizeof val, "no Stone in use");
        else if (o[4] < 0) snprintf(val, sizeof val, "OFF (%s Stone +%d, game's own)", SopStoneName(o[1]), o[2]);
        else snprintf(val, sizeof val, "+%d %s Stone (max +%d)", o[4], SopStoneName(o[1]), o[5]);
        add(sel ? cWhite : !ok || !o[0] ? cDim : cGray, sel, "%s Stone of Penance: %s   A / Left / Right", mk, val);
    }
    else if (it[i] == kItResetPos) add(sel ? cWhite : cGray, sel, "%s Reset boss position   press A", mk);  // user #13787
    else if (it[i] == kItShowTw) {  // user #13786
        int tw = 0;
        for (int j = 0; j < N3_MOVE_COUNT; ++j) if (kN3Moves[j].chr == g_uiMoveChr && N3MoveTwitch(&kN3Moves[j])) ++tw;
        add(sel ? cWhite : cGray, sel, "%s Show non-attack moves: %s (%d)   A / Left / Right", mk, g_showTwitch ? "ON" : "OFF", tw);
    }
    else if (it[i] == kItRepGap) {
        const int v = RepGapGet();
        char val[24];
        if (v < 0) snprintf(val, sizeof(val), "?");
        else snprintf(val, sizeof(val), "%d.%02d s", v / 1000, (v % 1000) / 10);
        add(sel ? cWhite : v < 0 ? cDim : cYellow, sel, "%s Repeat delay: %-7s   Left / Right", mk, val);
    }
    else return false;
    return true;
}
// ---- H footers (moved from boss_rematch/rematch.cpp) ----
static bool UiFillFooterTraining(char* footer, size_t nf, int item) {
    if (IsMoveItem(item)) {
        using StatusFn = int (*)();
        const auto status = (StatusFn)TrainingExport("Nioh3Training_GetMoveHookStatus");
        const int hook = status ? status() : 0;
        const int allowed = MoveAllowed(kN3Moves[item - kItMoveBase]);
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : hook < 0 ? "Move hooks unavailable: OFF switches cannot veto actions and repeat works only in Stand still." :
            !hook && allowed == 0 ? "Saved OFF; activation is pending until the game resumes. A: repeat this move." :
            g_uiPages.page == uMoveCat && g_moveCat == kMcKiBreak ?  // user #14291
            "A toggles repeat; Left blocks; Right allows. Seen live means observed during a Ki break; other entries are related animations." :
            "A toggles repeat (one per boss). Left blocks the move; Right allows it. Saved by boss type. (?) means the name is unverified.");
    } else if (IsMoveCatItem(item)) {  // user #14291
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : kItMoveCatBase - item == kMcSeq ? "Linked move chains. Open the group, then press A to repeat a chain." : N3MoveCatHelp(kItMoveCatBase - item));
    } else if (item == kItIdleHold) {
        const int hold = IdleHoldStatus();
        snprintf(footer, nf, "%s", hold < 0 ? "The boss could not be made to stand still (it was busy). Right tries again once it settles." :
            g_msg[0] ? g_msg : hold == 2 && DrillState() == 2 ? "Stand still + drill: the boss AI is on for the drill (forced moves did not play), it only uses the repeating move. Left: fight normally." :
            hold == 2 && RepeatingMove() ? "Stand still + drill: the boss waits and does only the repeating move, once every gap. Left: fight normally (own attacks)." :
            hold == 2 ? "Stand still: the boss waits and does not attack (hits still make it flinch). Pick a move to repeat below for a drill. Left: fight normally." :
            hold == 1 ? "Getting the boss to stand still at its next safe moment (its current move may finish). Left: fight normally." :
            "Fight normally: the boss uses its own attacks. Right: stand still (Training starts like that). A repeating move is used whenever it attacks.");
    } else if (item == kItRepGap) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "How long the boss waits after each repeat of its repeating move before doing it again. Left / Right 0.25 s. Applies now, saved.");
    } else if (item == kItShowTw) {  // user #13786
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "OFF: only real attacks / wind-ups are listed. ON: also twitches (short state changes, ~0.05-0.15 s when forced), combo links and steps. Kinds come from Training logs.");
    } else if (item == kItAggro) {  // user #13787
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "ON: the boss keeps you as its target and walks up to you, then does the repeating move at you. Works in both stances (Stand still: it walks up when you are out of range (5 m), then drills). Saved.");
    } else if (item == kItCantDie) {  // user #14150
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Training and Boss Matches: ON refills your health. CAN'T DIE: hits take HP but you never die (Shift + 9). OFF allows damage; Training and arena Boss Matches retry in place after defeat. Saved.");
    } else if (item == kItAiMaster) {  // AI overhaul
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "On: all enemy AI changes and extra spawns run (group attack turns, punishes, flanking, boss deflect, extra enemies, elite camps, Ki regen, second wind). Off: stock game, no extra spawns. Applies at once; enemies already added stay until you reload or rest. Offline play. Saved.");
    } else if (item == kItBif) {  // human 2026-12-15
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "ON: a panel for Beyond Infinity (fists): one bar per timed press. Your press is marked on it (green = good, red = bad, early / late), the dark green zone is the window you have found so far (it is remembered) and the grey tick is where the next part starts. Pad presses need Controller features ON. OFF by default. Saved.");
    } else if (item == kItCwFloor || item == kItCwLayout || item == kItCwGo) {  // human 2026-12-18
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : item == kItCwLayout ? "Depths floors (21-100) use the 5 Commanders and the Floor Boss of one floor 1-20. Random = the game's pick; or pick the floor whose bosses you want."
                 : "Starts Battlefield of Carnage at any floor (Depths 21-100 too), the game's own way: at the start of the floor, straight at Commander 1-5, or at the Floor Boss. Offline, outside fights. A win counts as normal.");
    } else if (item == kItSop) {  // human 2026-12-17; effect line first (HP / Ki / damage of the picked +value, the game's own table)
        char eff[400];
        SopEffectLine(eff, sizeof eff);
        if (eff[0]) snprintf(footer, nf, "%s Changing it restarts Penitence; enemies change when they respawn.", eff);  // footer holds 240 chars
        else snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Keeps the Stone of Penance you have in use at the +value you pick here, one pick per Stone (Shogun's 0-5, Enlightened 0-7, Nioh's 0-9). Any +value up to that Stone's max, also above the highest you have offered it at. Changing it restarts Penitence, as at a shrine. Needs a Stone in use. OFF by default. Saved.");
    } else if (item == kItKp) {  // human 2026-12-15
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "ON: a panel for the Ki Pulse. After an attack a line runs across the bar while the Ki Pulse window is open; pulse as it reaches the green part (the game's perfect window). Shows where your last 10 pulses landed, early by how many ms, and your perfect rate. Reads the game, any controller. Shows on OBS. OFF by default. Saved.");
    } else if (item == kItResetPos) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "A: puts the boss back where it first appeared in this Training session (summoned bosses: where they appeared), facing you.");
    } else if (item == kItRepNow) {  // user #13293
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "The move the boss repeats. Stand still: it waits and does only this move every gap (drill). Fight normally: it uses this move whenever it attacks. A stops.");
    } else if (item == kItRepSel) {  // user #13618
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "A: the boss repeats the move shown. Or press A on any move inside a group.");
    } else if (item == kItDespawnAll) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Removes every boss you summoned (all letters) and their health bars.");
    } else if (item == kItMovesA || item == kItMovesB) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Move switches for the boss in this slot. Each boss keeps its own list. A opens, B returns.");
    } else if (item >= kItSummonA && item < kItSummonRosterEnd) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Add this boss beside you in the next free slot. During Training it waits; otherwise it fights normally. A: summon.");
    } else if (item == kItSumPassive) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Seconds a summoned boss waits (AI off) before it attacks. 0 = at once. Left / Right 1 s. Applies to the next summon, saved.");
    } else if (item == kItSumSlot) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Old slot picker (not shown any more): summoned bosses take the next free letter.");
    }
    else return false;
    return true;
}
