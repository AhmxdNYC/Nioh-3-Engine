"""user 2026-12-25: Shift + 2 arms the boss's whole last chain; Shift + 2 again within 2 s = the chain before; later = OFF."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3] / "mod" / "training"
hk = (R / "boss_ai" / "boss_hotkeys_game.h").read_text(encoding="utf-8")
ml = (R / "moves" / "move_last.h").read_text(encoding="utf-8")
mr = (R / "moves" / "move_repeat.h").read_text(encoding="utf-8")
kb = (R / "training_ki_break.h").read_text(encoding="utf-8")
mt = (R / "moves" / "move_toggle.h").read_text(encoding="utf-8")
fails = []
def check(c, m):
    if not c: fails.append(m)
i0 = hk.index("if (rq & (1 << BHK_REPEAT))"); blk = hk[i0:hk.index("if (rq & (1 << BHK_STILL))", i0)]
check("Nioh3Training_SetRepeatChain(" in blk, "Shift + 2 arms through SetRepeatChain")
check("now - rep_t < 2000" in blk and "rep_back + 1" in blk, "a second press within 2 s steps back one chain")
check("SetRepeatLast(g_slot_chr[s], 0)" in blk, "a later press turns the repeat OFF (clears the combo too)")
check("Press again now = the one before" in blk, "toast says what was armed and how to step back")
check(blk.index("Nioh3Training_SetMoveRepeat(g_slot_chr[s], 0, 0)") < blk.index("no attack seen yet"), "with a menu move or combo running and no attack of his own yet, the key ends it")
check("MchHead(&g_ml[s].ch, act" in ml and "MchBreak(&g_ml[s].ch)" in ml, "recorder feeds the chain history")
check(re.search(r"LASTMOVE: chr %u armed %s \(his %s chain at", ml) is not None, "log line 'LASTMOVE: armed <ids> (his last chain at hh:mm:ss)'")
check("if (Nioh3Training_GetRepeatLast(chr)) MvRepArm(chr, 0, 0, 0);" in ml, "re-arm ends the old repeat / combo first")
check("g_rep_list[MV_REP_MAX][MV_CHAIN_MAX]" in mr, "repeat list holds a whole chain")
# 12-31: a combo under Stand still: the game thread hands the session boss over; his AI stays off, his slot is the slot hold's from then on
tk = kb[kb.index("static inline int MvCmbTakeHold("):]; tk = tk[:tk.index("\n}")]
check(tk.index("IhToSlotHold(") < tk.index("IhStop("), "the slot hold has him before the Idle hold lets go")
check("g_slot_ih[s] = 0" in tk and "g_slot_fight[s], 0" in tk, "his stance is the slot's own from then on")
sh = kb[kb.index("static void IhToSlotHold("):]; sh = sh[:sh.index("\n}")]
check("g_ih.owns_ai = 0" in sh and "nOff = 1" in sh, "IhStop leaves his AI off, the slot hold gives it back")
check("MvCmbTakeHold(" in mt[mt.index("static __attribute__((noinline)) void MvRepTick"):], "done on the game thread")
for f in fails: print("FAIL", f)
print("chain_repeat_wiring_test:", "%d FAILED" % len(fails) if fails else "all passed")
sys.exit(1 if fails else 0)
