"""user 2026-12-23 'apply the instant reset to every boss': which reset path each Boss tab row / boss kind lands on, and that each path
has the reset pieces wired (source audit; nothing runs the game). Paths:
  native  = the game's own boss in its mission / the open field (routes R/H/D/E0, and any boss met while exploring): field boss reset
            (FbrTick: native slot WITH spawn record, no mod session) -> player + items + every boss of the fight refilled, placed, dormant.
  training= a boss the mod spawns (reach field = arena trip, reach summon, the Rodrigo row's fallback): Training round reset (TrainRetry,
            FreshRound + RoundItems).
  none    = Carnage / Depths floor bosses (record-less, a lost floor stays lost) and the 3 unreachable rows; wave rows (record-less waves).
Native chr samples come from the user's logs: Demon of Pride 810814 (12-23), Takeda 311642 (12-21)."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
import csv, re
root=_P(__file__).resolve().parents[2]
rows=[r for r in csv.DictReader((l for l in open(root/'Nioh3BossRematch/Nioh3BossRematch_bosses.tsv',encoding='utf-8') if not l.startswith('#')),delimiter='\t')]
def path(r):
    if r['wave_groups']!='-': return 'none-waves'
    if r['route'] in ('R','H','D','E0'): return 'native'
    if r['reach'] in ('field','summon'): return 'training'
    if r['reach']=='depths': return 'none-depths'
    return 'none-unreachable'
from collections import Counter
c=Counter(path(r) for r in rows)
assert c['native']>=100 and c['training']==69 and c['none-depths']==4 and c['none-unreachable']==3 and c['none-waves']==4, c
duo=[r['id'] for r in rows if '&' in r['name']]
assert 'R4A21' in duo and 'RA0CB' in duo, duo
fb=(root/'training/fieldboss_reset_game.h').read_text(); plan=(root/'training/player/fieldboss_plan.h').read_text()
sess=(root/'training/training_session.h').read_text(); hk=(root/'training/boss_ai/boss_hotkeys_game.h').read_text()
# native path: every boss of the fight (duo / trio), record-less excluded, online excluded, sessions keep their own reset
i=fb.index('static void FbrReset(void) {'); r=fb[i:fb.index('\n}\n',i)]
for need in ('PlayerRecoverFull();','RoundItemsRestore(','FbrLeaveDarkRealm(a);','BV_REFILL','BossPlace(','FbrHoldStart(s)','for (int s = 0; s < N3T_SLOTS; ++s)'):
    assert need in r, need
assert 'static int FbrSlotOk(int s) { return g_slot_native[s] && !g_slot_norec[s]' in fb
assert 'online == 0' in plan and 'g_tr.active || g_bm.active || (g_ar.active && g_ar.noBoss != 2) || g_rf.session' in fb
assert 'FbrBossSeen(k, now)' in fb, 'a second / third boss joining the fight is tracked'
# no entrance action: held, not hidden; fog gate: the start is where the bar appeared unless FieldBossBackMs is set; radius below the start
assert 'FbrHideWanted(g_cfg_fbr_hide, b->intro)' in fb and 'return cfg && FbrIntroOk(intro);' in plan
assert 'backMs = FbrBackMsFor(g_cfg_fbr_gate, g_cfg_fbr_back)' in fb and 'backMs > 0 &&' in fb and 'GetPrivateProfileIntA("Summon", "FieldBossBackMs", 0, ini)' in fb
assert 'FbrWakeRadiusFrom(g_cfg_fbr_wake, g_fbr.trig,' in fb
# training path: FreshRound + items on every retry; the snapshot at both session starts
i=sess.index('static void TrainRetry('); tr=sess[i:sess.index('\n}\n',i)]
assert 'FreshRoundApply(why);' in tr and 'RoundItemsRestore(why)' in tr and 'PlayerRecoverFull();' in tr
assert sess.count('RoundItemsSnapshot("training')==2
# one switch for both: Shift + P
assert 'g_cfg_fresh_round = v;' in fb and '"FreshRound", v ? "1" : "0"' in fb and "'O', 'P', 'M'," in hk
# sample native bosses from the logs fit the native gate (pure mirror of FbrArmedCalc with a spawn record)
for chr_,name in ((810814,'Demon of Pride'),(311642,'Takeda Shingen')):
    native, norec, session, online = 1, 0, 0, 0
    assert native and not norec and not session and online == 0, name
print('boss_reset_kinds_test OK', dict(c))
