"""user 2026-12-23 Pick a move to repeat: move states wiring. Source checks: ActLogTick feeds every action change to MsTrChange (read
only) and saves the file from its own tick, the ini is read at load, the switch ships OFF, the exports Boss Rematch uses exist, and the
Boss moves pages filter / name / match only through move_states_menu.h (feature off = the old pages)."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
s = training_source()
root = _P(__file__).resolve().parents[2]
kb = (root / 'training/training_ki_break.h').read_text()
ms = (root / 'training/move_states_game.h').read_text()
pump = (root / 'training/training_pump.h').read_text()
ini = (root / 'Nioh3Training/Nioh3Training.ini').read_text()
rm = (root / 'boss_rematch/rematch.cpp').read_text()
menu = (root / 'boss_rematch/menu/move_states_menu.h').read_text()
i = kb.index('static __attribute__((noinline)) void ActLogTick(void) {'); body = kb[i:kb.index('\n}\n', i)]
assert 'MsTrChange(s, a, chr, g_alw[s].valid, g_alw[s].id, id,' in body and 'MsTrTick(now);' in body
assert kb.index('#include "move_states_game.h"') < i
assert 'MsTrLoadIni(ini);' in pump
assert '\nMoveStates = 0' in ini and '\nMoveStateLowHpPct = 34' in ini
assert 'GetPrivateProfileIntA("Summon", "MoveStates", 0, ini)' in ms
for e in ('Nioh3Training_MoveStatesOn', 'Nioh3Training_MoveStateInfo', 'Nioh3Training_MoveBossState', 'Nioh3Training_MoveStateMatch'):
    assert 'N3T_API int ' + e + '(' in ms, e
    if e != 'Nioh3Training_MoveBossState':
        assert '"' + e + '"' in menu, e
# reads only, writes only through the existing Dark Realm enter / boss HP set
i = ms.index('static void MsTrChange('); ch = ms[i:ms.index('\n}\n', i)]
for bad in ('DrSet(', 'BossVitalsSet', 'DarkRealmEnterNow', '66C4A8'):
    assert bad not in ch, bad
# Boss Rematch: off = nothing changes
assert 'if (!MsOn()) return true;' in menu and 'if (!MsOn()) return nullptr;' in menu
assert 'if (MsOn()) add(kItMoveState);' in rm and 'if (chr && MsOn()) add(kItMoveState);' in rm
assert 'if (!MsGroupShown(c) || !MsPass(m)) continue;' in rm and 'if (!MsPass(m)) continue;' in rm
assert 'MsMatchForRepeat(*m, msWhy, sizeof msWhy);' in rm
assert 'constexpr int kItMoveState = -37;' in menu and rm.count('= -37;') == 0
# user 2026-12-23: boss AI script column - unused moves hidden, script state for unseen moves, phase-change action on a low-HP match
assert 'o->script == MS_SCRIPT_UNUSED) return false;' in menu and 'MsScriptState(o->script)' in menu
i = ms.index('N3T_API int Nioh3Training_MoveStateMatch('); mt = ms[i:ms.index('\n}\n', i)]
assert 'BprPhaseAction(&g_mst, chr)' in mt and 'GrFn(0x66C4A8)' in mt and '__except' in mt  # user 2026-12-25: rule first, else MsPhaseAction
bpr = (root / 'shared/boss_phase_rules.h').read_text()
assert 'return t ? MsPhaseAction(t, chr) : 0;' in bpr
assert '!(br && br->noHp) && Nioh3Training_BossVitalsSet(s, BV_HP_PCT, 33)' in mt  # a not-HP-based phase (Rodrigo) never sets the HP
assert 'BprApply(&g_mst)' in ms and 'N3T_API int Nioh3Training_MovePhaseInfo(' in ms and 'N3T_API int Nioh3Training_MovePhaseStart(' in ms
print('move_states_wiring_test OK')
