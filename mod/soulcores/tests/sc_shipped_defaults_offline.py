"""Soul core shipped defaults (moved from Boss Rematch page_defaults_offline.py with S25): the shipped Nioh3SoulCores.ini [Spirit]
values, the code fallbacks in forms_*.inc, the forms_api.inc shipped[] reset table and the tuning menu kSctDefault[] agree.
No game, no compiler. Run: python mod/soulcores/tests/sc_shipped_defaults_offline.py"""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
root=Path(__file__).resolve().parents[1]
repo=root.parents[1]
def ini_values(path):
 section='';out={}
 for line in path.read_text().splitlines():
  line=line.strip()
  if line.startswith('['):section=line[1:-1]
  elif '=' in line and not line.startswith(';'):
   key,val=line.split('=',1);out[(section,key.strip())]=val.strip()
 return out
import re
br=ini_values(root/'Nioh3SoulCores.ini')
keys=['SealExitRevealMs','SealExitSmokeFwd','SealExitSmokeSide','SealExitSmokeRepeatMs','FormHideDelayMs','SealSpeed','SealTailSpeed','SmokeFreezeStart','SmokeFreezeEnd','SealExitAtLastHitMs']
source=forms_src()
fallbacks=dict(re.findall(r'GetPrivateProfileStringW\(L"Spirit", L"([^"]+)", L"([^"]+)"',source))
expected=[float(br.get(('Spirit',key),fallbacks.get(key,''))) for key in keys]
found=[]
for name,text,pattern in [('forms_api.inc',source,r'static const double shipped\[\] = \{([^}]+)\}'),('soul_core_tuning_menu.h',(root/'../soul_cores/soul_core_tuning_menu.h').read_text(),r'kSctDefault\[kSctN\] = \{([^}]+)\}')]:
 values=[float(x) for x in re.search(pattern,text).group(1).split(',')]
 assert values[:len(keys)]==expected,(name,values,expected)
 found.append(values)
# row 10 is free (it was the crouch cancel window): 0 in both, and no code reads or writes its old keys, so a player's ini may keep them
assert found[0][10]==0,(found)
assert not re.search('FormCrouchCancel|crouch-cancel',source+(root/'sc_ini_defaults.h').read_text()+(root/'Nioh3SoulCores.ini').read_text())
# menu = shipped; row 14 = the Start + end combo row (#128855 throw layers, #129070), a 0 placeholder in both
assert found[0]==found[1] and found[0][14]==0,(found)
# TASK #135613 exit rows 15-18 = the shipped [Spirit] values
exit_keys=['SealGhostExit','SealIdleMinMs','SealExitOnHelperMs','SealExitAfterShotMs']
assert found[0][15:18]+found[0][19:20]==[float(br['Spirit',k]) for k in exit_keys] and found[0][18]==0,(found[0][15:20],[br.get(('Spirit',k)) for k in exit_keys])
assert found[0][21]==float(br['Spirit','FastSummonSpeed'])==0,(found[0][21:])  # human #143461: Fast summon keeps the shipped defaults (Transform speed)
assert found[0][22:24]==[float(br['Spirit','FastSummonStartSpeed']),float(br['Spirit','FastSummonEndSpeed'])]==[1,6],(found[0][22:])  # TASK #137323
assert fallbacks['FastSummonStartSpeed']=='1' and fallbacks['FastSummonEndSpeed']=='6'
print('25 soul-core shipped-default cross-checks PASS')
# TASK #137035 (human #137027 'Mods default should end up at my settings I got now'): shipped soul core rows = the human's
# snapshot D:/nioh3-re/userdefaults-137027 (1:04 am EST 11-26). Changing one of these needs a new human OK.
human={'SealSpeed':1.6,'SealTailSpeed':2,'SealIdleMinMs':0,'SealExitOnHelperMs':0,'FastThrow':8,'FormHide':4,
 'FormSteerMove':5,'FormHideDelayMs':400,'SealExitRevealMs':100,'SealExitSmokeFwd':100,'SealGhostExit':1}
for key,value in human.items():
 assert float(br['Spirit',key])==value,(key,br['Spirit',key],value)
assert fallbacks['SealSpeed']=='1.6' and fallbacks['SealTailSpeed']=='2',(fallbacks.get('SealSpeed'),fallbacks.get('SealTailSpeed'))
for key,value in {'SealIdleMinMs':0,'SealExitOnHelperMs':0}.items():
 assert re.search(r'IniInt\(L"Spirit", L"%s", %d\)'%(key,value),source),(key,value)
dmg=(root/'soul_damage.h').read_text()
assert 'which == SCD_FORM ? 400 : 200' in dmg and (br['SoulCore','SoulCoreDamagePct'],br['SoulCore','SoulCoreTransformDamagePct'])==('200','400')
print('%d human-settings default checks PASS (#137035)'%(len(human)+6))
