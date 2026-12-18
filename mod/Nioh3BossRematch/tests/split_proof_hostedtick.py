"""Token identity proof for the #161406 BR split (HostedTick in menu_bridge_impl.h).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_hostedtick.py <repo> 61b449ef HEAD [--mutate]  (base = claim commit 61b449ef)"""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys, os
SPEC = [{'name': 'HostedTick',
  'file': 'mod/Nioh3BossRematch/src/menu/menu_bridge_impl.h',
  'sig': 'void HostedTick() {',
  'locals': ['published', 'closeRequested', 'action', 'now', 'cover', 'generation'],
  'helpers': [{'name': 'HostedCloseIfGone',
               'kind': 'block',
               'anchor': 'if (!(g_bridgeSnapshot.flags & mb::HostedReady) || g_bridgeClose) {',
               'params': '',
               'args': []},
              {'name': 'HostedTestTick',
               'kind': 'block',
               'anchor': 'if(g_hostedTest.state==1) {',
               'params': 'const mb::Snapshot& published',
               'args': ['published']},
              {'name': 'HostedAction',
               'kind': 'block',
               'anchor': 'if (g_bridgeQueue.Pop(action) && action.session == g_bridgeSession && action.generation == '
                         'g_bridgeSnapshot.generation) {',
               'params': 'const mb::QueuedAction& action, bool& closeRequested',
               'args': ['action', 'closeRequested']}]}]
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
MUTS = {'HostedTick': ('case mb::Up: rematch::UiMove(-1);', 'case mb::Up: rematch::UiMove(1);'),
        'HkFormBlockPad': ('if (rt) { if (!u.rt)', 'if (rt) { if (u.rt)'),
        'FhSealActTick': ('const double d = gap > 1.27 ? gap - 1.27', 'const double d = gap > 1.28 ? gap - 1.27')}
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
            pn = [re.findall(r'\w+', p)[-1] for p in h['params'].split(',')] if h['params'] else []
            if pn != h['args']: print(f"{h['name']}: params {pn} != args {h['args']}"); ok = False
            declared = set(re.findall(r'\b(?:int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|ULONGLONG|WORD|BYTE|DWORD|FbState|FbUserSt)\s*[&*]?\s*(\w+)', hb))
            declared |= set(re.findall(r',\s*(\w+)\s*(?:[=;,\[])', hb))
            tk = toks(hb); used = {x for i, x in enumerate(tk) if not (i and tk[i - 1] in ('.', '->'))} & set(fn['locals'])  # member names are not locals
            bad = used - set(pn) - declared
            if bad: print(f"{h['name']}: uses caller locals not passed: {sorted(bad)}"); ok = False
            glue = f"{h['name']}({', '.join(h['args'])});"
            assert t.count(glue) == 1, glue
            t = t.replace(glue, hb)
        ok &= cmp(fn['name'], func(o, fn['sig']), t)
        hdr = f"// {fn['name']} helpers (split #161406)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
