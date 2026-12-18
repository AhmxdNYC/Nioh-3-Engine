"""Token identity proof for the #161446 BR split (SealEndFire in bosslog.cpp).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Helper alias lines (prelude) must be global aliases found
verbatim in the base caller; a caller alias dropped as unused must be declared once in base, moved into a prelude, and unused now. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_sealendfire.py <repo> 48280f33 HEAD [--mutate]  (base = claim commit 48280f33)"""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys, os
SPEC = [{'name': 'SealEndFire',
  'file': 'mod/Nioh3BossRematch/src/bosslog.cpp',
  'drop': ['appearance',
           'boundId',
           'censusComplete',
           'clusterOwners',
           'helpers',
           'lastNew',
           'open',
           'previous',
           'shapeOk',
           'shape',
           'sourceSince',
           'sources'],
  'sig': 'void SealEndFire(double now, bool idleOnly, int exitAtLastHitMs, bool frameDue, bool atkOnly, bool '
         'helperDue, bool openDue) {',
  'locals': ['now',
             'idleOnly',
             'exitAtLastHitMs',
             'frameDue',
             'atkOnly',
             'helperDue',
             'openDue',
             'sxfSeal',
             'sxfAt',
             'sess',
             'seal',
             'bursts',
             'want',
             'open',
             'fired',
             'previous',
             'lastNew',
             'clusterOwners',
             'censusComplete',
             'appearance',
             'sid',
             'boundId',
             'sourceSince',
             'sources',
             'shape',
             'shapeOk',
             'exitOpen',
             'helpers'],
  'helpers': [{'name': 'SealEndTailWatch',
               'kind': 'span',
               'anchor': '// Copy the already-filtered state before the visible form resets',
               'end': 'watching after ghost exit from burst %d until despawn", sid, bursts);',
               'params': 'double now, bool atkOnly',
               'args': ['now', 'atkOnly'],
               'prelude': ['auto& seal = g_sealEndSt.seal;',
                           'auto& sid = g_sealEndSt.sid;',
                           'auto& boundId = g_sealEndSt.boundId;',
                           'auto& sess = g_sealEndSt.sess;',
                           'auto& sourceSince = g_sealEndSt.sourceSince;',
                           'auto& previous = g_sealEndSt.previous;',
                           'auto& lastNew = g_sealEndSt.lastNew;',
                           'auto& clusterOwners = g_sealEndSt.clusterOwners;',
                           'auto& bursts = g_sealEndSt.bursts;',
                           'auto& open = g_sealEndSt.open;',
                           'auto& censusComplete = g_sealEndSt.censusComplete;',
                           'auto& appearance = g_sealEndSt.appearance;',
                           'auto& sources = g_sealEndSt.sources;',
                           'auto& shapeOk = g_sealEndSt.shapeOk;',
                           'auto& shape = g_sealEndSt.shape;']},
              {'name': 'SealEndGhostExit',
               'kind': 'ret',
               'anchor': 'if (g_ghostOn.load() > 0) {',
               'params': 'double now, bool atkOnly, bool helperDue',
               'args': ['now', 'atkOnly', 'helperDue'],
               'prelude': ['auto& seal = g_sealEndSt.seal;',
                           'auto& sid = g_sealEndSt.sid;',
                           'auto& sess = g_sealEndSt.sess;',
                           'auto& bursts = g_sealEndSt.bursts;',
                           'auto& sources = g_sealEndSt.sources;',
                           'auto& helpers = g_sealEndSt.helpers;']}]}]
REPO, BASE, HEAD = sys.argv[1:4]
MUT = '--mutate' in sys.argv
ONLY = [a for a in sys.argv[4:] if not a.startswith('--')]
def show(rev, P): return subprocess.run(['git', '-C', REPO, 'show', f'{rev}:{P}'], capture_output=True, text=True, check=True).stdout
def strip(s): return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', ' ', s, flags=re.S))
TOK = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||::|[-+*/%&|^]=|#\w+|\S')
def toks(s): return TOK.findall(strip(s))
def func(t, sig):
    assert t.count(sig) == 1, sig
    i = t.index(sig); j = t.index('{', i); d = 0
    for k in range(j, len(t)):
        d += {'{': 1, '}': -1}.get(t[k], 0)
        if d == 0: return t[i:k + 1]
def body(f): return f[f.index('{') + 1:f.rindex('}')]
def cmp(name, a, b):
    a, b = toks(a), toks(b)
    if a == b: print(f'{name}: IDENTICAL ({len(a)} tokens)'); return True
    n = next(i for i in range(min(len(a), len(b)) + 1) if i >= min(len(a), len(b)) or a[i] != b[i])
    print(f'{name}: DIFF at token {n}\n old: {" ".join(a[n-8:n+12])}\n new: {" ".join(b[n-8:n+12])}'); return False
MUTS = {'SealEndFire': ('watch.started = now; watch.bursts', 'watch.started = sess; watch.bursts'),
        'SealEndLiveEnd': ('if ((newObj || again) && dumps < 8', 'if ((newObj || again) && dumps < 9'),
        'SealLifeTick': ('next = now + g_slLoopEvery;', 'next = now - g_slLoopEvery;')}
ok = True
for P in sorted({fn['file'] for fn in SPEC if not ONLY or fn['name'] in ONLY}):
    o, n = show(BASE, P), show(HEAD, P)
    for fn in SPEC:
        if fn['file'] != P or (ONLY and fn['name'] not in ONLY): continue
        if MUT and n.count(MUTS[fn['name']][0]) == 1: n = n.replace(*MUTS[fn['name']]); print('mutated', fn['name'])
        t = func(n, fn['sig'])
        for h in reversed(fn['helpers']):
            hsig = f"static void {h['name']}({h['params']}) {{"
            hf = func(n, hsig); hb = body(hf)
            pre = h.get('prelude', [])
            if pre:  # each alias line: `auto& X = g_sealEndSt.X;` / `auto& X = tl.X;`-free global path, verbatim in the caller (HEAD and base)
                ptxt = '\n' + ''.join('    ' + l + '\n' for l in pre)
                if not hb.startswith(ptxt): print(f"{h['name']}: prelude not at helper start"); ok = False
                hb = '\n' + hb[len(ptxt):]
                for l in pre:
                    m = re.fullmatch(r'auto& (\w+) = (g_\w+\.\1|\w+);', l)
                    if not m or m.group(2) in fn['locals']: print(f"{h['name']}: prelude line not a global alias: {l}"); ok = False
                    if l not in func(o, fn['sig']): print(f"{h['name']}: prelude line not in the base caller: {l}"); ok = False
            pn = [re.findall(r'\w+', re.sub(r'\)?\s*(\[\d*\])?\s*$', '', p))[-1] for p in re.split(r',(?![^<]*>)', h['params'])] if h['params'] else []  # top-level commas only
            if pn != h['args']: print(f"{h['name']}: params {pn} != args {h['args']}"); ok = False
            declared = set(re.findall(r'\b(?:int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|ULONGLONG|WORD|BYTE|DWORD|FbState|FbUserSt)\s*[&*]?\s*(\w+)', hb))
            declared |= set(re.findall(r',\s*(\w+)\s*(?:[=;,\[])', hb))
            tk = toks(hb); used = {x for i, x in enumerate(tk) if not (i and tk[i - 1] in ('.', '->'))} & set(fn['locals'])  # member names are not locals
            bad = used - set(pn) - declared - {re.findall(r'\w+', l)[1] for l in pre}
            if bad: print(f"{h['name']}: uses caller locals not passed: {sorted(bad)}"); ok = False
            glue = f"{h['name']}({', '.join(h['args'])});"
            assert t.count(glue) == 1, glue
            t = t.replace(glue, hb)
        base_fn = func(o, fn['sig'])
        for x in fn.get('drop', []):  # dropped caller alias: declared once in base, re-declared verbatim in a helper prelude, unused by the caller now
            decl = re.findall(r'auto& ' + x + r' = [\w.]+;', base_fn)
            if len(decl) != 1 or not any(decl[0] in h.get('prelude', []) for h in fn['helpers']): print(f"drop {x}: not moved into a helper prelude"); ok = False; continue
            ht = toks(func(n, fn['sig']))
            if any(v == x and not (i and ht[i - 1] in ('.', '->')) for i, v in enumerate(ht)): print(f"drop {x}: still used by the caller"); ok = False
            base_fn = base_fn.replace(decl[0], '', 1)
        ok &= cmp(fn['name'], base_fn, t)
        hdr = f"// {fn['name']} helpers (split #161446)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
