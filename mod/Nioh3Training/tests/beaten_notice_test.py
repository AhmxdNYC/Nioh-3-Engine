"""user 2026-12-22: Rodrigo (R4A21 fallback) 'keeps appearing and disappearing' = every lost round reset at once (AutoRetryOnDeath 1, NoDeath at
1 HP, boss deleted + respawned 2 s later) with nothing on screen. Checks the production BeatenNoticeWanted rules and that TrainTick says it once
per lost round (inside the !g_tr.beaten edge), and that the ini key exists with default 0 (new feature off by default)."""
import sys as _sys; from pathlib import Path as _P; _sys.path.insert(0, str(_P(__file__).resolve().parent)); from training_source import training_source
import re
s=training_source()
a=s.index('static int BeatenNoticeWanted('); b=s.index('}',a)+1
ns={}
src=s[a:b]
m=re.match(r'static int BeatenNoticeWanted\(int on, int rush, int practice, int autoretry, int gate\) \{ return (.*); \}',src)
assert m, src
expr=m.group(1).replace('&&',' and ').replace('||',' or ').replace('!','not ')
f=lambda on,rush,practice,autoretry,gate: bool(eval(expr,{},dict(on=on,rush=rush,practice=practice,autoretry=autoretry,gate=gate)))
assert f(1,0,0,1,1)          # Fight now arena session (the Rodrigo case): shown
assert f(1,0,1,0,1)          # Practice retry in place: shown
assert f(1,0,0,0,0)          # ReturnGate 0 resets the round: shown
assert not f(1,0,0,0,1)      # Return gate path removes the boss: no 'starts again'
assert not f(1,1,0,1,1)      # Boss Rush ends: no
assert not f(0,0,0,1,1)      # BeatenNotice 0: silent
i=s.index('if (!g_tr.beaten) { FightFinish(FL_LOSS); if (BeatenNoticeWanted(')
assert 'BhkSay("You were beaten - round %d starts again", g_tr.round + 1)' in s[i:i+300]
assert 'GetPrivateProfileIntA("Summon", "BeatenNotice", 0, ini)' in s
ini=(_P(__file__).resolve().parents[1]/'Nioh3Training.ini').read_text()
assert re.search(r'^BeatenNotice = 0\s*$',ini,re.M)
print('beaten_notice_test OK')
