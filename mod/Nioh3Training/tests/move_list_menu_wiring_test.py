"""user 2026-12-23 v2: the Shift + M Move list is a Boss Rematch mod menu page (menu keys, menu pause). Source checks on the Boss
Rematch side: page / item ids unused elsewhere, opened by the UI worker, Left / Right = state page, A = the Boss moves repeat path (closes
the menu once armed), B / Esc closes (base page), exports for Nioh3Training."""
from pathlib import Path as _P
import re
root = _P(__file__).resolve().parents[2]
rm = (root / 'boss_rematch/rematch.cpp').read_text(encoding='utf-8')
mh = (root / 'boss_rematch/menu/move_list_menu.h').read_text(encoding='utf-8')
ui = (root / 'boss_rematch/ui.cpp').read_text(encoding='utf-8')
ad = (root / 'boss_rematch/common/addon.h').read_text(encoding='utf-8')
sh = (root / 'shared/move_list_menu.h').read_text(encoding='utf-8')
assert 'constexpr int uMoveList = 925, kItMlState = -38;' in mh
allsrc = rm + ''.join(p.read_text(encoding='utf-8', errors='ignore') for p in (root / 'boss_rematch').rglob('*.h') if p.name != 'move_list_menu.h')
assert not re.search(r'=\s*925\b', allsrc) and not re.search(r'kIt\w*\s*=\s*-38\b', allsrc)
assert rm.index('#include "menu/move_states_menu.h"') < rm.index('#include "menu/move_list_menu.h"')
# items: state row, catalogue moves of the page, Back
i = rm.index('if (g_uiPages.page == uMoveList) {  // user 2026-12-23 v2'); it = rm[i:rm.index('return n;', i)]
assert 'add(kItMlState);' in it and 'add(kItMoveBase + g_mlIdx[g_mlPage][r]);' in it and 'add(kItBack);' in it
# Left / Right on any row -> state page
assert 'if (g_uiPages.page == uMoveList && (dir || item == kItMlState)) { if (item != kItBack) MlStep(dir ? dir : 1); return; }' in rm
# A on a move: MoveToggle (state match + repeat), then close once armed
i = rm.index('if (item == kItMlState) { MlStep(1); return false; }'); a = rm[i:i + 600]
assert a.index('MoveToggle(item, 0);') < a.index('MoveRepeating(kN3Moves[item - kItMoveBase])') and 'return true; }' in a
i = rm.index('void MoveToggle(int item, int dir) {'); mt = rm[i:rm.index('\n}\n', i)]
assert 'RepeatArm(&move' in mt
assert 'MsMatchForRepeat(*m, msWhy' in rm  # Dark Realm / low-HP state first (unchanged path)
# opened as a base page: UiBack has no parent -> the menu closes (B / Esc)
i = mh.index('static void MlOpenPage(int page) {'); op = mh[i:mh.index('\n}\n', i)]
assert 'UiOpen();' in op and 'g_uiPages.page = uMoveList;' in op and 'Enter(' not in op and 'SetMoveSlot(-1);' in op
# the UI worker opens it (hosted and standalone loops both call GateReqTick)
i = ui.index('void GateReqTick() {'); g = ui[i:ui.index('\n}\n', i)]
assert g.index('rematch::MoveListTakeReq()') < g.index('if (!g_gateReq.exchange(false)) return;') and 'Toggle(true);' in g and 'rematch::UiMoveListPage(ml - 1);' in g
assert ui.count('GateReqTick();') == 1 and 'GateReqTick();' in (root / 'boss_rematch/menu/menu_bridge_impl.h').read_text(encoding='utf-8')
assert 'Nioh3BossRematch_OpenMoveList(int page)' in ui and 'Nioh3BossRematch_MoveListShown()' in ui
for d in ('void UiMoveListPage(int page);', 'int MoveListTakeReq();', 'void MoveListRequest(int page);', 'bool MoveListShown();'):
    assert d in ad, d
# public functions defined outside the anonymous namespace (after its end)
anon_end = rm.index('}  // namespace\n', rm.index('namespace {'))
assert rm.index('void UiMoveListPage(int page) { MlOpenPage(page); }') > anon_end
# no input injection / remapping on the page
for bad in ('SendInput', 'keybd_event', 'SetWindowsHookEx', 'MaskGameButtons'):
    assert bad not in mh, bad
assert 'MLM_VERSION = 1' in sh
print('move_list_menu_wiring_test OK')
