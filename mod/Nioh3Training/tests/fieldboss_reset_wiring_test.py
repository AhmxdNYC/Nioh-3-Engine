"""user 2026-12-23 field boss instant reset ([Summon] FieldBossReset, Shift + P). Source checks: the lethal-hit plan sits in both player
damage paths (930C20 pre-check before the game's lethal check, 787268 entry), the game-thread reset reuses the Training round reset pieces
(PlayerRecoverFull, FreshRoundSignal, PlayerRecoveryWarp, BeatenNotice) and never deletes the game's own boss, the hotkey is Shift + P in
the boss hotkey table (observe-only, works outside a session), the switch is off by default in the shipped ini, and FbrTick runs every pump frame."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
import re
s=training_source()
root=_P(__file__).resolve().parents[2]
hk=(root/'training/boss_ai/boss_hotkeys_game.h').read_text()
fb=(root/'training/fieldboss_reset_game.h').read_text()
hit=(root/'training/player/fieldboss_hit.h').read_text()
entry=(root/'training/player/player_hp_entry.h').read_text()
nf=(root/'training/training_nofinisher.h').read_text()
pump=(root/'training/training_pump.h').read_text()
# hit side
i=nf.index('static __attribute__((noinline)) float NfCantDiePre('); body=nf[i:nf.index('\n}\n',i)]
assert 'const int fbr = !PhMode() && g_fbr_live && DmFbrLethal(g_cfg_death_reset);' in body and 'FbrPlan(' in body and 'InterlockedExchange(&g_fbr_beaten, 1);' in body
assert 'PH_FBR_LIVE() && hp && dmg>0' in entry and 'dmg=PH_FBR_APPLY(hp,dmg);' in entry
assert '#define PH_FBR_LIVE() (g_fbr_live != 0 && DmFbrLethal(g_cfg_death_reset))' in s  # user 2026-12-25: normal death by default and 'FbrApplyHp((hp), (dmg)' in s
assert s.index('#include "player/fieldboss_hit.h"') < s.index('#include "player/player_hp_entry.h"') if '#include "player/player_hp_entry.h"' in s else True
# reset side: the Training round reset pieces, no delete of the native boss
i=fb.index('static void FbrReset(void) {'); r=fb[i:fb.index('\n}\n',i)]
for need in ('PlayerRecoverFull();','FreshRoundSignal(','PlayerRecoveryWarp(g_fbr.pp)','BV_REFILL','BossPlace(','g_cfg_beat_notice','BhkSay("You were beaten'):
    assert need in r, need
for bad in ('Despawn','LiveDel','ForceKill','668D74'):
    assert bad not in r, bad
assert 'static void FreshRoundSignal(const char* why) {' in s and 'static void FreshRoundApply(const char* why) { if (g_cfg_fresh_round) FreshRoundSignal(why); }' in s
assert '!g_slot_norec[s]' in fb  # Carnage / Depths / wave bosses excluded
assert 'FbrArmedCalc(g_cfg_fbr, session,' in fb and 'g_tr.active || g_bm.active || (g_ar.active && g_ar.noBoss != 2) || g_rf.session' in fb
# hotkey: Shift + P, works outside a session, saved, toast
assert 'BHK_FBRESET = 13, BHK_MLIST = 14' in hk and '"KeyFieldBossReset"' in hk and "'O', 'P', 'M'," in hk
assert 'k == BHK_FBRESET || k == BHK_STILL || (k >= BHK_MLIST && k <= BHK_MLDOWN)) ? base : ok' in hk
i=hk.index('if (rq & (1 << BHK_FBRESET))'); assert hk.index('if (!live) {') > i and 'FbrToggleKey();' in hk[i:i+200]
assert 'Nioh3Training_SetFieldBossReset(!g_cfg_fbr, 1)' in fb and 'BhkSay("Boss instant reset %s"' in fb and 'WritePrivateProfileStringA("Summon", "FreshRound"' in fb and 'g_cfg_fresh_round = v;' in fb
assert 'WritePrivateProfileStringA("Summon", "FieldBossReset"' in fb and 'GetPrivateProfileIntA("Summon", "FieldBossReset", 0, ini)' in fb
# pump + ini
assert re.search(r'NativeSlotsTick\(\); \} __except[^\n]*\n    __try \{ FbrTick\(\);', pump)
assert 'FbrLoadIni(ini);' in pump
ini=(root/'Nioh3Training/Nioh3Training.ini').read_text()
assert re.search(r'^FieldBossReset = 0\s*$',ini,re.M) and 'KeyFieldBossReset' in ini
# 2026-12-23 fix: entrance replay after BossPlace (forced 66C4A8, own id only), walked-from start point, history only outside a fight
assert r.index('BossPlace(') < r.index('FbrHoldStart(s)'), 'hold after placing'
assert 'g_cfg_fbr_intro && b->intro' in r and 'FbrIntroOk(id)' in fb and 'now - b->tStart > 1500' in fb
# fix 2: Dark Realm ends first (the boss's own leave call), then refill / place, then the dormant hold
assert r.index('FbrLeaveDarkRealm(a);') < r.index('BV_REFILL') and 'DrSet(a, 0);' in fb
i=fb.index('static void FbrHoldStart('); h=fb[i:fb.index('\n}\n',i)]
assert 'IhNativeAi(a, 0);' in h and 'FbrFade(a, 0.0f)' in h and 'b->hpHold' in h and 'FbrHideWanted(g_cfg_fbr_hide, b->intro)' in h
i=fb.index('static void FbrWakeAll('); k=fb[i:fb.index('\n}\n',i)]
assert 'IhNativeAi(a, 1);' in k and 'FbrFade(a, 1.0f)' in k and 'FreshRoundSignal(' in k and 'ActorInTable(a)' in k
assert 'FbrWakeAll("fight changed")' in fb and '"switched off"' in fb and '"a session started"' in fb
assert 'FbrWakeCalc(FbrDist2(pp, b->bp), g_fbr.wakeR)' in fb and 'hc < b->hpHold' in fb and 'g_fbr.wakeR = FbrWakeRadiusFrom(' in fb
assert re.search(r'^FieldBossWait = 1\s*$',ini,re.M) and re.search(r'^FieldBossHide = 1\s*$',ini,re.M) and re.search(r'^FieldBossWakeRadius = 0\s*$',ini,re.M)
assert 'g_cfg_fbr && s < 0 && now - g_fbr_ht >= 250' in fb and 'FbrBackOk(dq, dt,' in fb and 'backMs > 0 &&' in fb and 'FbrBackMsFor(g_cfg_fbr_gate, g_cfg_fbr_back)' in fb
i=fb.index('static void FbrTick(void) {'); t=fb[i:]
assert 'Nioh3Training_BossVitalsSet' not in t.split('FbrReset();')[0] and 'BossPlace(' not in t, 'tick never refills / places the boss outside a reset'
assert re.search(r'^FieldBossIntro = 1\s*$',ini,re.M) and re.search(r'^FieldBossBackMs = 0\s*$',ini,re.M)
# fix 3: every boss of the fight (duo / trio), items + soul cores, realm probe, Training FreshRound items
assert 'for (int s = 0; s < N3T_SLOTS; ++s) {  // fix 3: every boss of the fight' in r and 'FbrSlotOk(s)' in r
assert 'RoundItemsRestore("field boss reset");' in r and 'RoundItemsSnapshot("field boss fight start");' in fb
assert 'FbrBossSeen(k, now)' in fb and 'g_slot_norec[s]' in fb
ri=(root/'training/round_items_game.h').read_text()
assert 'MatRecSet(r, want)' in ri and 'RiTarget(g_ri.e[k].count, cur,' in ri and '(f & MAT_F_GEAR)' in ri and 'not recreated' in ri
assert 'RealmProbeLog(why);' in ri and 'DrSet' not in ri, 'the realm probe only reads'
sess=(root/'training/training_session.h').read_text()
assert 'RoundItemsSnapshot("training session start");' in sess and 'RoundItemsSnapshot("training arena session start");' in sess
i=sess.index('static void TrainRetry('); tr=sess[i:sess.index('\n}\n',i)]
assert tr.index('FreshRoundApply(why);') < tr.index('if (g_cfg_fresh_round) RoundItemsRestore(why);')
assert 'RiLoadIni(ini);' in pump and re.search(r'^RoundItems = 1\s*$',ini,re.M) and re.search(r'^RealmProbe = 0\s*$',ini,re.M)
fld=(root/'training/training_field.h').read_text()
assert fld.index('#include "round_items_game.h"') < fld.index('#include "fieldboss_reset_game.h"')
# user 2026-12-24 before the gate: BossRematch's gate point is the reset start, else the walked-from point
assert 'Nioh3Training_SetResetStart' in fb and 'FbrGateOk(dg, dt)' in fb and '"FieldBossResetAtGate"' in fb
# user 2026-12-25: Shift + P in a fight resets it now (Boss Match round / game boss fight), else on / off; Boss Match rounds go back
# before the gate (Boss tab gate point) and the boss waits until the player walks in
k=fb[fb.index('static int FbrToggleKey(void) {'):]
k=k[:k.index('\n}\n')]
assert k.index('TrainRetry("Shift + P");') < k.index('FbrReset();') < k.index('Nioh3Training_SetFieldBossReset(!g_cfg_fbr, 1)')
assert 'g_rf.session' in k, 'Boss Rush is never reset by Shift + P'
assert 'FbrTrainGatePoint(gp)' in tr and 'FbrTrainHoldArm(gate);' in tr and 'FbrTrainHoldTick(now);' in sess
assert 'FbrGateOk(dg, dt)' in fb[fb.index('static int FbrTrainGatePoint('):]
br=(root/'boss_rematch/rematch.cpp').read_text()
assert 'g_gsSent = true;' in br and 'g_fightGate || g_gsSent' in br
print('fieldboss_reset_wiring_test OK')
