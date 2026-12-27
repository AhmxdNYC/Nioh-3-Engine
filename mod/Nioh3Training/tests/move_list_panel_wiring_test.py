"""user 2026-12-23 Shift + M boss move list panel wiring. Source checks: ships OFF (no key read, nothing loaded), keys only read on the
boss-hotkey thread (never blocked / injected), the snapshot is built on the game thread from BhkTick, reads only, own window."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
s = training_source()
root = _P(__file__).resolve().parents[2]
bhk = (root / 'training/boss_ai/boss_hotkeys_game.h').read_text()
g = (root / 'training/move_list_panel_game.h').read_text()
ms = (root / 'training/move_states_game.h').read_text()
pump = (root / 'training/training_pump.h').read_text()
field = (root / 'training/training_field.h').read_text()
ini = (root / 'Nioh3Training/Nioh3Training.ini').read_text()
bat = (root / 'Nioh3Training/build.bat').read_text()
# off by default, everywhere it is read
assert '\nMoveListPanel = 0' in ini
assert g.count('GetPrivateProfileIntA("Practice", "MoveListPanel", 0, ini)') == 1
assert 'GetPrivateProfileIntA("Practice", "MoveListPanel", 0, ini)) vk = 0;' in bhk
assert 'g_cfg_ms || GetPrivateProfileIntA("Practice", "MoveListPanel", 0, ini)' in ms
assert 'if (!g_cfg_mlp || (!g_mlp_show && !g_mlp_menu)) return;' in g
# keys: Shift + M / Home / PgUp / PgDn, ini names, not used by another shortcut
assert "'P', 'M', VK_HOME, VK_PRIOR, VK_NEXT, 'J'}" in bhk and '"KeyMoveList", "KeyMoveListState", "KeyMoveListUp", "KeyMoveListDown", "KeyDamageBoost"}' in bhk
assert 'BHK_N = 19' in bhk
i = bhk.index('static const int kBhkDef[BHK_N] = {'); defs = bhk[i:bhk.index('};', i)]
assert defs.count("'M'") == 1
# the key thread only reads (GetAsyncKeyState); no SendInput / keybd_event / hooks anywhere in the panel
for bad in ('SendInput', 'keybd_event', 'SetWindowsHookEx', 'PostMessage', 'WriteProcessMemory', 'GrFn(', 'Wr64(', 'Wr32('):
    assert bad not in g, bad
assert 'GetAsyncKeyState(' not in g  # the panel keys come from the boss-hotkey thread
# game thread: snapshot + keys from BhkTick, before the per-feature early returns
i = bhk.index('static void BhkTick(int live) {'); body = bhk[i:bhk.index('\n}\n', i)]
assert body.index('MlpTick();') < body.index('if (!rq) return;') and body.index('MlpKey(rq0,') < body.index('if (!rq) return;')
assert 'MlpLoadIni(ini);' in pump and pump.index('MsTrLoadIni(ini);') < pump.index('MlpLoadIni(ini);')
assert field.index('#include "fieldboss_reset_game.h"') < field.index('#include "move_list_panel_game.h"')
assert '#include "move_list_panel_game.h"' in s
# own click-through window, hidden with the menu / loading / game not in front
assert 'WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE' in g and 'HTTRANSPARENT' in g
i = g.index('const int want = g_mlp_show'); w = g[i:g.index(';', i)]
for need in ('PlayerChar()', 'gs[2]', 'GetForegroundWindow() == g_mlp_game', '!GateMenuOpen()'):
    assert need in w, need
assert 'move_list_panel_test.c' in bat
# v2 (user: "doesn't pause the fight ... nor let me move to the options using the keyboard"): Shift + M opens the mod menu's Move list page
assert '"Nioh3BossRematch_OpenMoveList"' in g and '"Nioh3BossRematch_MoveListShown"' in g and '"Nioh3EngineFix_MenuClose"' in g
assert 'N3T_API int Nioh3Training_MoveListSnap(void* out, int size)' in g and '#include "../shared/move_list_menu.h"' in g
i = g.index('static LONG MlpKey('); k = g[i:g.index('\n}\n', i)]
assert k.index('GateMenuOpen()') < k.index('openMenu(page)')  # with the menu open Shift + M only closes our page
assert 'k == BHK_MLIST ? fgSh' in bhk and 'const int base = fgSh && !GateMenuOpen();' in bhk  # Shift + M is read with the menu open too (nothing else is)
mh = (root / 'training/moves/move_hooks.h').read_text()
i = mh.index('N3T_API uint32_t Nioh3Training_GetMoveBoss(void) {'); b = mh[i:mh.index('\n}\n', i)]
assert 'MlpMenuChr()' in b and 'static uint32_t MlpMenuChr(void) { return g_cfg_mlp && g_mlp_menu ? g_mlp_chr : 0; }' in g
# the menu pause is the existing one: nothing in the panel writes the stop counter
assert 'DbgStopCounter' not in g and 'MenuFreeze' not in g
dbg = (root / 'training/training_debug.h').read_text()
assert 'const int want = g_cfg_menupause && open && live && !busy;' in dbg
i = dbg.index('static int MenuPauseBossPresent(void) {'); mp = dbg[i:dbg.index('\n}\n', i)]
assert 'MlpMenuActor()' in mp and 'MenuPauseActorPresent(ma)' in mp  # the page's boss counts as present (alive, in the actor table)
print('move_list_panel_wiring_test OK')
