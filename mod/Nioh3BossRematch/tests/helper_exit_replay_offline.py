"""#108110: replay archived soul-core forms through the real SealEndOnHitTick with SealExitOnHelperMs off (-1) and on (150).

Forms are parsed from archived live logs (SealHitSource burst lines: press time, owner, new objects). The bound seal is actor 456,
every other source actor is helper 789. Expected: a core whose bursts all come from a helper (78A8D Kasha, no learned count) ends
(use 2, count learned on use 1) at its last helper burst + 150 ms with the helper NOT ghosted and the hidden seal kept at form speed (no x2 tail, #108161); every other core (5129B helper burst 1 of 2, seal-only cores) ends
at the same time with the same ghost list as with the rule off. Usage: helper_exit_replay_offline.py [LOG ...]
"""
from pathlib import Path
import re, subprocess, sys
here = Path(__file__).resolve().parent
root = here.parent
DEFAULT_LOGS = [
    'D:/nioh3-re/temp-archive/dvhand87482/run1/Nioh3BossRematch.log',
    'D:/nioh3-re/temp-archive/dvhand87482/run2/Nioh3BossRematch.log',
    'D:/nioh3-re/temp-archive/hand94621/logs/Nioh3BossRematch.log',
    'D:/nioh3-re/temp-archive/hand94740/logs/Nioh3BossRematch.log',
    'D:/nioh3-re/temp-archive/live95418/Nioh3BossRematch.log',
    'C:/nioh3-engine/Temp/live96829/r0-Nioh3BossRematch.log',
    'C:/nioh3-engine/Temp/live96829/rA-Nioh3BossRematch.log',
    'D:/nioh3-re/temp-archive/cf875-136981/Nioh3BossRematch.log',  # TASK #136981: CF875 helpers spawn with the seal (body parts)
]
BOUND = re.compile(r'SealEndOnHit seal=([0-9A-F]+) core ([0-9A-F]+) bound [\d.]+ s after the press, (\d+) bursts seen so far: (\d+) hit bursts known')
SRC = re.compile(r'SealHitSource core ([0-9A-F]+) burst (\d+) actor=([0-9A-F]+) new=(\d+)')
OPEN = re.compile(r'SealEndOnHit core ([0-9A-F]+) burst (\d+) opens .* ([\d.]+) s after the press')
SPAWN = re.compile(r'SealHitSource core ([0-9A-F]+) actor=([0-9A-F]+) spawn=([\d.]+) snapshot=[\d.]+ bound=([0-9A-F]+)')
BIND = re.compile(r'SealMotion core=([0-9A-F]+) seal=([0-9A-F]+) bind .* t=([\d.]+)')  # TASK #137052: real bind time
IDLE = re.compile(r'SealIdleEnd seal=[0-9A-F]+ core ([0-9A-F]+): .* ([\d.]+) s after the press')


def forms(paths):
    out, skipped = [], 0
    for p in paths:
        p = Path(p)
        if not p.exists():
            print(f'missing log (skipped): {p}'); continue
        cur = None; last_bind = None
        for line in p.read_text(encoding='utf-8', errors='replace').splitlines():
            mb = BIND.search(line)
            if mb: last_bind = (mb.group(1), mb.group(2), float(mb.group(3)))
            m = BOUND.search(line)
            if m:
                if cur and cur['bursts']: out.append(cur)
                cur = None
                if m.group(3) != '0': skipped += 1; continue  # bursts before bind: core id unknown in their lines
                cur = dict(log=p.parent.name + '/' + p.name, seal=m.group(1), core=m.group(2), want=int(m.group(4)), bursts=[], pend={}, idle=None, spawn={},
                           bind=last_bind[2] if last_bind and last_bind[:2] == (m.group(2), m.group(1)) else None)
                continue
            if not cur: continue
            m = SPAWN.search(line)
            if m and m.group(1) == cur['core']:
                cur['spawn'].setdefault(m.group(2), float(m.group(3)))
                continue
            m = SRC.search(line)
            if m and m.group(1) == cur['core']:
                cur['pend'].setdefault(int(m.group(2)), []).append((m.group(3) == cur['seal'], int(m.group(4))))
                continue
            m = OPEN.search(line)
            if m and m.group(1) == cur['core']:
                n = int(m.group(2))
                if n == len(cur['bursts']) + 1: cur['bursts'].append((float(m.group(3)), cur['pend'].pop(n, [])))
                continue
            m = IDLE.search(line)
            if m and m.group(1) == cur['core'] and cur['idle'] is None: cur['idle'] = float(m.group(2))
        if cur and cur['bursts']: out.append(cur)
    for f in out:  # TASK #136981: helper spawn time relative to the seal's (0.5 s = thrown helper when not logged)
        s = f['spawn'].get(f['seal'])
        offs = [v - s for a, v in f['spawn'].items() if a != f['seal']] if s is not None else []
        f['hoff'] = min(offs, key=abs) if offs else 0.5
        # TASK #137052: a source spawned before the form began (bind) is a body part of the yokai, never a thrown helper
        f['body'] = f['bind'] is not None and any(v <= f['bind'] for a, v in f['spawn'].items() if a != f['seal'])
    return out, skipped


def scenario(i, f):
    # per form and per ini mode (learned count seeded / empty ini = want 0): rule off use 1+2, rule on use 1+2 (ini kept between uses)
    items = []
    for t, owners in f['bursts']:
        for is_seal, n in owners or [(True, 1)]:
            items.append(f'{{{t:.3f},{1 if is_seal else 0},{min(n, 40)}}}')
    idle = f["idle"] if f["idle"] is not None else -1
    out = f' {{std::vector<B> b={{{",".join(items)}}};\n'
    for mode, seed in (('learned', f['want']), ('empty', 0)):
        out += (f'  {{R r[4];for(int k=0;k<4;++k){{if(k%2==0){{ini.clear();if({seed}>0)ini[L"{f["core"]}"]=L"{seed}";}}'
                f'r[k]=run(b,{idle},k<2?-1:150,0x{f["core"]},{0.016 if f["body"] else max(0.017, min(f["hoff"], f["bursts"][0][0] - 0.02)):.3f});}}'
                f'printf("FORM|{i}|{f["core"]}|{f["log"]}|{mode}");for(auto& x:r)printf("|%.3f,%d,%d,%d",x.t,x.helperGhosted,x.kept,x.tail);printf("\\n");}}\n')
    return out + ' }\n'


def main():
    found, skipped = forms(sys.argv[1:] or DEFAULT_LOGS)
    harness = (here / 'last_hit_exit_offline.py').read_text(encoding='utf-8')
    a = harness.index('int main(){'); b = harness.index("\n}\n'''", a)
    body = r'''struct B{double t;int seal;int n;};struct R{double t=-1;int helperGhosted=0;int kept=0;int tail=0;};
R run(const std::vector<B>& bursts,double idle,int helperMs,uint32_t id,double hoff){
 g_exitOnHelperMs=helperMs;g_tailSeal=0;start(-1,0,true,false,id);censusMode=true;g_sehKid[1]=789;g_sehKidT[1]=base+hoff;
 uint64_t next=0x100000;std::vector<std::pair<double,std::vector<uint64_t>>> live;R r;
 const double end=(idle>0?idle:bursts.back().t)+1.5;
 for(double t=0.016;t<=end&&r.t<0;t+=0.016){
  for(const auto& x:bursts) if(x.t>t-0.016&&x.t<=t){std::vector<uint64_t> ids;
   for(int k=0;k<x.n;++k){census[next]=x.seal?456:789;ids.push_back(next);next+=0x1000;}live.push_back({t,ids});}
  for(auto it=live.begin();it!=live.end();){if(t-it->first>=0.1){for(auto id:it->second)census.erase(id);it=live.erase(it);}else ++it;}
  if(idle>0&&t>=idle)g_sieFireSeal=456;
  ghostActors.clear();ghostKept=false;step(t,false);
  if(g_ghostReq==456){r.t=t;r.helperGhosted=std::count(ghostActors.begin(),ghostActors.end(),uint64_t(789))?1:0;r.kept=ghostKept?1:0;r.tail=g_tailSeal.load()==456?1:0;}
 }
 censusMode=false;census.clear();g_sehKid[1]=0;g_sehKidT[1]=0;g_exitOnHelperMs=-1;return r;
}
int main(){
 ini.clear();LoadExitSetting();check(g_exitOnHelperMs==0);  // #137035: shipped 0 (human settings)
 ini[L"SealExitOnHelperMs"]=L"-1";LoadExitSetting();check(g_exitOnHelperMs==-1);
 ini[L"SealExitOnHelperMs"]=L"9000";LoadExitSetting();check(g_exitOnHelperMs==5000);ini.clear();
'''
    unit = harness[:a] + body + ''.join(scenario(i, f) for i, f in enumerate(found)) + harness[b:]
    unit = unit.replace("build/last-hit-test", "build/helper-exit-test").replace("last-hit.cpp", "helper-exit.cpp").replace("last-hit.obj", "helper-exit.obj").replace("last-hit.exe", "helper-exit.exe")
    unit = unit.replace('printf("last-hit tick, ghost safety, settings and menu: %d checks PASS (offline)\\n",checks);', '')
    unit = unit.replace("subprocess.run([str(exe)],check=True,timeout=30)", "res=subprocess.run([str(exe)],check=True,timeout=120,capture_output=True,text=True)")
    g = {'__file__': str(here / 'last_hit_exit_offline.py'), '__name__': 'helper_exit'}
    exec(compile(unit, 'helper_exit_unit', 'exec'), g)
    rows = [l.split('|') for l in g['res'].stdout.splitlines() if l.startswith('FORM|')]
    fails, per = 0, {}
    for _, i, core, log, mode, *res in rows:
        (o1, o2, n1, n2) = [tuple(float(v) for v in x.split(',')) for x in res]
        f = found[int(i)]
        helper_only = all(not s for _, owners in f['bursts'] for s, _ in owners)
        same = lambda a, b: abs(a[0] - b[0]) < 1e-6 and a[1:] == b[1:]
        body = f['body']  # TASK #137052: spawned before the form began = body part, never a helper exit
        if helper_only and not body:
            # TASK #146170 (human #145059/#146168: de-transform after throwing the final hitbox, the projectile may stay active): every
            # helper burst in these forms comes from one thrown helper, so use 2 ends at its FIRST burst + 150 ms (the learned 1 thrown
            # helper is out), not at its last hit. Replaces the #141682 baseline (last helper burst).
            last = f['bursts'][0][0]
            # use 1 plays in full (flag not learned yet) and learns; use 2 ends at the LAST helper burst + 150 ms, helper visible, seal at form speed.
            # TASK #141682 re-baseline: #140119 (136d0921, helper exit only once the count is reached) + e21a9efb (hits up to the seal's despawn
            # raise the learned count) make use 2 wait for the whole attack. Live proof 11-27 (D:/nioh3-re/live-141572 survey log 07:58:07 and
            # zeroexit-141441/before 07:06:41): 'SealTailHits learn core 78A8D: 3 hit bursts', next use 'ending the form 4.924 s (burst 3)',
            # tail 'finished: 3 bursts (exit at 3)' = no hit after the exit. The old 'first burst + 150 ms' was the early escape (human #141298).
            # #108262: and the x2 tail seal is NOT set on the helper exit (fails if '&& !helperDue' is dropped from the g_tailSeal store),
            # while every rule-off exit and the full use 1 do set it
            ok = (same(n1, o1) and n1[2] == 0 and n2[0] > 0 and abs(n2[0] - (last + 0.150)) <= 0.035 and n2[1] == 0 and n2[2] == 1
                  and n2[3] == 0 and n1[3] == 1 and o1[3] == 1 and o2[3] == 1
                  and o1[0] >= n2[0] and o2[0] >= n2[0] and o2[2] == 0)  # rule off: never earlier than the helper exit
            kind = 'full once, then at the first burst of the last thrown helper'
        else:
            ok = same(n1, o1) and same(n2, o2) and n1[2] == n2[2] == 0  # same() also compares the x2 tail flag: non-helper exits keep it
            kind = 'body part: unchanged' if helper_only else 'unchanged'
        per.setdefault((core, mode, kind), [0, 0])[0 if ok else 1] += 1
        if not ok:
            fails += 1; print(f'FAIL form {i} core {core} {mode} {log}: off {o1} {o2} on {n1} {n2}')
    for (core, mode, kind), (p, q) in sorted(per.items()):
        print(f'core {core} [{mode} ini]: {kind}  {p} pass {q} fail')
    n = len(rows) // 2
    print(f'{n} archived forms x 2 ini modes replayed ({skipped} late-bind forms skipped): {"PASS" if not fails and rows else "FAIL"}')
    sys.exit(1 if fails or not rows else 0)


if __name__ == '__main__':
    main()
