"""Light offline coverage, default and protected-source checks; no compiler or game."""
from collections import Counter
import configparser
import json
import re
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
CATALOG = json.loads((HERE / 'catalog.json').read_text())
def ini_values(text):
    config = configparser.ConfigParser(interpolation=None, strict=True)
    config.optionxform = str
    config.read_string(text)
    return {(s, k): v for s in config.sections() for k, v in config[s].items()}

def content(ref, path):
    return subprocess.check_output(['git', 'show', ref + ':' + path], cwd=ROOT).decode().replace('\r\n', '\n')

def section(source, start, end):
    return source.split(start, 1)[1].split(end, 1)[0]

# #97604: baseline = last public release (v1.8.66 = installer-pc/rc-1866 ce6bfc25 (main + fps120 AI merge incl. ec12791c straddle fix + public v1.8.64-65 Zack port); was v1.8.63 = installer-pc/rc-1863 6af9f063 (v1.8.62 + 4c/8t stream prio default on #150427 + Handheld preset 6 #150301); was v1.8.62 = installer-pc/rc-1862 3ab296fc (23fd4274 + stats crash fix 0a63f3ae): camsize 7c7e9f7b (transform camera, split damage, early end, core names) + public v1.8.58-61 Training port; was v1.8.57 = installer-pc/rc-1857-145902 fd4ae9e5: v1.8.56 + Yasha early end + Oni-bi frame exit fix (pc0/yashaearly-145723 f70839de); was v1.8.56 = 0e4bc728; was v1.8.52 = installer-pc/rc-1852 efc9e399 on main 5237c0ba: Fast summon pose hold 200 ms (page reset fix #142837) + Enenra speed/steer everywhere + menu stick reason-39 fix; was v1.8.51 = installer-pc/rc-1851 a9c0513e on main + pc1/remapvar-142184 54049a74 (BR 188c459a): soul core hit count agreement from all complete sources; was v1.8.50 = installer-pc/rc-1850 fc80c85e on main ceb38f78: public v1.8.47-1.8.49 port (style meter rebalance, best scores, Level sync, held-stick fix) + 0 ms soul core turn-back f939ac13 + F2/F3/F4 core keys + per-core speed/move + 60% form opacity; was v1.8.46 = installer-pc/rc-1846 69c5b848 on pc0/combo-139151 3419ee2a: two soul core crash fixes + unsure-hit-count cores play to end; was v1.8.45 = installer-pc/rc-1845 362276d7 on pc0/combo-138711 db311f78: soul core transform end, Fast summon end pose, Shift+F3/F3 core toggles, soul core box restyle, left-stick gap; was v1.8.44 = installer-pc/rc-1844b pc0/combo-1844b 852f9eec: Zack7214 v1.8.43 style meter port 9ac64057 + loading-screen hide 7e55ed59 + key hold-repeat 37434e99 + left-stick d-pad 676ecfd2; was v1.8.42 = installer-pc/rc-1842-135713b 0f2b874f, HitStopFix + HITSTOP/SPDW log, ported to main by pc/0; was v1.8.39 = installer-pc/rc-1839-129560 d4518e85, style meter + soul core equip + arena fight-start ce36cc58/11a6b827; was v1.8.38 = installer-pc/rc-1838-128555 20205e87, Player log speed/WPN/SET/CLK d84434c3; was v1.8.37 = installer-pc/rc-1837-128290 dbfac8b3, Report attaches Player log 6833fbb6; was v1.8.36 = installer-pc/rc-1836-128164 0e5ff892, Player log menu row cba84d94; was v1.8.35 = installer-pc/rc-1835-128004 61828d1f, hold log + PlayerClock + GH #155 opt-in rc-127959 429409b2; was v1.8.34 = installer-pc/rc-1834-127581 3aaa88bf, style meter + boss refill delay eaacf59d; was v1.8.33 = installer-pc/rc-1833-126836 23c07ffc, RC 105c1ee1 GH #153; was v1.8.32 = installer-pc/rc-1832-126689 09310fb0, RC bb4a83c3 GH #152; was v1.8.31 = installer-pc/rc-1831-126561 3cbe0f35, RC ea076751; was v1.8.30 ca444f88 = installer-pc/rc-1830-126419, RC 14abf0c0; was v1.8.29 4fa17c98 = installer-pc/rc-1829-126247 4fa17c98, RC 845382a4; was v1.8.28 9aac6ce7 = installer-pc/rc-1828-126154, RC b447510c; was v1.8.27 37ba8a0a = installer-pc/rc-1827-125580, RC 56a68936; was v1.8.26 030b9b61 = installer-pc/rc-1826-125285, RC 58fae5d4; was v1.8.25 c600620c = installer-pc/rc-1825-121820 427ca129, RC 5859c227; was v1.8.24 852642c3, v1.8.23 daa61c1d, v1.8.22 = main 3e6e730f = installer-pc/rc-1822on dd381ed2, regression #110443; was v1.8.21 29d49561, was v1.8.17 47505850, was v1.8.15 2e9efc04, v1.8.14 667edbe8). The old v1.7.67 pins (8fcb81b / 0b25b2b) predate
# every default flip and version bump since; bump RELEASE when a new release ships.
RELEASE = '0d1585b03'  # 2.0.28 stack with both BR branches (trips layers 7f1cdac1e + G-br br-off-training 955741fde: Training's death / loot / finisher rows left Boss Rematch for Training's tab, rules 2 / 4; Training session state through Core ctx keys, TrCtxNow; reviewed, no native request / pump / observer change); was 7f1cdac1e: 2.0.28 RC + trips layers (rule 13: the trip lookups in rematch.cpp's addon_prefix - FightNow swap, ReturnInfo, XwPending, SetArenaOnlyNext, Preload/PreloadCancel, NativeEntryRoute/Result, the Training ini path - now go through the Trips tool's service, trips_client.h; reviewed, no native request / pump / observer change); was 25954023b (release/2.0.28-stack after F-sc; was a9f3e92cf: the only addon_prefix drift since was the Soul Cores DLC-lock block, ItemDlcFlags / DlcLockCoreItem + sc_logic_bind.h, moving to Nioh3SoulCores in S25 73fb4bbd0, MOD_VERSION 2.0.28 / ADDON_VERSION 1.5.6); was d2baafd6 (1.9.19) + the 8359ad28 rewrite pin since v2.0.0. Accepted with this bump (all shipped in v2.0.0-v2.0.27 or reviewed for 2.0.28): Layout-2 rematch.cpp (G_WAVEMGR, any-build offsets QueueSlotSize / ChEmakiOff / GameStateOff / EmakiRec*, DLC2 cover anchors, Fight again direct route), 2.0.28 moves out of rematch.cpp (FindMissionRecord / HasDLC gate -> common/dlc_read.h, Carnage start -> Training tr_carnage.h, Boss Rush -> Nioh3BossRush, bossstance through Nioh3Training_GetSlotStance), [Rematch] Enable gone (B8), ini defaults below.
# The Layout-2 rewrite pin (8359ad28) was dropped as its comment asked: v2.0.0 was the first release cut from the rewrite, so
# RELEASE is a Layout-2 commit and every protected section is read from it (mod/boss_rematch/rematch.cpp, menu.cpp + menu/*.h).
# v1.8.22 loading fix ON by default (PC2 #109923, Ally #110220; LoadFixDefaultV migration in EF dllmain)
INTENDED_FLIPS = {}  # cleared at the 2.0.28 bump; RELEASE's inis now hold every earlier flip (EF RD 0->-1, PL 0->1, PrioFix 0->-1, GpuOpt Barriers 2->0 #180459 (the only one new since v2.0.27), PJ/PJH/AS/FgQueue/MW/AW/LW/Dred/...; BR SealExitEndPct / SealBodyOpacity)

# INTENDED_REMOVALS: shipped ini keys deliberately dropped since RELEASE; clear when RELEASE is bumped
# v1.9.33 (GH #269 4-core freezes) shipped PoolConsolidate = 0 again, so its old 0 -> -1 flip was removed from INTENDED_FLIPS.
# PENDING_DEFAULTS: a shipped value that disagrees with an INTENDED_FLIPS entry and still needs a maintainer decision. Printed as
# PENDING on every run (not silently skipped); remove the entry once the ini or the flip is changed.
PENDING_DEFAULTS = {}  # GpuOpt Barriers (#180459 flip 2 -> 0) was settled: the shipped ini ships 0 since the 2.0.28 stack
INTENDED_REMOVALS = {'Nioh3EngineFix': {('ExtraPerf', 'XPOST')}}  # 2.0.28 audit #6: camera effects off is CamKi's own ([CamKiProbe] CamEffectsOff). Cleared at the 2.0.28 bump; already absent from RELEASE: EF Patches.FWP (#188110), General.AllowUnknownBuild (25ba3d5c9 any-build); BR General.Enabled, Rematch.Enable, Menu.Overlay (audit M20 / B8, new since v2.0.27)

def protected(engine, addon):
    return {'engine_enum': section(engine, 'enum Id {', '#include "settings_catalog.h"'),
        'engine_order': section(engine, 'const OrderEnt kOrder[] = {', 'constexpr int kOrderN'),
        'exp_keys': section(engine, 'kExpIniKey[kNumExp] = {', 'struct ItemDef'),
        'remote': section(engine, 'int FindItem(', 'void ProcessRemote()'),
        'addon_prefix': addon.split('// ---- UI model', 1)[0],
        'addon_prepare': section(addon, 'bool Prepare() {', 'std::atomic<int> g_configSaveState'),
        'addon_commands': addon.split('// ---- pipe commands', 1)[1]}

# regression #103159: the item enum and the page order may GROW (a new menu row adds an Id and a kOrder entry; Remote looks
# rows up by tech key, not by number, and no Id number is saved), but every release entry must stay, in the same order,
# with the same text. Removed, renamed or reordered entries still fail. kCount must stay last. Remote: see remote_ok.
ADDITIVE = {'engine_enum', 'engine_order'}

def entries(text):
    # comments dropped; kOrder rows are '{kId, "Group" or nullptr}', enum rows are bare kId names
    code = re.sub(r'//[^\n]*', '', text)
    rows = re.findall(r'\{\s*(k\w+)\s*,\s*([^}]*?)\s*\}', code)
    return [f'{i}, {g}' for i, g in rows] if rows else re.findall(r'\bk\w+\b', code)

def additive_ok(original, actual):
    old, new = entries(original), entries(actual)
    it = iter(new)
    if not all(any(o == n for n in it) for o in old):  # old is an ordered subsequence of new
        return False
    if 'kCount' in old and new[-1:] != old[-1:]:
        return False
    return True

def code_lines(text):
    return [l for l in (re.sub(r'//.*', '', x).strip() for x in text.split('\n')) if l]

def remote_ok(original, actual, new_ids):
    # Remote (FindItem..ProcessRemote) may only gain code for NEW rows: every release line stays, in order (comments
    # ignored), and every block of added lines names one of the Ids that are new since the release.
    old, new = code_lines(original), code_lines(actual)
    added, block, i = [], [], 0
    for line in new:
        if i < len(old) and line == old[i]:
            i += 1
            if block:
                added.append(block)
                block = []
        else:
            block.append(line)
    if block:
        added.append(block)
    if i != len(old):
        return False
    pat = re.compile(r'\b(' + '|'.join(map(re.escape, new_ids)) + r')\b') if new_ids else None
    return all(pat and any(pat.search(l) for l in b) for b in added)

def tree(path):
    return (ROOT / path).read_text(encoding='utf-8').replace(chr(13) + chr(10), chr(10))

def menu_unit(read=tree):
    # rewrite M2/M9: menu.cpp is split into menu/*.h pieces that it #includes in order; inline them back so the
    # protected sections and feature checks read the same single translation unit as the release menu.cpp. The only
    # path change inside a piece is the catalog include (menu/items.h sits one directory down).
    # read = tree (working copy) or lambda p: content(ref, p) (a pinned commit).
    src = 'mod/Nioh3EngineFix/src/'
    piece = lambda m: read(src + m.group(1)).replace('#include "../settings_catalog.h"', '#include "settings_catalog.h"')
    return re.sub(r'^#include "(menu/[\w.]+)"[^\n]*$', piece, read(src + 'menu.cpp'), flags=re.M)

def training_unit():
    # rewrite: training.c is split into training_*.h pieces that it #includes in order; inline them back so the checks read one unit.
    src = 'mod/Nioh3Training/src/'
    # #186944: the pieces moved to mod/training/ and training.c includes them as ../../training/training_*.h
    piece = lambda m: tree(m.group(1).replace('../../training/', 'mod/training/') if m.group(1).startswith('../') else src + m.group(1))
    return re.sub(r'^#include "((?:\.\./\.\./training/)?training_\w+\.h)"[^\n]*$', piece, tree(src + 'training.c'), flags=re.M)

# Tools plan S25: the soul core settings left Nioh3BossRematch.ini for Nioh3SoulCores.ini (mod/soulcores; the DLL copies them
# over once, sc_ini_migrate_calc.h). Same keys and values: they count as the Boss Rematch ini's for these checks.
def soul_cores_moved(section, key):
    s, k = section.lower(), key.lower()
    return s in ('spirit', 'soulcore') or s.startswith('seal') or (s == 'menu' and k.startswith('soulcoreoverlay'))

MOVED_INI = {'Nioh3BossRematch': ('mod/soulcores/Nioh3SoulCores.ini', soul_cores_moved)}

def main():
    subprocess.run([sys.executable, '-I', str(HERE / 'generate_catalog.py'), '--check'], cwd=ROOT, check=True)
    for mod, data in CATALOG.items():
        values = ini_values((ROOT / 'mod' / mod / (mod + '.ini')).read_text())
        if mod in MOVED_INI:
            path, moved = MOVED_INI[mod]
            extra = {key: v for key, v in ini_values((ROOT / path).read_text()).items() if moved(*key)}
            assert not set(extra) & set(values), (mod, 'a moved key is in both inis', set(extra) & set(values))
            values.update(extra)
        rows = data['settings']
        ids = [(r['section'], r['key']) for r in rows]
        assert len(set(ids)) == len(ids), (mod, 'duplicate catalog keys')
        # iniOnly: shipped ini keys edited by hand only (reports, save files, VRS, crash/debug); no generated menu row (#97604)
        hidden = {tuple(k.split('.', 1)) for k in data.get('iniOnly', [])}
        assert not hidden & set(ids), (mod, 'iniOnly key also has a menu row', hidden & set(ids))
        assert set(values) <= set(ids) | hidden, (mod, 'uncovered ini keys', set(values) - set(ids) - hidden)
        baseline = ini_values(content(RELEASE, 'mod/' + mod + '/' + mod + '.ini'))
        # INTENDED_FLIPS: deliberate default changes since RELEASE (key -> (old, new)); clear when RELEASE is bumped
        flips = INTENDED_FLIPS.get(mod, {})
        pending = PENDING_DEFAULTS.get(mod, {})
        for key, why in pending.items():
            print('PENDING', mod, key, 'shipped', values.get(key), '-', why)
        assert all(values[key] == (flips[key][1] if key in flips and flips[key][0] == value else value) for key, value in baseline.items() if key not in INTENDED_REMOVALS.get(mod, set()) and key not in pending), (mod, 'changed shipped default')
        # codeDefault: rows whose shipped ini value differs from the ASI's missing-key default; the menu shows the code
        # default (what actually runs when a user ini lacks the key), so these must differ from the shipped ini (#97660)
        coded = {tuple(k.split('.', 1)) for k in data.get('codeDefault', [])}
        assert coded <= set(ids), (mod, 'codeDefault key without a menu row', coded - set(ids))
        for r in rows:
            key = (r['section'], r['key'])
            # audit M2: Mod Forge's Reset writes 'shipped' (the shipped ini value) when it differs from the code default
            assert ('shipped' in r) == (key in coded), (mod, key, 'shipped is required on, and only on, codeDefault rows')
            # audit M27: forgeLive = Mod Forge's reload signal applies it (shrine_reload.h Pass 5) though the in-game row is NextLaunch
            assert not r.get('forgeLive') or (r['mode'] == 'NextLaunch' and not r['legacy']), (mod, key, 'forgeLive on a row that is already live')
            if key in coded:
                assert key in values and r['default'] != values[key], (mod, key, 'codeDefault no longer differs from shipped ini')
                assert r['shipped'] == values[key], (mod, key, 'shipped differs from the shipped ini')
                continue
            assert key in pending or r['default'] == values.get(key, r['default']), (mod, key, 'catalog default drift')
            assert data['groups'][r['group']] == r['section']
            assert r['help'] and r['label']
            if r['kind'] == 'number':
                assert r['lo'] <= float(r['default']) <= r['hi'] and r['step'] > 0, (mod, key, 'bad bounds')
            elif r['kind'] == 'choice':
                choices = r['choices'].split('|')
                assert len(choices) == len(set(choices)) and r['default'] in choices, (mod, key, 'bad choices')
            else:
                assert r['kind'] == 'manual' and not r['live'], (mod, key, 'manual setter')
        count = Counter(r['kind'] for r in rows)
        print(f'{mod}: {len(rows)} catalog keys / {len(values)} shipped keys; ' + ', '.join(f'{k}={v}' for k, v in count.items()))
    # The supplemental UI must not replace the native action, pump, request or observer implementation.
    original = protected(menu_unit(lambda p: content(RELEASE, p)), content(RELEASE, 'mod/boss_rematch/rematch.cpp'))
    actual = protected(menu_unit(), tree('mod/boss_rematch/rematch.cpp'))
    new_ids = [i for i in entries(actual['engine_enum']) if i not in entries(original['engine_enum'])]
    for key, expected in original.items():
        if key in ADDITIVE:
            assert additive_ok(expected, actual[key]), ('protected source drift', key)
        elif key == 'remote':
            assert remote_ok(expected, actual[key], new_ids), ('protected source drift', key)
        elif key in ('addon_commands', 'addon_prefix'):  # new pipe commands (posreset, scstate, sccat) / new native-call helpers (public 1.8.47 level sync,
            # TASK #141891) may be added; every release line stays, in order, so the native request / pump / observer code is never replaced
            it = iter(code_lines(actual[key]))
            assert all(any(o == a for a in it) for o in code_lines(expected)), ('protected source drift', key)
        elif key == 'addon_prepare':  # #168787: fail-soft (#163749) may add PSkip_ report lines next to a miss log; every
            # release line stays verbatim and in order, and every added line must be a PSkip_ report (no native code change)
            old, new = code_lines(expected), code_lines(actual[key])
            it = iter(new)
            assert all(any(o == a for a in it) for o in old), ('protected source drift', key)
            extra = list(new)
            for o in old:
                extra.remove(o)
            only = re.compile(r'^(char \w+\[\d+\];\s*snprintf\([^;]*\);\s*)?(if\s*\([^;]*\)\s*)?PSkip_\w+\([^;]*\);$')  # #168861: the added line is only the report
            assert all(only.match(l) for l in extra), ('protected source drift', key, [l for l in extra if not only.match(l)])
        else:
            assert actual[key] == expected, ('protected source drift', key)
    assert tree('mod/boss_rematch/training.cpp') == content(RELEASE, 'mod/boss_rematch/training.cpp')  # Pump split #161755 (cf2ecc74)
    for path, macro in (('mod/boss_rematch/common/addon.h', '#define ADDON_VERSION '), ('mod/Nioh3EngineFix/src/dllmain.cpp', '#define MOD_VERSION ')):
        line = next(l for l in content(RELEASE, path).splitlines() if l.startswith(macro))
        assert line in tree(path), (path, 'version differs from release', line)
    reserved = next(r for r in CATALOG['Nioh3BossRematch']['settings'] if (r['section'], r['key']) == ('Training', 'Enable'))
    assert reserved['kind'] == 'manual' and reserved['default'] == '0'
    print('PASS: catalog/defaults, enum/order/keys/Remote semantics, native v4 routes/commands, and default-off training preserved')

def merged_1201_present():
    # regression #157059: today's merged features must stay present (a later merge or a catalog regenerate must not drop them).
    menu = menu_unit()
    harness = tree('mod/Nioh3EngineFix/tests/menu_harness.cpp')
    # 8ae47264 / #156832: overlay hide gate = game menu signal or control-off bit 0 only; the stop flags (Practice freeze F9) keep overlays
    gate = re.search(r'g_ovMenuGate = \(([^)]*)\) \? 1 : 0;', menu)
    assert gate and 'g_menuShown' in gate.group(1) and 'ctlShown' in gate.group(1) and 'g_stopPaused' not in gate.group(1), ('overlay gate', gate and gate.group(1))
    assert 'return g_cfg.ovMenuHide && g_ovMenuGate && !IsOpen();' in menu, 'OverlaysHiddenForGameMenu reads the overlay gate'
    assert 'regression #157059 (8ae47264' in harness, 'menu_harness PauseDetect stop-flag case'
    row = next((r for r in CATALOG['Nioh3EngineFix']['settings'] if (r['section'], r['key']) == ('Menu', 'HideOverlaysInGameMenus')), None)
    assert row and row['default'] == '1' and row['mode'] == 'MenuLive', 'HideOverlaysInGameMenus catalog row (4b1802ac)'
    # 9ea897ab / #155320 #155516: restart note first, long value column shared by clip and draw
    assert '"Restart needed: %s", extraperf::PresetName(m)' in menu and '(restart needed)' not in menu, 'preset Restart needed text'
    assert 'cut(rw.value, vs < cols ? cols - vs : 0);' in menu and '(float)valueStart(rw) * cw' in menu, 'valueStart in clip and draw'
    assert 'regression #157059 (9ea897ab' in harness, 'menu_harness preset row case'
    # 4b1802ac / human #156704: FrameMeterScale / X / Y PracticeStat 38..40, ini read + clamp (frame_meter_ini_test.py runs the real loader)
    stats = tree('mod/shared/pst_ids.h')  # F-tr (476712c2b): the PS_* ids moved out of practice_stats.h
    assert 'PS_FRAME_SCALE = 38, PS_FRAME_X = 39, PS_FRAME_Y = 40' in stats, 'PracticeStat ABI 38..40'
    keys = tree('mod/practice/practice_keys.h')  # B4 (179e9d98d): the kPstKey table moved out of practice_stats_game.h
    for k in ('FrameMeterScale', 'FrameMeterX', 'FrameMeterY'):
        # rewrite M7: PstKey reads the kPstKey table (one '"Key",  // PS_*' row per setting)
        assert re.search(r'^\s*"' + k + r'",\s*// PS_', keys, re.M), ('Training ini key', k)
    assert 'PstFromIni(i, (int)GetPrivateProfileIntA("Practice", PstKey(i)' in tree('mod/practice/practice_stats_ini.h'), 'PstLoadIni reads every key through PstFromIni (clamp)'
    assert "'frame_meter_ini_test'" in tree('mod/framemeter/tests/run_frame_meter_draw.py'), 'frame_meter_ini_test wired into the Frame Meter runner'
    print('PASS: 12-01 merges present: overlay gate ignores stop flags, preset Restart needed + value column, frame meter scale/X/Y ini keys')

def padfast_keyfast_present():
    # regression #170294: guard the PadPollFast + KeyScanFast win (+12.7% fps ABBA #170251) against a later merge or regen dropping it.
    # Training ini repeats some sections (e.g. [Fade]), so read [StyleMeter] directly instead of configparser
    ini = tree('mod/Nioh3Training/Nioh3Training.ini')
    sm = re.search(r'^\[StyleMeter\]\n(.*?)(?=^\[|\Z)', ini, re.M | re.S)
    assert sm, 'shipped Nioh3Training.ini lacks [StyleMeter]'
    gen = tree('mod/common/ini_defaults_gen.h')
    game = tree('mod/style_meter/style_meter_game.h')
    tr = training_unit()  # rewrite: training.c #includes its training_*.h pieces (GatePad* live in training_gate.h)
    # tools batch B: the Style Meter reads both from its own Nioh3StyleMeter.ini (code default 1); Training's pad gate keeps PadPollFast
    # in Nioh3Training.ini [StyleMeter] (shipped 1, carried by ini_defaults_gen.h) and reads it in training_pump.h.
    for k, var in (('PadPollFast', 'g_cfg_sm_padfast'), ('KeyScanFast', 'g_cfg_sm_keyfast')):
        assert re.search(r'%s = \(int\)GetPrivateProfileIntA\("StyleMeter", "%s", 1, ini\)' % (var, k), game), ('ini read default 1 missing', k)
    assert re.search(r'^PadPollFast\s*=\s*1\s*$', sm.group(1), re.M), 'shipped Nioh3Training.ini [StyleMeter] lacks PadPollFast = 1 (#170341)'
    assert re.search(r'\{L"StyleMeter", L"PadPollFast", L"1"', gen), 'ini_defaults_gen.h lacks PadPollFast default 1'
    assert 'g_cfg_sm_padfast = (int)GetPrivateProfileIntA("StyleMeter", "PadPollFast", 1, ini) ? 1 : 0;' in tree('mod/training/training_pump.h'), 'Training reads PadPollFast (default 1)'
    # meter fast paths (pad snapshot, key scan only after events)
    assert 'if (g_cfg_sm_padfast) { const SmPadPoll* p = SmPadSnap();' in game, 'style meter PadPollFast path'
    assert 'if (g_cfg_sm_keyfast) { SmKeysNow(' in game, 'style meter KeyScanFast path'
    # cbc8734f / #170264: Return gate pad reads share the snapshot; the old 4-slot loops stay for PadPollFast = 0
    assert 'if (g_cfg_sm_padfast) return (GatePadSnapButtons((SmXgsFn)xgs) & 0x1000) != 0;' in tr, 'GatePadA early return'
    assert 'if (g_cfg_sm_padfast) return GatePadSnapButtons((SmXgsFn)xgs);' in tr, 'GatePadButtons early return'
    assert 'SmPadPollTick(&p, (uint32_t)g_ticks, GetTickCount(), xgs);' in tr, 'GatePadSnapButtons per-tick snapshot'
    # the unit tests run at -O0 with asserts on (zig -O2 defines NDEBUG and would hide a failure)
    out = Path(__import__('tempfile').mkdtemp(prefix='padkey_'))
    for t, d in (('pad_poll_test', 'mod/common/tests'), ('style_keyscan_test', 'mod/stylemeter/tests')):
        src = ROOT / d / (t + '.c')
        exe = out / (t + '.exe')
        subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-O0', '-UNDEBUG', str(src), '-o', str(exe)], cwd=src.parent, check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        assert r.returncode == 0 and 'OK' in r.stdout, (t, r.returncode, r.stdout[-300:], r.stderr[-300:])
    print('PASS: PadPollFast/KeyScanFast ini + gen keys, meter and Return-gate fast paths, padpoll/keyscan tests at -O0')

def pp_p1e7_default_on():
    # #170566 (human #170564, Ally ABBA #170557 +6.0%): EF [Patches] PP + P1E7 on by default, in the shipped ini AND as the
    # code fallback (an ini without the line, e.g. a trimmed or old one, must not turn them off).
    ini = tree('mod/Nioh3EngineFix/Nioh3EngineFix.ini')
    for k in ('PP', 'P1E7'):
        assert re.search(r'^%s\s*=\s*1\s*$' % k, ini, re.M), ('shipped Nioh3EngineFix.ini lacks default-1', k)
    dm = tree('mod/Nioh3EngineFix/src/dllmain.cpp')
    assert re.search(r'int b = \d+, pp = 1,', dm), 'Config pp fallback is not 1'
    assert 'c.pp = I(L"Patches", L"PP", c.pp);' in dm, 'PP ini read missing'
    dp = tree('mod/perf/drawprep.cpp')
    assert re.search(r'\bpf = Key\(L"Patches", L"P1E7", 1, \w+(\.\w+)?\)', dp), 'P1E7 fallback is not 1'  # rewrite: k.pf = Key(..., 1, ini)
    print('PASS: EF PP/P1E7 default 1 in shipped ini and code fallback')

def pl_default_on():
    # v2.0.16: [Patches] PL (boot pipeline library) ships on: shipped ini, code fallback, menu shipped defaults and both
    # catalogs agree; Proton/Wine keeps it fully off (psojournal Start + Wanted(ini, wine)).
    ini = tree('mod/Nioh3EngineFix/Nioh3EngineFix.ini')
    assert re.search(r'^PL\s*=\s*1\s*$', ini, re.M), 'shipped Nioh3EngineFix.ini lacks PL = 1'
    pj = tree('mod/perf/psojournal.cpp')
    assert pj.count('patchdef::PatchIniInt(L"PL", 1, ') == 2 and 'PatchIniInt(L"PL", 0, ' not in pj, 'PL code fallback is not 1'
    assert 'if (plWhy) pl = info.wine ? 0 : 2;' in pj and 'return wine ? pl == 2 : pl != 0;' in pj, 'PL not fully off on Wine'
    assert 'pj::Wanted(psoIni.c_str(), g_wineEarly)' in tree('mod/Nioh3EngineFix/src/dllmain.cpp'), 'Wanted() lacks the Wine flag'
    assert '{"Patches", "PL", "1"},' in tree('mod/Nioh3EngineFix/src/menu_shipped_defaults.h'), 'menu shipped default PL is not 1'
    for cat in ('mod/settings/catalog.json', 'launcher/shrine/catalog.json'):
        rows = [r for r in json.loads(tree(cat))['Nioh3EngineFix']['settings'] if (r['section'], r['key']) == ('Patches', 'PL')]
        assert len(rows) == 1 and rows[0]['default'] == '1', (cat, 'PL default is not 1')
    print('PASS: EF PL default 1 in shipped ini, code fallback, menu defaults and catalogs; off on Wine')

if __name__ == '__main__':
    main()
    merged_1201_present()
    padfast_keyfast_present()
    pp_p1e7_default_on()
    pl_default_on()
