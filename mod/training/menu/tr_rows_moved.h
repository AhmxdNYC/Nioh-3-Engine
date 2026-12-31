// tr_rows_moved.h - the Training and Player tab row texts and footers, moved verbatim from Boss Rematch (bossrush/one/rematch.cpp
// UiFillRowMove / UiFillRowBoss / UiFillRowNavTools / UiFillFooterTraining). Included by menu/tr_pages.h.
// ---- F boss and move rows (moved from bossrush/one/rematch.cpp) ----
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
    if (c == kMcSeq) { cnt = SeqCount(g_uiMoveChr) + ComboCount(g_uiMoveChr); if (*RepeatComboName(g_uiMoveChr)) rpt = ComboHeadMove(g_uiMoveChr); for (int j = 0; j < N3_MOVE_COUNT; ++j) if (kN3Moves[j].chr == g_uiMoveChr && SeqHead(g_uiMoveChr, kN3Moves[j].id) && MoveRepeating(kN3Moves[j])) rpt = &kN3Moves[j]; }
    else cnt = MoveCatCount(g_uiMoveChr, c, &off, &rpt);
    char extra[48] = "";
    if (off > 0 && rpt) snprintf(extra, sizeof extra, ", %d OFF, repeating 0x%04X", off, rpt->id);
    else if (off > 0) snprintf(extra, sizeof extra, ", %d OFF", off);
    else if (rpt) snprintf(extra, sizeof extra, ", repeating 0x%04X", rpt->id);
    add(sel ? cWhite : rpt ? cYellow : cGray, sel, "%s %-24s %3d %s%s%s   >", mk, CatName(c), cnt, c == kMcSeq ? "sequence" : "move", cnt == 1 ? "" : "s", extra);
}
// one list row: it[i] is the item, sel / mk its cursor state (group headers, the reset row and Staged start stay in UiFill)
// ---- UiFillRow chain parts (M12 #159740: split out of UiFillRow, same order, same text) ----
// UiFillRowBoss tail (M12m #161328: split out verbatim, same order): Sequences / move / move-category rows; false = none
static bool UiFillRowMove(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (IsSeqItem(it[i])) {  // user #14317: '0x4E5C > 0x4E60 > 0x4E61 (loops)   Repeat ON'
        UrmSeq(add, it, i, sel, mk);
    }
    else if (IsMoveItem(it[i])) {  // #14336 item 4: one 'Repeat ON / OFF' per row, 'Used ON / OFF' = the boss may pick it
        const auto& move = kN3Moves[it[i] - kItMoveBase];
        const int allowed = MoveAllowed(move);
        const bool rpt = MoveRepeating(move) && RepeatIsOne(move.chr);  // #14423: a sequence repeat shows on its Sequences row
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
    if (IsBossOpenItem(it[i])) {  // user #14309: 'Boss C: Minamoto no Yoritomo   Stand still (idle)   >'
        const int sl = it[i] - kItBossOpenBase, stn = SlotStance(sl);
        add(sel ? cWhite : stn == 0 ? cGreen : stn >= 1 ? cYellow : cGray, sel, "%s Boss %c: %.40s   %s   >", mk, 'A' + sl, SlotBossName(SlotChr(sl)), StanceName(stn));
    } else if (it[i] == kItSumAnother) {
        const int fs = FreeSlot();
        add(sel ? cWhite : cGray, sel, "%s Add Extra Boss (slot %c)   >", mk, fs >= 0 ? 'A' + fs : '?');
    } else if (it[i] == kItStanceTimer) {  // user #14313
        int toIdle = 0; const int left = StanceTimerLeft(&toIdle);
        if (left > 0) add(sel ? cWhite : cYellow, sel, "%s Switching all bosses to %s in %d.%d s", mk, toIdle ? "Stand still" : "Fight (CPU)", left / 1000, (left % 1000) / 100);
        else add(sel ? cWhite : cGray, sel, "%s Switch all bosses to %s after: < %d s >", mk, StanceTimerTarget() ? "Stand still" : "Fight (CPU)", g_stSec);
    } else if (it[i] == kItBossStance) {
        const int stn = SlotStance(g_bossSlot);
        add(sel ? cWhite : stn == 0 ? cGreen : stn >= 1 ? cYellow : cDim, sel, "%s Behavior: < %s >", mk, StanceName(stn));
    } else if (it[i] == kItBossAggro) {
        const int v = BossAggroGet();
        const char* need = nullptr;  // 2.0.28: aggro is Training's own code again: nothing else to load
        add(sel ? cWhite : v < 0 || need ? cDim : cGray, sel, "%s Follow and target me: %s%s%s", mk, need || v < 0 ? "?" : v ? "ON" : "OFF", need ? "   " : "", need ? need : "");
    } else if (it[i] == kItBossLast) {  // human #68578
        const uint32_t lchr = MoveBoss(); uint32_t ids[3] = {0};
        const int have = LastMovesGet(lchr, ids, 3), v = RepeatLastGet(lchr);
        static const char* kLm[] = {"Off", "Last move", "Last 2 moves", "Last 3 moves"};
        char lcap[96];
        if (!have) snprintf(lcap, sizeof lcap, "(no attack seen yet)");
        else if (v >= 2) snprintf(lcap, sizeof lcap, "(%s ... %s)", LastMoveText(lchr, ids[v - 1]), LastMoveText(lchr, ids[0]));
        else snprintf(lcap, sizeof lcap, "(last: %s)", LastMoveText(lchr, ids[0]));
        add(sel ? cWhite : v ? cYellow : have ? cGray : cDim, sel, "%s Repeat Recent Moves: < %s > %.60s", mk, kLm[v < 0 ? 0 : v > 3 ? 3 : v], lcap);
    } else if (it[i] == kItRepFlow) {  // human #122193
        const int v = RepFlowGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s Repeat Chaining: < %s >", mk, v < 0 ? "?" : v ? "Flow (chain combos)" : "Pause (back to idle)");
    } else if (it[i] == kItBossGap) {
        const int v = BossGapGet();
        char val[24];
        if (v < 0) snprintf(val, sizeof val, "?"); else snprintf(val, sizeof val, "%d.%02d s", v / 1000, (v % 1000) / 10);
        add(sel ? cWhite : v < 0 ? cDim : cYellow, sel, "%s Delay Between Repeats: < %s >", mk, val);
    } else if (it[i] == kItBossReset) add(sel ? cWhite : cGray, sel, "%s Reset boss position", mk);
    else if (it[i] == kItBossRemove) add(sel ? cWhite : cGray, sel, "%s Remove this boss", mk);
    else return UiFillRowMove(add, it, i, sel, mk);
    return true;
}
// ---- G tool rows (moved from bossrush/one/rematch.cpp) ----
static bool UiFillRowNavTools(UiAdd& add, const int* it, int i, bool sel, const char* mk) {
    if (it[i] == kItSumPassive) {
        const int v = SumPassiveGet();
        char val[24];
        if (v < 0) snprintf(val, sizeof(val), "?");
        else snprintf(val, sizeof(val), "%d s", v / 1000);
        add(sel ? cWhite : v < 0 ? cDim : cYellow, sel, "%s Wait before attacking: < %s >", mk, val);
    }
    else if (it[i] == kItSumSlot)
        add(sel ? cWhite : cGray, sel, "%s Summon into: Boss %c (now: %.20s)", mk, 'A' + g_sumSlot, SlotBossName(SlotChr(g_sumSlot)));
    else if (it[i] == kItIdleHold) {
        const int hold = IdleHoldStatus();
        add(sel ? cWhite : hold == 2 ? cGreen : hold ? cYellow : cGray, sel,
            "%s Boss stance: < %s >", mk,  // user #13529: no 'CPU' / 'IDLE' jargon
            hold == 2 ? (RepeatingMove() ? "Stand still + drill" : "Stand still (idle)") : hold == 1 ? "Stand still (getting ready)" : hold < 0 ? "Fight normally (stand still failed)" : "Fight normally");
    }
    else if (it[i] == kItRepNow) {  // user #13293 / #13618: names the move and says what the boss does with it
        const N3Move* m = RepeatingMove();
        char what[96];
        if (m) RepeatWhat(*m, what, sizeof what);
        if (m) add(sel ? cWhite : cYellow, sel, "%s Repeating move: 0x%04X %.24s   %s", mk, m->id, MoveName(*m), what);
        else add(sel ? cWhite : cGray, sel, "%s Repeating move: none", mk);
    }
    else if (it[i] == kItRepSel) {  // user #13618: explicit row, A repeats the move shown (no guessing Right)
        const N3Move* m = RepeatCandidate();
        if (m) add(sel ? cWhite : cGreen, sel, "%s Repeat selected move: 0x%04X %.36s", mk, m->id, MoveName(*m));
        else add(sel ? cWhite : cDim, sel, "%s Repeat selected move: none", mk);
    }
    else if (it[i] == kItAggro) {  // user #13787
        const int v = AggroGet();
        const char* need = nullptr;  // 2.0.28: aggro is Training's own code again: nothing else to load
        add(sel ? cWhite : v < 0 || need ? cDim : cGray, sel, "%s Follow and target me: %s%s%s", mk, need || v < 0 ? "?" : v ? "ON" : "OFF", need ? "   " : "", need ? need : "");
    }
    else if (it[i] == kItCantDie) {  // user #14150
        const int v = CantDieGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s %-28s < %s >", mk, "Infinite health:", CantDieName(v));
    }
    else if (it[i] == kItBif) {  // human 2026-12-15
        const int v = BifGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s %-28s %s", mk, "Beyond Infinity timing:", v < 0 ? "?" : v ? "ON" : "OFF");
    }
    else if (it[i] == kItKp) {  // human 2026-12-15
        const int v = KptGet();
        add(sel ? cWhite : v < 0 ? cDim : cGray, sel, "%s %-28s %s", mk, "Ki Pulse timing:", v < 0 ? "?" : v ? "ON" : "OFF");
    }
    else if (it[i] == kItSop) {  // human 2026-12-17
        int o[6] = {0, -1, 0, 0, -1, -1};
        const int ok = SopInfo(o) > 0;
        char val[96];
        if (!ok) snprintf(val, sizeof val, "?");
        else if (!o[0]) snprintf(val, sizeof val, "no Stone in use");
        else if (o[4] < 0) snprintf(val, sizeof val, "OFF (%s Stone +%d, game's own)", SopStoneName(o[1]), o[2]);
        else snprintf(val, sizeof val, "+%d %s Stone (max +%d)", o[4], SopStoneName(o[1]), o[5]);
        add(sel ? cWhite : !ok || !o[0] ? cDim : cGray, sel, "%s %-28s < %s >", mk, "Stone of Penance:", val);
    }
    else if (it[i] == kItUnlockSkills) {
        int nNew = 0, nHave = 0;
        const int st = UnlockSkillsStatus(&nNew, &nHave);
        char val[64];
        if (st == 1) snprintf(val, sizeof val, "   (unlocking...)");
        else if (st == 2) snprintf(val, sizeof val, "   (DONE: +%d new, %d had)", nNew, nHave);
        else if (st == -1) snprintf(val, sizeof val, "   (load into gameplay first)");
        else val[0] = 0;
        add(sel ? cWhite : st == 2 ? cGreen : cYellow, sel, "%s Unlock all Martial Arts & Ninjutsu%s", mk, val);
    }
    else if (it[i] == kItResetPos) add(sel ? cWhite : cGray, sel, "%s Reset boss position", mk);  // user #13787
    else if (it[i] == kItShowTw) {  // user #13786
        int tw = 0;
        for (int j = 0; j < N3_MOVE_COUNT; ++j) if (kN3Moves[j].chr == g_uiMoveChr && N3MoveTwitch(&kN3Moves[j])) ++tw;
        add(sel ? cWhite : cGray, sel, "%s Show non-attack moves: %s (%d)", mk, g_showTwitch ? "ON" : "OFF", tw);
    }
    else if (it[i] == kItRepGap) {
        const int v = RepGapGet();
        char val[24];
        if (v < 0) snprintf(val, sizeof(val), "?");
        else snprintf(val, sizeof(val), "%d.%02d s", v / 1000, (v % 1000) / 10);
        add(sel ? cWhite : v < 0 ? cDim : cYellow, sel, "%s Delay Between Repeats: < %s >", mk, val);
    }
    else return false;
    return true;
}
// ---- H footers (moved from bossrush/one/rematch.cpp) ----
static bool UiFillFooterTraining(char* footer, size_t nf, int item) {
    if (IsMoveItem(item)) {
        using StatusFn = int (*)();
        const auto status = (StatusFn)TrainingExport("Nioh3Training_GetMoveHookStatus");
        const int hook = status ? status() : 0;
        const int allowed = MoveAllowed(kN3Moves[item - kItMoveBase]);
        if (!g_msg[0] && hook >= 0 && (hook || allowed) && !(g_uiPages.page == uMoveCat && g_moveCat == kMcKiBreak)) return false;  // the move itself: FooterPages
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : hook < 0 ? "Move hooks unavailable: OFF switches cannot veto actions and repeat works only in Stand still." :
            !hook && allowed == 0 ? "Saved OFF; activation is pending until the game resumes. A: repeat this move." :
            "A toggles repeat; Left blocks; Right allows. Seen live means observed during a Ki break; other entries are related animations.");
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
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Pause after each repeated move before the boss performs it again (0.25 s steps). Saved.");
    } else if (item == kItShowTw) {  // user #13786
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "OFF lists only real attacks and wind-ups. ON also includes short transitions, combo links, and steps.");
    } else if (item == kItAggro) {  // user #13787
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Boss keeps you targeted and walks within 5 m before repeating moves. Saved.");
    } else if (item == kItCantDie) {  // user #14150
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "ON blocks all HP loss; Can't die lets you take hits without dying (Shift+9). Saved.");
    } else if (item == kItBif) {  // human 2026-12-15
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Displays a live timing bar for fists' Beyond Infinity, highlighting your hit window and early/late presses. Saved.");
    } else if (item == kItSop) {  // human 2026-12-17; effect line first (HP / Ki / damage of the picked +value, the game's own table)
        char eff[400];
        SopEffectLine(eff, sizeof eff);
        if (eff[0]) snprintf(footer, nf, "%s Changing it restarts Penitence; enemies update when they respawn.", eff);  // footer holds 240 chars
        else snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Overrides your active Stone of Penance level up to its max (0-5 Shogun, 0-7 Enlightened, 0-9 Nioh). Requires an active Stone. Saved.");
    } else if (item == kItUnlockSkills) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Unlocks all Martial Arts and Ninjutsu at 0 Skill Points spent. Select twice to confirm.");
    } else if (item == kItKp) {  // human 2026-12-15
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Displays a live Ki Pulse timing bar showing the perfect window and your last 10 pulses. Saved.");
    } else if (item == kItResetPos) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Teleports the boss back to its spawn point, facing you.");
    } else if (item == kItRepNow) {  // user #13293
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Currently repeating move. Select to stop repeating.");
    } else if (item == kItRepSel) {  // user #13618
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Starts repeating the selected move.");
    } else if (item == kItDespawnAll) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Removes all summoned bosses and their health bars.");
    } else if (item == kItMovesA || item == kItMovesB) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Move toggles and repeats for this boss slot.");
    } else if (item >= kItSummonA && item < kItSummonRosterEnd) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Summons this boss beside you in the next free slot. Starts standing still with infinite HP until changed.");
    } else if (item == kItSumPassive) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Seconds a summoned boss waits before attacking (0 = immediate). Saved.");
    } else if (item == kItSumSlot) {
        snprintf(footer, nf, "%s", g_msg[0] ? g_msg : "Legacy slot picker; summoned bosses now use the next free slot automatically.");
    }
    else return false;
    return true;
}
