"""Light offline coverage, default and protected-source checks; no compiler or game."""
from collections import Counter
import configparser
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "mod/Nioh3EngineFix/tests"))
import menu_src  # noqa: E402  where the menu is
HERE = Path(__file__).resolve().parent
CATALOG = json.loads((HERE / 'catalog.json').read_text())
def ini_values(text):
    config = configparser.ConfigParser(interpolation=None, strict=True)
    config.optionxform = str
    config.read_string(text)
    return {(s, k): v for s in config.sections() for k, v in config[s].items()}

WAS = (('mod/bossrush/one/', 'mod/boss_rematch/'), ('mod/bossrush/Nioh3BossRematch', 'mod/Nioh3BossRematch/Nioh3BossRematch'))  # where the old commits have them

def content(ref, path):
    for now, was in WAS:
        if path.startswith(now): path = was + path[len(now):]
    return subprocess.check_output(['git', 'show', ref + ':' + path], cwd=ROOT).decode().replace('\r\n', '\n')

def section(source, start, end):
    return source.split(start, 1)[1].split(end, 1)[0]

# #97604: baseline = last public release (v1.8.66 = installer-pc/rc-1866 ce6bfc25 (main + fps120 AI merge incl. ec12791c straddle fix + public v1.8.64-65 Zack port); was v1.8.63 = installer-pc/rc-1863 6af9f063 (v1.8.62 + 4c/8t stream prio default on #150427 + Handheld preset 6 #150301); was v1.8.62 = installer-pc/rc-1862 3ab296fc (23fd4274 + stats crash fix 0a63f3ae): camsize 7c7e9f7b (transform camera, split damage, early end, core names) + public v1.8.58-61 Training port; was v1.8.57 = installer-pc/rc-1857-145902 fd4ae9e5: v1.8.56 + Yasha early end + Oni-bi frame exit fix (pc0/yashaearly-145723 f70839de); was v1.8.56 = 0e4bc728; was v1.8.52 = installer-pc/rc-1852 efc9e399 on main 5237c0ba: Fast summon pose hold 200 ms (page reset fix #142837) + Enenra speed/steer everywhere + menu stick reason-39 fix; was v1.8.51 = installer-pc/rc-1851 a9c0513e on main + pc1/remapvar-142184 54049a74 (BR 188c459a): soul core hit count agreement from all complete sources; was v1.8.50 = installer-pc/rc-1850 fc80c85e on main ceb38f78: public v1.8.47-1.8.49 port (style meter rebalance, best scores, Level sync, held-stick fix) + 0 ms soul core turn-back f939ac13 + F2/F3/F4 core keys + per-core speed/move + 60% form opacity; was v1.8.46 = installer-pc/rc-1846 69c5b848 on pc0/combo-139151 3419ee2a: two soul core crash fixes + unsure-hit-count cores play to end; was v1.8.45 = installer-pc/rc-1845 362276d7 on pc0/combo-138711 db311f78: soul core transform end, Fast summon end pose, Shift+F3/F3 core toggles, soul core box restyle, left-stick gap; was v1.8.44 = installer-pc/rc-1844b pc0/combo-1844b 852f9eec: Zack7214 v1.8.43 style meter port 9ac64057 + loading-screen hide 7e55ed59 + key hold-repeat 37434e99 + left-stick d-pad 676ecfd2; was v1.8.42 = installer-pc/rc-1842-135713b 0f2b874f, HitStopFix + HITSTOP/SPDW log, ported to main by pc/0; was v1.8.39 = installer-pc/rc-1839-129560 d4518e85, style meter + soul core equip + arena fight-start ce36cc58/11a6b827; was v1.8.38 = installer-pc/rc-1838-128555 20205e87, Player log speed/WPN/SET/CLK d84434c3; was v1.8.37 = installer-pc/rc-1837-128290 dbfac8b3, Report attaches Player log 6833fbb6; was v1.8.36 = installer-pc/rc-1836-128164 0e5ff892, Player log menu row cba84d94; was v1.8.35 = installer-pc/rc-1835-128004 61828d1f, hold log + PlayerClock + GH #155 opt-in rc-127959 429409b2; was v1.8.34 = installer-pc/rc-1834-127581 3aaa88bf, style meter + boss refill delay eaacf59d; was v1.8.33 = installer-pc/rc-1833-126836 23c07ffc, RC 105c1ee1 GH #153; was v1.8.32 = installer-pc/rc-1832-126689 09310fb0, RC bb4a83c3 GH #152; was v1.8.31 = installer-pc/rc-1831-126561 3cbe0f35, RC ea076751; was v1.8.30 ca444f88 = installer-pc/rc-1830-126419, RC 14abf0c0; was v1.8.29 4fa17c98 = installer-pc/rc-1829-126247 4fa17c98, RC 845382a4; was v1.8.28 9aac6ce7 = installer-pc/rc-1828-126154, RC b447510c; was v1.8.27 37ba8a0a = installer-pc/rc-1827-125580, RC 56a68936; was v1.8.26 030b9b61 = installer-pc/rc-1826-125285, RC 58fae5d4; was v1.8.25 c600620c = installer-pc/rc-1825-121820 427ca129, RC 5859c227; was v1.8.24 852642c3, v1.8.23 daa61c1d, v1.8.22 = main 3e6e730f = installer-pc/rc-1822on dd381ed2, regression #110443; was v1.8.21 29d49561, was v1.8.17 47505850, was v1.8.15 2e9efc04, v1.8.14 667edbe8). The old v1.7.67 pins (8fcb81b / 0b25b2b) predate
# every default flip and version bump since; bump RELEASE when a new release ships.
RELEASE = '801c76d25'  # try/30: "Fight again directly" works on 3.00.x too: the only addon_prefix drift is F_FRESHMISSION -> g_freshAt (FreshMissionTick and FightAgainDirect: Boss Rematch no longer calls the game's flag reset, which on 3.00.x also clears Shura battlefield fields, it clears the same flag row and three counters itself at offsets read from the game's code, fresh_mission_calc.h; every other line compared, no native request / pump / observer change); all other checks here and the ini checks passed on the old pin too; was c2062461f: feat/gear-everywhere: the gear guards moved into the Trips tool: the only addon_prefix drift is the two GearGate calls (mission + world, no keepgear::Guards); [Rematch] KeepGearInArenas left the ini, it is in the tool's own Nioh3Trips.ini (OWNER_INI); no native request / pump / observer change; every other ini value checked against the old pin too; was 6cc9a01b9: feat/fix-trips: Boss Rematch has no direct link to Training or the Trips tool's files left (training_svc.h, trips_client.h, the "match" service), says when its own trip starts and refuses gear-stripping arenas without protection; each drifted addon_prefix line read, the native request / pump / observer calls are the same; the ini checks passed on the old pin too; was 69b6f9d4b: feat/fresh-carnage: the only addon_prefix drift was request id 17 (kReqCarnage -> kReqRetired17 and its name string, Carnage Select is its own mod; no native request / pump / observer change); was 0d1585b03: 2.0.28 stack with both BR branches (trips layers 7f1cdac1e + G-br br-off-training 955741fde: Training's death / loot / finisher rows left Boss Rematch for Training's tab, rules 2 / 4; Training session state through Core ctx keys, TrCtxNow; reviewed, no native request / pump / observer change); was 7f1cdac1e: 2.0.28 RC + trips layers (rule 13: the trip lookups in rematch.cpp's addon_prefix - FightNow swap, ReturnInfo, XwPending, SetArenaOnlyNext, Preload/PreloadCancel, NativeEntryRoute/Result, the Training ini path - now go through the Trips tool's service, trips_client.h; reviewed, no native request / pump / observer change); was 25954023b (release/2.0.28-stack after F-sc; was a9f3e92cf: the only addon_prefix drift since was the Soul Cores DLC-lock block, ItemDlcFlags / DlcLockCoreItem + sc_logic_bind.h, moving to Nioh3SoulCores in S25 73fb4bbd0, MOD_VERSION 2.0.28 / ADDON_VERSION 1.5.6); was d2baafd6 (1.9.19) + the 8359ad28 rewrite pin since v2.0.0. Accepted with this bump (all shipped in v2.0.0-v2.0.27 or reviewed for 2.0.28): Layout-2 rematch.cpp (G_WAVEMGR, any-build offsets QueueSlotSize / ChEmakiOff / GameStateOff / EmakiRec*, DLC2 cover anchors, Fight again direct route), 2.0.28 moves out of rematch.cpp (FindMissionRecord / HasDLC gate -> common/dlc_read.h, Carnage start -> Training tr_carnage.h, Boss Rush -> Nioh3BossRush, bossstance through Nioh3Training_GetSlotStance), [Rematch] Enable gone (B8), ini defaults below.
# The Layout-2 rewrite pin (8359ad28) was dropped as its comment asked: v2.0.0 was the first release cut from the rewrite, so
# RELEASE is a Layout-2 commit and every protected section is read from it (mod/bossrush/one/rematch.cpp, menu.cpp + menu/*.h).
# v1.8.22 loading fix ON by default (PC2 #109923, Ally #110220; RC is a key of Nioh3Streaming.ini now)
INTENDED_FLIPS = {'Nioh3EngineFix': {('Patches', 'MeshletCap'): ('4', '0'),
                                    # docs/fix-audit.md: DL is the same result with less work; E1 and ESM1 change the picture and gain nothing
                                    ('Patches', 'DL'): ('0', '1'), ('Patches', 'X1'): ('0', '1'), ('Patches', 'E1'): ('1', '0'), ('Patches', 'ESM1'): ('1', '0')},  # back to the game's own number: no test or reason for 4 (docs/fps-threads.md)
                  'Nioh3BossRush': {('Rematch', 'Catalog'): ('Nioh3BossRematch_bosses.tsv', '')}}  # the boss list is the Bosses tool's. Before that: cleared at the 2.0.28 bump; RELEASE's inis now hold every earlier flip (EF RD 0->-1, PL 0->1, PrioFix 0->-1, GpuOpt Barriers 2->0 #180459 (the only one new since v2.0.27), PJ/PJH/AS/FgQueue/MW/AW/LW/Dred/...; BR SealExitEndPct / SealBodyOpacity)

# INTENDED_REMOVALS: shipped ini keys deliberately dropped since RELEASE; clear when RELEASE is bumped
# v1.9.33 (GH #269 4-core freezes) shipped PoolConsolidate = 0 again, so its old 0 -> -1 flip was removed from INTENDED_FLIPS.
# PENDING_DEFAULTS: a shipped value that disagrees with an INTENDED_FLIPS entry and still needs a maintainer decision. Printed as
# PENDING on every run (not silently skipped); remove the entry once the ini or the flip is changed.
PENDING_DEFAULTS = {}  # GpuOpt Barriers (#180459 flip 2 -> 0) was settled: the shipped ini ships 0 since the 2.0.28 stack
REPORTS_OWN = ({('Debug', k) for k in 'CrashDump CrashReport CrashTest CrashTestDelaySec Dred Heartbeat ForceCrashTest'.split()} |
               {('Report', k) for k in 'CrashUpload CrashUrl ShareData Open ReportBypass ReportUrl Url'.split()})  # 2.0.28: the Reports tool's, in Nioh3Reports.ini
TESTKIT_OWN = {('Debug', k) for k in ('Tour TourDwellSec TourPointsPerStage TourList TourPasses TourLoadTimeoutSec TourWarpTimeoutSec TourStartDelaySec '
                                     'TourSettleSec TourMinPointDist VirtualPad VirtualPadIdleReleaseSec InputRecord').split()}  # 2.0.28: the TestKit tool's, in Nioh3TestKit.ini
INTENDED_REMOVALS = {'Nioh3BossRush': {('Menu', 'Hotkey'), ('Menu', 'PadGesture'),  # its own menu window is gone: the mod menu is the only way in
                                            ('Training', 'Observe'), ('Training', 'Enable')},  # Boss Rematch and Training are separate mods: no Training group here
                     'Nioh3Training': {('ArenaSwap', 'HookFightNow')},  # it swapped the fights another mod asked the game for
                     'Nioh3EngineFix': {('ExtraPerf', 'XPOST'), ('ExtraPerf', 'SkipRenewFilter'), ('Debug', 'UiQuadMirror')} | REPORTS_OWN | TESTKIT_OWN}  # UiQuadMirror: now [Patches] UQ. 2.0.28 audit #6: camera effects off is CamKi's own ([CamKiProbe] CamEffectsOff); SkipRenewFilter never worked and repaired saved 0.46 % (docs/fps-gpu.md). Cleared at the 2.0.28 bump; already absent from RELEASE: EF Patches.FWP (#188110), General.AllowUnknownBuild (25ba3d5c9 any-build); BR General.Enabled, Rematch.Enable, Menu.Overlay (audit M20 / B8, new since v2.0.27)

def protected(engine):
    return {'engine_enum': section(engine, 'enum Id {', '#include "settings_catalog.h"'),
        'engine_order': section(engine, 'const OrderEnt kOrder[] = {', 'constexpr int kOrderN'),
        'exp_keys': re.findall(r'L"(\w+)"', re.search(r'kExpIniKey\[\w*\] = \{(.*?)\};', engine, re.S)[1]),
        'remote': section(engine, 'int FindItem(', 'void ProcessRemote()')}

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

def in_order(old, new):
    """every line of old is in new, in the same order; new may have more"""
    it = iter(new)
    return all(any(o == n for n in it) for o in old)

# Boss Rematch's engine without its menu: the mission start, the clear guard, the requests, the pump, the observers, the pipe. Each file is
# compared with itself in REMATCH_PIN (that nothing changed when rematch.cpp was split into these files is proven once in
# docs/engineer/rematch-split): lines may be added, no line may change, move or go, unless REMATCH_CHANGED names it.
REMATCH_PIN = '75d0f63dd'  # was 94f61592c (Training taken out of the engine), before that 581c5dd0e (the split into these files). Moved once, on purpose: this commit
                           # moves the start of a Picture Scroll into the Trips tool, which removes whole functions. From here on every changed or removed line counts again.
REMATCH_FILES = ['rematch'] + ['rm_' + n for n in 'say start rows attempt calls level warp waves fight scroll cover again arena commands'.split()]
# (rm_endbox is no longer in this list: its hooks are in the Trips tool, tools/trips/trips_gate_box.h, with their tests in trips_gate_test.c;
# what is left only asks that tool for the gate: bossrush/one/tests endbox_test.cpp)
REMATCH_CHANGED = [
    ('rematch.cpp', 'g_match.store(MatchNext(g_match.load(), MatchModeOf(ReplayIn(), FightOn(), PracticeOwned()), t));',
     ['g_match.store(MatchNext(g_match.load(), MatchModeOf(ReplayIn(), FightOn() || ReachFighting(), PracticeOwned()), t));'],
     'a boss without a mission is a fight of ours too (rm_reach.cpp): its trip is the Trips tool\'s'),
    ('rm_arena.cpp', 'if (r.atFight) return nullptr;', ['if (r.atFight || ReachRow(row)) return nullptr;'], 'the same: he has no shrine to start from'),
    ('rematch.cpp', 'const bool now = StateNow() != kIdle || PhaseNow() != aNone || NativeGateMission() || WavesGateNow();',
     ['const bool now = StateNow() != kIdle || PhaseNow() != aNone || NativeGateMission() || WavesGateNow() || ResumeHold().armed.load() != 0;'],
     'the save hold counts as a match: another mod that starts a trip from under it would record the boss mission as home'),
    ('rm_attempt.cpp', 'return g_saveWrite(dir, name, buf, size, err);', ['return SwSave(&g_writers, g_saveWrite, dir, name, buf, size, err);'],
     'the same call, and its result is kept: a trip starts only from a save that was written'),
    ('rm_attempt.cpp', 'return g_backupWrite(a, b, c, n);', ['return SwBackup(&g_writers, g_backupWrite, a, b, c, n);'], 'the same'),
    ('rm_scroll.cpp', 'for (const Row& r : Rows())', ['for (const Row& row : Rows())'], 'only a new name: the inner r hid the outer r (warning C4456)'),
    ('rm_scroll.cpp', 'if (r.route == rcore::kE && r.emakiIndex == got) name = r.name;', ['if (row.route == rcore::kE && row.emakiIndex == got) name = row.name;'], 'the same'),
    ('rm_rows.cpp', 'const std::wstring cpath = Beside(L"Catalog", L"Nioh3BossRematch_bosses.tsv");',
     ['wchar_t own[MAX_PATH] = {};', 'GetPrivateProfileStringW(L"Rematch", L"Catalog", L"", own, MAX_PATH, IniPath());'],
     'the boss list is the Bosses tool\'s, one for all boss mods; [Rematch] Catalog may still name a file of the player\'s own'),
    ('rm_rows.cpp', 'if (!ReadText(cpath, text) || rcore::ParseCatalogue(text, g_rows, kMaxRows) <= 0) {',
     ['const bool mine = own[0] && ReadText(Beside(L"Catalog", L""), text) && rcore::ParseCatalogue(text, g_rows, kMaxRows) > 0;',
      'if (!mine && (!n3cat::CatalogueText(N3ToolCore(), text) || rcore::ParseCatalogue(text, g_rows, kMaxRows) <= 0)) {'], 'the same'),
    ('rm_rows.cpp', 'Log("Rematch: off - catalogue %ls not found or without id/name/route columns", cpath.c_str());', ['Log("Rematch: off - no boss catalogue from the Bosses tool");'], 'the same'),
    ('rm_rows.cpp', 'const std::vector<N3TripArenaPoint> pts = BrTripsArenaPoints();', ['const int nt = n3cat::FillArenaPoints(BrTrips(), g_rows);'],
     'the same list and rule, in common/arena_points.h for all boss mods'),
    ('rm_rows.cpp', 'int nt = 0;', [], 'the same'),
    ('rm_rows.cpp', 'for (const N3TripArenaPoint& p : pts) nt += rcore::ApplyTrainingArena(p.mission, p.pos, p.kind, g_rows);', [], 'the same'),
    ('rm_rows.cpp', 'if (nt) Log("Rematch: %d rows without an arena point take it from the Trips tool\'s arena list (%zu points)", nt, pts.size());', [], 'the same: one log line for both cases'),
    ('rm_rows.cpp', 'else if (pts.empty()) Log("Rematch: no arena list from the Trips tool: rows without their own arena point have no Fight now in the arena");', [], 'the same'),
    ('rm_cover.cpp', 'if(RequestWord() || RequestPending()){g_cover.End(transition_cover::Failed,"Another request is pending; no transition request sent");return true;}',
     ['if(RequestWord() || RequestPending()){g_cover.End(transition_cover::Failed,"Another request is pending; no transition request sent",g_cover.kNotStarted);return true;}'],
     'the same end; the player reads plain words, the old text is for the log'),
    ('rm_cover.cpp', 'if(const char* why=Gates(s,false)){g_cover.End(transition_cover::Failed,why);return true;}',
     ['if((s.st[3]||s.st[4]) && Ms()-g_cover.requestedAt<2000)return true;', 'if(const char* why=Gates(s,false)){',
      'g_cover.End(transition_cover::Failed,why,say);return true;', '}'],
     'the same gate and end, with plain words; before it, up to 2 s for the pause of the menu the match was picked in to end'),
    ('rm_cover.cpp', 'g_cover.End(transition_cover::Failed,"Leave this dojo before starting another boss match");return true;',
     ['g_cover.End(transition_cover::Failed,"Leave this dojo before starting another boss match","Leave this dojo before you start another boss match.");return true;'],
     'the same end, with a text for the player'),
    ('rm_cover.cpp', 'snprintf(out.reason,sizeof(out.reason),"%s",g_cover.reason);return true;',
     ['snprintf(out.reason,sizeof(out.reason),"%s",g_cover.say);', 'return true;'],
     'the menu shows this to the player: the plain text, no longer the log text'),
    ('rm_start.cpp', 'case brmenu::kHotkey: addon::ui::SetMenuKeys(setting_ui::Wide(t).c_str(), -1); break;', [], 'its own menu window and that window\'s key and pad gesture are gone'),
    ('rm_start.cpp', 'case brmenu::kPadGesture: addon::ui::SetMenuKeys(nullptr, brmenu::FlagOf(t, true) ? 1 : 0); break;', [], 'the same'),
    ('rm_start.cpp', '#include "rm_endbox.h"', [], 'the two hooks of the end gate are the Trips tool\'s; rm_endbox.cpp asks it each tick'),
    ('rm_start.cpp', 'InstallEndBox();', [], 'the same'),
    ('rm_start.cpp', 'PrepareResumeHold();', ['PrepareResumeHold();', 'PrepareAmritaKeep();'], 'a death in a Boss Rush fight costs no Amrita (rm_amrita.cpp)'),
    ('rm_attempt.cpp', ['uint8_t ResumeSaveWrite(void* dir, void* name, void* buf, uint32_t size, uint32_t* err) {',
      'if (ResumeSkipNow()) {'],
     ['uint8_t ResumeSaveWrite(void* dir, void* name, void* buf, uint32_t size, uint32_t* err) {',
      'const bool held = ResumeSkipNow();',
      'g_saveHeld.store(held);',
      'if (held) {'],
     'the same hold, and it is remembered: the rolling backup of 3.00.x goes with its save'),
    ('rm_attempt.cpp', ['uint8_t ResumeBackupWrite(void* a, void* b, void* c, uint32_t n) {',
      'if (ResumeSkipNow()) {',
      'g_resume.skipped.fetch_add(1);',
      'g_resume.entered.store(1);',
      'return 1;',
      '}',
      'return SwBackup(&g_writers, g_backupWrite, a, b, c, n);',
      '}'],
     ['template <int I> uint8_t ResumeBackupWrite(void* a, void* b, void* c, uint32_t n) {',
      'return SwBackup(&g_writers, g_backupWrite[I], a, b, c, n);',
      '}'],
     'no longer held: the game has deleted BACKUP.BIN by then and writes it again from the file on the disk; held, the player had none'),
    ('rm_attempt.cpp', ['if (!g_saveWrite || !g_backupWrite) Log("Rematch: resume hold is incomplete (a save writer was not hooked)");'],
     ['if (!g_holdOk) Log("Rematch: resume hold is incomplete (a save writer was not hooked): no boss match starts");'],
     'every way to write a save must be held, or no boss match starts'),
    ('rm_attempt.cpp', 'BackupWriteFn g_backupWrite = nullptr;', ['BackupWriteFn g_backupWrite[2] = {};'], 'behind each of the two calls can stand its own hook of another mod'),
    ('rm_attempt.cpp', ('auto findUniqueCallTo = [&](uintptr_t target, int& count) -> uint8_t* {', 'g_backupWrite = (BackupWriteFn)(backupOrig ? backupOrig : backupOrig2);'),
     ['const char* const why = InstallSaveHooks(&what);', 'g_holdOk = !why;'],
     'the save writer is found by its place, no longer by where it leads: Trips or the TestKit may hold it already. All hooks or none (save_hook.h, tests/test_save_hook.py)'),
    ('rm_waves.cpp', ['std::atomic<uint32_t> g_unbeaten{0};',
      'std::atomic<int> g_unbeatenSeen{0}, g_unbeatenVetoes{0};',
      'ULONGLONG g_unbeatenAt = 0;',
      'uint8_t g_unbeatenClear0 = 0xFF;'],
     ['CgState g_unbeaten{};'],
     'the rule is common/clear_guard.h, one for all boss mods (common/tests/clear_guard_test.c)'),
    ('rm_waves.cpp', ['bool VetoClear(int) {',
      'const uint32_t m = g_unbeaten.load();',
      'uint64_t g = 0, ms = 0;',
      'uint32_t run = 0;',
      'if (!Rd(at::MissionMgr(), g) || !g || !Rd(g + 8, ms) || !ms || !Rd(ms + 0x28, run)) run = g_runningMission;',
      'fight::ConfirmNativeWin(run);',
      'if (!m || run != m) return false;',
      'g_unbeatenVetoes.fetch_add(1);',
      'Log("Rematch: UNBEATEN 0x%04X: the game\'s mission-clear call was SKIPPED (boss beaten in a Boss Match of a mission this save has not cleared; no clear/unlock/story write) (#256)", m);',
      'return true;',
      '}'],
     ['bool VetoClear(int) {',
      'uint64_t g = 0, ms = 0;',
      'uint32_t run = 0;',
      'if (!Rd(at::MissionMgr(), g) || !g || !Rd(g + 8, ms) || !ms || !Rd(ms + 0x28, run)) run = g_runningMission;',
      'fight::ConfirmNativeWin(run);',
      'if (!CgSkips(&g_unbeaten, run)) return false;',
      '++g_unbeaten.skipped;',
      'Log("Rematch: UNBEATEN 0x%04X: the game\'s mission-clear call was SKIPPED (boss beaten in a Boss Match of a mission this save has not cleared; no clear/unlock) (#256)", run);',
      'return true;',
      '}'],
     'the rule is common/clear_guard.h, one for all boss mods (common/tests/clear_guard_test.c); the story has its own calls, held in VetoProgress'),
    ('rm_waves.cpp', ['g_clearGuardOk = InstallVeto("Mission::SetMissionClearFlag", &VetoClear, &why);'],
     ['g_clearGuardOk = true;',
      'for (int i = 0; i < CG_NCALLS && g_clearGuardOk; ++i) g_clearGuardOk = InstallVeto(calls[i], i ? &VetoProgress : &VetoClear, &why);'],
     'the story and quest calls of the script are held too'),
    ('rm_waves.cpp', ['void UnbeatenArm(uint16_t id, const char* row) {',
      'g_unbeatenClear0 = ClearByte(id);',
      'g_unbeatenSeen.store(0);',
      'g_unbeatenVetoes.store(0);',
      'g_unbeatenAt = Ms();',
      'g_unbeaten.store(id);',
      'Log("Rematch: UNBEATEN 0x%04X (%s) armed: clear byte now 0x%02X; the game\'s clear call is skipped while this mission runs", id, row, g_unbeatenClear0);',
      '}'],
     ['void UnbeatenArm(uint16_t id, const char* row) {',
      'CgArm(&g_unbeaten, id, ClearByte(id), (uint32_t)Ms());',
      'Log("Rematch: UNBEATEN 0x%04X (%s) armed: clear byte now 0x%02X; the game\'s clear call is skipped while this mission runs", id, row, g_unbeaten.clear0);',
      '}'],
     'the rule is common/clear_guard.h, one for all boss mods (common/tests/clear_guard_test.c)'),
    ('rm_waves.cpp', ['void UnbeatenTick(const Snap& s, ULONGLONG t) {',
      'if (s.msOk) g_runningMission = s.ms28;',
      'const uint32_t m = g_unbeaten.load();',
      'if (!m) return;',
      'if (s.msOk && s.ms28 == m) {',
      'if (!g_unbeatenSeen.exchange(1)) Log("Rematch: UNBEATEN 0x%04X: the mission is running (guard active)", m);',
      'return;',
      '}',
      'const bool left = g_unbeatenSeen.load() && s.msOk && s.ms28 != m;',
      'const bool never = !g_unbeatenSeen.load() && t - g_unbeatenAt > 180000 &&',
      's.msOk && s.queueOk && !s.st[2] && PhaseNow() == aNone;',
      'if (!left && !never) return;',
      'const uint8_t c = ClearByte((uint16_t)m);',
      'g_unbeaten.store(0);',
      'g_mjArm = 0;',
      'Log("Rematch: UNBEATEN 0x%04X disarmed (%s): %d clear call(s) skipped; clear byte before 0x%02X after 0x%02X -> %s", m,',
      'left ? "left the mission" : "mission never loaded", g_unbeatenVetoes.load(), g_unbeatenClear0, c,',
      'c == 0xFF ? "unreadable" : (c & 1) == (g_unbeatenClear0 & 1) ? "save progress unchanged" : "WARNING the clear changed");',
      '}'],
     ['void UnbeatenTick(const Snap& s, ULONGLONG t) {',
      'if (s.msOk) g_runningMission = s.ms28;',
      'const uint32_t m = g_unbeaten.mission;',
      'if (!m) return;',
      'const bool quiet = s.queueOk && !s.st[2] && PhaseNow() != aAwaitLoad;',
      'const int ev = CgStep(&g_unbeaten, (uint32_t)t, s.msOk, s.ms28, quiet && (g_unbeaten.seen || PhaseNow() == aNone));',
      'if (ev == CG_RUNS) Log("Rematch: UNBEATEN 0x%04X: the mission is running (guard active)", m);',
      'else if (ev != CG_NONE) UnbeatenOver(m, ev == CG_LEFT ? "left the mission" : "mission never loaded");',
      '}'],
     'the rule is common/clear_guard.h, one for all boss mods (common/tests/clear_guard_test.c); its end is UnbeatenOver'),
    ('rm_rows.cpp', 'const char* DlcLockForRow(int row) { return DlcLockMission(MissionIdOfRow(row)); }',
     ['const char* DlcLockForRow(int row) {',
      'if (row >= 0 && (size_t)row < g_rows.size() && g_rows[(size_t)row].route == rcore::kE) return N3ScrollDlcWhy(g_rows[(size_t)row].emakiIndex, OwnsDlcBit(8), OwnsDlcBit(9));',
      'return DlcLockMission(MissionIdOfRow(row));',
      '}'],
     'three Picture Scroll arenas stand on a map of DLC 1 and need it (common/dlc_own.h); every other row asks as before'),
    ('rm_commands.cpp', 'sscanf_s(line, "%31s %63s", cmd, (unsigned)sizeof(cmd), arg, (unsigned)sizeof(arg));', ['sscanf(line, "%31s %63s", cmd, arg);'],
     'the runtime this is built with does not take the sizes of sscanf_s, a pipe command crashed the game (040467f7a); the widths still hold both back'),
    ('rematch.cpp', ['const Nioh3CoreApi* c = N3ToolCore();', 'if (!NIOH3_CORE_HAS_V4(c) || !c->ctx_set) return;'],
     ['const auto* gs = (const N3GameStateApi*)N3SvcGet(N3ToolCore(), N3_GAMESTATE_SVC, 3);',
      'if (!gs || !N3_SVC_HAS(gs, N3GameStateApi, match_held_set) || !gs->match_held_set) return;'],
     'a206a9546: "a match is held" goes through the Game State tool, no longer through a key in Core'),
    ('rematch.cpp', 'c->ctx_set(N3CTX_MATCH_HELD, now ? (int64_t)t : 0);', ['gs->match_held_set(now ? 1 : 0);'], 'the same; the tool puts the time on it'),
    ('rm_attempt.cpp', ['const Nioh3CoreApi* c = N3ToolCore();', 'if (c && c->ctx_get && N3SessStampLive(c->ctx_get(N3CTX_FIGHT_HELD, 0), GetTickCount64(), N3SESS_FRESH_MS)) return true;'],
     ['const auto* gs = (const N3GameStateApi*)N3SvcGet(N3ToolCore(), N3_GAMESTATE_SVC, 3);',
      'if (gs && N3_SVC_HAS(gs, N3GameStateApi, fight_held_on) && gs->fight_held_on && gs->fight_held_on()) return true;'],
     'a206a9546: the same for "a fight is held"'),
]  # (file, line or run of lines in REMATCH_PIN, or (its first, its last line), its lines now, why)

# Boss Match became One boss, a part of Boss Rush: the files are one folder deeper, the module's name in calls is Boss Rush's, and what the player
# reads does not name the old mod. Nothing else may differ through the move.
ONE_BOSS_WORDS = [('"Boss Matches: direct', '"Direct'), ('"Boss Match difficulty: ', '"Journey: '), ('%s: Boss Match difficulty %s', '%s: Journey %s'),
    ('"online session: Boss Match sync removed" : "Boss Match ended"', '"online session: sync removed" : "the fight is over"'),
    ('the chosen Boss Match difficulty', 'the chosen Journey'), ('"Boss match refused: ', '"Not started: '), ('"Boss Matches: pick ', '"Pick '),
    ('"Boss Matches: replay', '"Replay'), ('"Boss Matches: into', '"Into'), ('"Boss Matches: to the', '"To the'), ('"Boss Matches: starting', '"Starting'),
    ('"Boss Matches: the ', '"The '), ('"Boss Matches: online', '"Online'),
    ('next Boss Match load', 'next fight'), ('after the boss match. Pray', 'after the boss fight. Pray'), ('The boss match was not started', 'The boss fight was not started'),
    ('another boss match."', 'another boss fight."'), ('"Boss Matches self-test:', '"One boss self-test:')]

def moved_to_boss_rush(line):
    line = re.sub(r'^#include "\.\./', '#include "../../', line)
    line = re.sub(r'(PSkip_Off\(|sizeof kMatchSvc, )"BossRematch"', r'\1"BossRush"', line)
    for old, new in ONE_BOSS_WORDS:
        line = line.replace(old, new)
    return line

def rematch_ok(name, pin, now):
    pin = code_lines(pin)
    for file, old, new, _ in REMATCH_CHANGED:
        if file == name:
            run = [old] if isinstance(old, str) else old
            if isinstance(old, tuple):
                assert [pin.count(l) for l in old] == [1, 1], ('REMATCH_CHANGED: not exactly once in REMATCH_PIN', name, old)
                run = pin[pin.index(old[0]):pin.index(old[1]) + 1]
            at = [i for i in range(len(pin)) if pin[i:i + len(run)] == run]
            assert len(at) == 1, ('REMATCH_CHANGED: not exactly once in REMATCH_PIN', name, old)
            pin[at[0]:at[0] + len(run)] = new
    return in_order([moved_to_boss_rush(l) for l in pin], code_lines(now))

def tree(path):
    return (ROOT / path).read_text(encoding='utf-8').replace(chr(13) + chr(10), chr(10))

def without_moved(text, ids, elsewhere=()):
    # The release's remote code minus the cases of rows whose place in the menu a section fills now (menu/sections.h kPlaces; moved_rows
    # checks that Engine Fix's section has each of them). A case shared with rows that stay only loses the moved label. A parameter
    # nothing uses any more after that may go too.
    if not ids:
        return text
    # Two more shapes: "if (id == kX) { ... }" (IsEp(id) = the kEp rows, IsExp(id) = the kX switches, moved_rows: all of them),
    # and the hidden kPam, whose row was never shown, so that
    # no 'menu set' ever reached its code (its key ParticleAmount is saved and read by Engine Fix's section).
    gone = set(ids) | ({'kPam'} if 'kEp7' in ids else set())
    kept, block = [], False
    for line in code_lines(text):
        one = re.fullmatch(r'if \((?:id == (k\w+)|(IsEp|IsExp)\(id\))\) \{', line)
        if one and (one[1] in gone or (one[2] == 'IsEp' and 'kEp0' in ids) or (one[2] == 'IsExp' and any(i.startswith('kX') for i in ids))):
            block = True
        if not block:
            kept.append(line)
        elif line == '}':
            block = False
    ids = gone
    out, skip = [], False
    for line in kept:
        name = re.fullmatch(r'if \(!strcmp\(want, "\w+"\)\) return (k\w+);', line)  # a second name 'menu set' knew the row by
        if name and name[1] in elsewhere:  # only with the row itself in another mod; a place in this menu keeps every name
            continue
        found = re.findall(r'\bcase (k\w+):', line)
        if found:
            skip = all(i in ids for i in found)
            if not skip:
                for i in found:
                    if i in ids:
                        line = line.replace(f'case {i}: ', '')
        if not skip:
            out.append(line)
        elif line.endswith('return true;') or line == 'break;':
            skip = False
    text = '\n'.join(out)
    a = text.index('static void RemoteSet(')
    b = text.index('void RunRemote(', a)
    if not re.search(r'\bo\.', text[a:b]):
        text = text[:a] + text[a:b].replace(', osd::OverlaySettings& o)', ')') + text[b:].replace(
            'osd::OverlaySettings& o = osd::Overlay();\n', '', 1).replace('RemoteSet(q, id, cur, o);', 'RemoteSet(q, id, cur);', 1)
    return text

def moved_rows(read=tree):
    # Id -> anchor of the rows Engine Fix's own section gives. Each must really be there, or its row and its 'menu set' are gone.
    src = ROOT / 'mod/Nioh3EngineFix/src'
    places = dict(re.findall(r'\{(k\w+), "(\w+)"\}', section(read(menu_src.FOLDERS['menu'] + '/menu/sections.h'), 'kPlaces[] = {', '};')))
    rows = ''.join(p.read_text(encoding='utf-8') for p in sorted(src.glob('ef_rows_*.cpp')))
    for i, name in places.items():
        assert re.search(r'[{(]\{\d+, "' + name + '", "', rows), ('no row for the place', i, name)
    if any(i.startswith('kX') for i in places):  # they move together: the shared code for them goes at once
        ids = re.findall(r'\bkX\w+', re.sub(r'//.*', '', section(read('mod/tools/menu/menu/items.h'), 'enum Id {', '};')))
        owned = re.findall(r'\{(k\w+), ', section(read('mod/tools/menu/menu/sections.h'), 'kOwnedIds[] = {', '};'))
        assert not set(ids) - set(places) - set(owned), ('switches nobody has', set(ids) - set(places) - set(owned))
    return places

def owned_ids():
    # Engine Fix rows another mod owns now (menu/sections.h kOwnedIds): the owner's row stands in their place, their 'menu set' is gone
    return re.findall(r'^    \{(k\w+), "', section(tree('mod/tools/menu/menu/sections.h'), 'kOwnedIds[] = {', '};'), re.M)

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

def menu_unit(read=tree, src=menu_src.FOLDERS['menu'] + '/'):
    # rewrite M2/M9: menu.cpp is split into menu/*.h pieces that it #includes in order; inline them back so the
    # protected sections and feature checks read the same single translation unit as the release menu.cpp. The only
    # path change inside a piece is the catalog include (menu/items.h names it from its own folder;
    # since 2.0.28 menu/catalog.h, the menu's own rows and the places of all).
    # read = tree (working copy) or lambda p: content(ref, p) (a pinned commit, with the folder the menu had there).
    piece = lambda m: re.sub(r'#include "(?:[./\w]*/settings_)?catalog\.h"', '#include "settings_catalog.h"', read(src + m.group(1)))
    return re.sub(r'^#include "(menu/[\w.]+)"[^\n]*$', piece, read(src + 'menu.cpp'), flags=re.M)

# Tools plan S25: the soul core settings left Nioh3BossRematch.ini for Nioh3SoulCores.ini (mod/soulcores). Same keys and values: they count as the Boss Rematch ini's for these checks.
def soul_cores_moved(section, key):
    s, k = section.lower(), key.lower()
    return s in ('spirit', 'soulcore') or s.startswith('seal') or (s == 'menu' and k.startswith('soulcoreoverlay'))

# Performance split: the Shader Optimizer has its own shipped ini. Same keys and values; [Shaders] FileSwap has no menu row (there as in iniOnly).
def fps_shaders_moved(section, key):
    return section in ('ShaderSwap', 'ShaderHot')

MOVED_INI = {'Nioh3BossRush': [('mod/soulcores/Nioh3SoulCores.ini', soul_cores_moved)],
             'Nioh3EngineFix': [('mod/fpsshader/Nioh3FpsShaders.ini', fps_shaders_moved)]}
MOVED_HIDDEN = {'Nioh3EngineFix': {('Shaders', 'FileSwap'): 'mod/fpsshader/Nioh3FpsShaders.ini'}}  # moved keys without a menu row: only the default is checked

# Performance split: a mod that owns catalog rows ("owner") ships them in its own ini. "ownerIniOnly" lists the hand-edited keys
# without a menu row. The ini holds exactly those keys, none of them is left in the engine's ini, and the values still count
# against RELEASE below, so a move can not change what a player has.
OWNER_INI = {'FramePacing': 'mod/framepacing/Nioh3FramePacing.ini',
             'Streaming': 'mod/streaming/Nioh3Streaming.ini',
             'Diagnostics': 'mod/diagnostics/Nioh3Diagnostics.ini',
             'Saves': 'mod/saves/Nioh3Saves.ini',
             'Menu': 'mod/tools/menu/Nioh3Menu.ini',
             'GameState': 'mod/tools/gamestate/Nioh3GameState.ini',
             'SkipLoadPrompt': 'mod/skiploadprompt/Nioh3SkipLoadPrompt.ini',
             'Trips': 'mod/tools/trips/Nioh3Trips.ini'}

def check_gamestate_row():  # a C tool: its menu row (gs_row.h) has the catalog's texts by hand
    row = next(r for r in CATALOG['Nioh3EngineFix']['settings'] if r.get('owner') == 'GameState')
    text = (ROOT / 'mod/tools/gamestate/gs_row.h').read_text()
    for part in ('GS_ROW_LABEL "' + row['label'] + '"', 'GS_ROW_HELP "' + row['help'] + '"', 'g_gsRowValue[64] = "' + row['default'] + '"',
                 '"' + row['section'] + '.' + row['key'] + '"'):
        assert part in text, 'gs_row.h and catalog.json differ: ' + part
check_gamestate_row()

def owner_values(mod, data, values):
    for owner, path in OWNER_INI.items():
        rows = {(r['section'], r['key']) for r in data['settings'] if r.get('owner') == owner}
        only = {tuple(k.split('.', 1)) for k in data.get('ownerIniOnly', {}).get(owner, [])}
        if not rows and not only:
            continue
        text = (ROOT / path).read_text()
        own = ini_values(text)
        # A key can be shown as a comment ("; OffsetX = 0"): a missing key means something of its own there (the counter's corner default).
        noted = {k for k in (rows | only) - set(own) if re.search(r'^;\s*%s\s*=' % re.escape(k[1]), text, re.M)}
        assert not rows & only, (mod, owner, 'ownerIniOnly key also has a menu row', rows & only)
        assert set(own) | noted == rows | only, (mod, owner, 'its ini and its catalog keys differ', (set(own) | noted) ^ (rows | only))
        assert not set(own) & set(values), (mod, owner, 'a moved key is still in the old ini', set(own) & set(values))
        values.update(own)
        yield from only

def menu_ini_rule():
    # menu_ini.h N3Menu_Has() says at run time which ini a setting is in; Mod Forge and this test go by the catalog. Both must agree
    # on every known key, else a setting is saved where nothing reads it.
    data = CATALOG['Nioh3EngineFix']
    menu = {(r['section'], r['key']) for r in data['settings'] if r.get('owner') == 'Menu'} | {tuple(k.split('.', 1)) for k in data['ownerIniOnly']['Menu']}
    every = menu | {(r['section'], r['key']) for r in data['settings']} | {tuple(k.split('.', 1)) for k in data['iniOnly']}
    every |= set(ini_values((ROOT / 'mod/Nioh3EngineFix/Nioh3EngineFix.ini').read_text())) | {('Menu', 'NewKey')}
    menu.add(('Menu', 'NewKey'))
    rows = ''.join('{"%s","%s",%d},' % (s, k, (s, k) in menu) for s, k in sorted(every))
    with tempfile.TemporaryDirectory() as d:
        src, exe = Path(d) / 'rule.c', Path(d) / 'rule.exe'
        src.write_text('#include "%s"\n#include <stdio.h>\nstatic const struct { const char *s, *k; int menu; } R[] = {%s};\n'
                       'int main(void) { int bad = 0; for (unsigned i = 0; i < sizeof R / sizeof *R; ++i) if (N3Menu_Has(R[i].s, R[i].k) != R[i].menu) '
                       '{ printf("[%%s] %%s\\n", R[i].s, R[i].k); bad = 1; } return bad; }\n' % ((ROOT / 'mod/shared/menu_ini.h').as_posix(), rows))
        subprocess.run([sys.executable, '-m', 'ziglang', 'cc', '-target', 'x86_64-windows-gnu', '-O0', str(src), '-o', str(exe)], check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        assert r.returncode == 0, ('menu_ini.h and catalog.json disagree about', r.stdout)
    print(f'PASS: Nioh3Menu.ini rule, {len(menu)} menu keys of {len(every)}')

def main():
    subprocess.run([sys.executable, '-I', str(HERE / 'generate_catalog.py'), '--check'], cwd=ROOT, check=True)
    for mod, data in CATALOG.items():
        if not data['settings']:  # only shortcuts or quick profiles (test_catalog_blocks.py)
            continue
        own = {'Nioh3BossRush': 'mod/bossrush/Nioh3BossRematch.ini'}.get(mod, 'mod/' + mod + '/' + mod + '.ini')  # One boss's settings: Boss Match's until 2.0.28
        values = ini_values((ROOT / own).read_text())
        for path, moved in MOVED_INI.get(mod, []):
            extra = {key: v for key, v in ini_values((ROOT / path).read_text()).items() if moved(*key)}
            assert not set(extra) & set(values), (mod, 'a moved key is in both inis', set(extra) & set(values))
            values.update(extra)
        owner_only = set(owner_values(mod, data, values))
        rows = data['settings']
        ids = [(r['section'], r['key']) for r in rows]
        assert len(set(ids)) == len(ids), (mod, 'duplicate catalog keys')
        # iniOnly: shipped ini keys edited by hand only (reports, save files, VRS, crash/debug); no generated menu row (#97604)
        hidden = {tuple(k.split('.', 1)) for k in data.get('iniOnly', [])} | owner_only
        assert not hidden & set(ids), (mod, 'iniOnly key also has a menu row', hidden & set(ids))
        assert set(values) <= set(ids) | hidden, (mod, 'uncovered ini keys', set(values) - set(ids) - hidden)
        for key, path in MOVED_HIDDEN.get(mod, {}).items():
            assert key not in values, (mod, key, 'a moved key is in both inis')
            values[key] = ini_values((ROOT / path).read_text())[key]
        baseline = ini_values(content(RELEASE, own))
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
    original = protected(menu_unit(lambda p: content(RELEASE, p), 'mod/Nioh3EngineFix/src/'))
    actual = protected(menu_unit())
    new_ids = [i for i in entries(actual['engine_enum']) if i not in entries(original['engine_enum'])]
    for key, expected in original.items():
        if key in ADDITIVE:
            expected = re.sub(r'\{\s*(?:kClose|kPerfNote)\s*,[^}]*\},?|\b(?:kClose|kPerfNote)\b,?', '', expected).replace('"Save & exit"', '"Save"')  # gone: "Close menu", and the text-only "Game's own performance display"
            assert additive_ok(expected, actual[key]), ('protected source drift', key)
        elif key == 'remote':
            # the switches' own table gives their number now (kNumExp went to Engine Fix with the fixes): the same loop over all of them
            assert 'constexpr int kExpN = (int)(sizeof kExpIniKey / sizeof kExpIniKey[0]);' in menu_unit()
            expected = expected.replace('e < kNumExp;', 'e < kExpN;')
            assert remote_ok(without_moved(expected, {*moved_rows(), *owned_ids(), 'kClose'}, owned_ids()), actual[key], new_ids), ('protected source drift', key)
        else:
            assert actual[key] == expected, ('protected source drift', key)
    for name in ['rm_base.h'] + [n + e for n in REMATCH_FILES for e in ('.cpp', '.h')]:
        path = 'mod/bossrush/one/' + name
        assert rematch_ok(name, content(REMATCH_PIN, path), tree(path)), ('protected source drift', path)
    assert 'bool g_hostedUiAction=false;' in tree('mod/bossrush/one/rm_menu.cpp')  # a start from the hosted menu begins switched off
    # Prepare installs the hooks: only PSkip_ report lines may be added to it (#168787, fail-soft #163749)
    old, new = (code_lines(section(s, 'bool Prepare() {', '\n}\n')) for s in (content(REMATCH_PIN, 'mod/bossrush/one/rm_start.cpp'), tree('mod/bossrush/one/rm_start.cpp')))
    only = re.compile(r'^(char \w+\[\d+\];\s*snprintf\([^;]*\);\s*)?(if\s*\([^;]*\)\s*)?PSkip_\w+\([^;]*\);$')  # #168861: the added line is only the report
    extra = list((Counter(new) - Counter(l for o in old for l in next((n for f, x, n, _ in REMATCH_CHANGED if f == 'rm_start.cpp' and x == o), [o]))).elements())
    assert all(only.match(l) for l in extra), ('protected source drift', 'Prepare', [l for l in extra if not only.match(l)])
    assert not (ROOT / 'mod/bossrush/one/training.cpp').exists() and not any(r['section'] == 'Training' for r in CATALOG['Nioh3BossRush']['settings'])  # Training is its own mod
    # One boss has no version of its own: it says Boss Rush's
    rush = re.search(r'^Version=(\S+)', tree('mod/bossrush/manifest.ini'), re.M).group(1)
    assert '#define ADDON_VERSION "' + rush + '"' in tree('mod/bossrush/one/common/addon.h'), ('one/common/addon.h', 'version differs from manifest.ini', rush)
    # Engine Fix's own number is the one of its last build: an update of other mods leaves it (tools/fastrel/bump_release.py), but it is never ahead
    own = re.search(r'#define MOD_VERSION "([0-9.]+)"', tree('mod/Nioh3EngineFix/src/dllmain.cpp')).group(1)
    both = [[int(x) for x in v.split('.')] for v in (own, tree('release/VERSION').strip())]
    assert both[0][0] == both[1][0] and both[0] <= both[1], ('Engine Fix dllmain.cpp', 'version is not of this release', own)
    print('PASS: catalog/defaults, enum/order/keys/Remote semantics, native v4 routes/commands preserved, no Training group in Boss Rematch')

def merged_1201_present():
    # regression #157059: today's merged features must stay present (a later merge or a catalog regenerate must not drop them).
    menu = menu_unit()
    harness = tree('mod/Nioh3EngineFix/tests/menu_harness.cpp')
    # 8ae47264 / #156832: overlay hide gate = game menu signal or control-off bit 0 only; the stop flags (Practice freeze F9) keep overlays
    assert 'g_ovMenuGate = g.overlay ? 1 : 0;' in menu and 'g.overlay = on(N3GS_GATE_OVERLAY);' in tree('mod/common/game_gate_calc.h'), 'overlay gate'
    assert 'ovrule::Hide({g_ovMenuGate != 0, g_cfg.ovMenuHide != 0, IsOpen(), g_cfg.ovModMenuHide != 0}' in menu, 'OverlaysHidden reads the overlay gate and both switches'
    assert 'regression #157059 (8ae47264' in harness, 'menu_harness PauseDetect stop-flag case'
    row = next((r for r in CATALOG['Nioh3EngineFix']['settings'] if (r['section'], r['key']) == ('Menu', 'HideOverlaysInGameMenus')), None)
    assert row and row['default'] == '1' and row['mode'] == 'MenuLive', 'HideOverlaysInGameMenus catalog row (4b1802ac)'
    row = next((r for r in CATALOG['Nioh3EngineFix']['settings'] if (r['section'], r['key']) == ('Menu', 'HideOverlaysInModMenu')), None)
    assert row and row['default'] == '1' and row['mode'] == 'MenuLive', 'HideOverlaysInModMenu catalog row'
    # 9ea897ab / #155320 #155516: restart note first, long value column shared by clip and draw
    rows = tree('mod/Nioh3EngineFix/src/ef_rows_gpu.cpp')  # the Preset row is Engine Fix's section's
    assert 'const char* name = extraperf::PresetName(m);' in rows and '"Restart needed: %s", name)' in rows and '(restart needed)' not in rows and '(restart needed)' not in menu, 'preset Restart needed text'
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
    gate = tree('mod/tools/trips/trips_gate.h')
    # tools batch B: the Style Meter reads both from its own Nioh3StyleMeter.ini (code default 1); the Return object's pad read keeps PadPollFast
    # in Nioh3Training.ini [StyleMeter] (shipped 1, carried by ini_defaults_gen.h): training_pump.h reads it and writes it into the Trips tool.
    for k, var in (('PadPollFast', 'g_cfg_sm_padfast'), ('KeyScanFast', 'g_cfg_sm_keyfast')):
        assert re.search(r'%s = \(int\)GetPrivateProfileIntA\("StyleMeter", "%s", 1, ini\)' % (var, k), game), ('ini read default 1 missing', k)
    assert re.search(r'^PadPollFast\s*=\s*1\s*$', sm.group(1), re.M), 'shipped Nioh3Training.ini [StyleMeter] lacks PadPollFast = 1 (#170341)'
    assert re.search(r'\{L"StyleMeter", L"PadPollFast", L"1"', gen), 'ini_defaults_gen.h lacks PadPollFast default 1'
    assert 'g_tp_gate->pad_fast = (int)GetPrivateProfileIntA("StyleMeter", "PadPollFast", 1, ini) ? 1 : 0;' in tree('mod/training/training_pump.h'), 'Training reads PadPollFast (default 1)'
    # meter fast paths (pad snapshot, key scan only after events)
    assert 'if (g_cfg_sm_padfast) N3PadTick(&p, g_sm_feedSeq); else N3PadRead(&p, N3IN_PAD_NOW);' in game, 'style meter PadPollFast path'
    assert 'if (g_cfg_sm_keyfast) { SmKeysNow(' in game, 'style meter KeyScanFast path'
    # cbc8734f / #170264: Return gate pad reads share one snapshot per tick (from the Input tool); all 4 slots at every read for PadPollFast = 0
    assert 'if (g_tgc.pad_fast) N3PadTick(&p, ++tick); else N3PadRead(&p, N3IN_PAD_NOW);' in gate and '(TgButtons() & g_tgc.open_btn) != 0' in gate, 'Return object: per-tick snapshot'
    if os.name != 'nt':
        print('SKIP: padpoll/keyscan unit tests (Windows programs); PadPollFast/KeyScanFast text checks passed')
        return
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
    assert re.search(r'int b = \d+, pp = 1,', tree('mod/shared/ef/cpucaves.h')), 'PP fallback is not 1'
    assert 'set.pp = c.num(L"Patches", L"PP", set.pp);' in tree('mod/perf/cpucaves.cpp'), 'PP ini read missing'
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
    assert 'pj::Wanted(c.iniPath, platform::IsWine())' in tree('mod/Nioh3EngineFix/src/ef_early.cpp'), 'Wanted() lacks the Wine flag'
    assert '{"Patches", "PL", "1"},' in tree('mod/Nioh3EngineFix/src/menu_shipped_defaults.h'), 'menu shipped default PL is not 1'
    for cat in ('mod/settings/catalog.json',):
        rows = [r for r in json.loads(tree(cat))['Nioh3EngineFix']['settings'] if (r['section'], r['key']) == ('Patches', 'PL')]
        assert len(rows) == 1 and rows[0]['default'] == '1', (cat, 'PL default is not 1')
    print('PASS: EF PL default 1 in shipped ini, code fallback, menu defaults and catalogs; off on Wine')

if __name__ == '__main__':
    main()
    merged_1201_present()
    padfast_keyfast_present()
    pp_p1e7_default_on()
    pl_default_on()
    menu_ini_rule()
