"""Token identity proof for the #161305 BR split (UiFillRowRules in rematch.cpp).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_uifillrowrules.py <repo> 960da6d2 HEAD [--mutate]  (base = claim commit 960da6d2)"""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys, os
SPEC = [{'name': 'UiFillRowRules',
  'sig': 'static bool UiFillRowRules(UiAdd& add, const int* it, int i, bool sel, const char* mk) {',
  'locals': ['add', 'it', 'i', 'sel', 'mk'],
  'helpers': [{'name': 'UiRulesSetting',
               'kind': 'block',
               'anchor': 'if (it[i] <= kItSettingBase) {',
               'params': 'UiAdd& add, const int* it, int i, bool sel, const char* mk',
               'args': ['add', 'it', 'i', 'sel', 'mk']},
              {'name': 'UiRulesDeath',
               'kind': 'block',
               'anchor': 'else if (it[i] == kItDeathCut || it[i] == kItDeathBlow || it[i] == kItDeathLoot) {',
               'params': 'UiAdd& add, const int* it, int i, bool sel, const char* mk',
               'args': ['add', 'it', 'i', 'sel', 'mk']},
              {'name': 'UiRulesReturn',
               'kind': 'block',
               'anchor': 'else if (it[i] == kItReturnHome) {',
               'params': 'UiAdd& add, bool sel, const char* mk',
               'args': ['add', 'sel', 'mk']},
              {'name': 'UiRulesLevelSync',
               'kind': 'block',
               'anchor': 'else if (it[i] == kItLevelSync) {',
               'params': 'UiAdd& add, bool sel, const char* mk',
               'args': ['add', 'sel', 'mk']},
              {'name': 'UiRulesFinTimeout',
               'kind': 'block',
               'anchor': 'else if (it[i] == kItFinT || it[i] == kItHp0W) {',
               'params': 'UiAdd& add, const int* it, int i, bool sel, const char* mk',
               'args': ['add', 'it', 'i', 'sel', 'mk']},
              {'name': 'UiRulesDespawnAll',
               'kind': 'block',
               'anchor': 'else if (it[i] == kItDespawnAll) {',
               'params': 'UiAdd& add, bool sel, const char* mk',
               'args': ['add', 'sel', 'mk']},
              {'name': 'UiRulesSummonSlot',
               'kind': 'block',
               'anchor': 'else if (it[i] >= kItSummonA && it[i] < kItSummonEnd) {',
               'params': 'UiAdd& add, const int* it, int i, bool sel, const char* mk',
               'args': ['add', 'it', 'i', 'sel', 'mk']}]}]
REPO, BASE, HEAD = sys.argv[1:4]
MUT = '--mutate' in sys.argv
ONLY = [a for a in sys.argv[4:] if not a.startswith('--')]
P = 'mod/Nioh3BossRematch/src/rematch.cpp'
def show(rev): return subprocess.run(['git', '-C', REPO, 'show', f'{rev}:{P}'], capture_output=True, text=True, check=True).stdout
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
o, n = show(BASE), show(HEAD)
MUTS = {'UiFillRowRules': ('"Boss death animation:"', '"Boss death animation."'),
        'CmdSpirit': ('snprintf(reply, n, "ok core %X call %d %s"', 'snprintf(reply, n, "ok core %x call %d %s"'),
        'CmdTenshin': ('rc = TCall(2, base, T, 0);', 'rc = TCall(2, base, T, 1);')}
if MUT:
    for k, (a, b) in MUTS.items():
        if ONLY and k not in ONLY: continue
        if n.count(a) == 1: n = n.replace(a, b); print('mutated', k)
ok = True
for fn in SPEC:
    if ONLY and fn['name'] not in ONLY: continue
    t = func(n, fn['sig'])
    for h in reversed(fn['helpers']):
        ret = 'bool' if h['kind'] == 'chain' else 'void'
        hsig = f"static {ret} {h['name']}({h['params']}) {{"
        hf = func(n, hsig); hb = body(hf)
        # params named in the signature == the call's arguments, in order
        pn = [re.findall(r'\w+', p)[-1] for p in h['params'].split(',')]
        if pn != h['args']: print(f"{h['name']}: params {pn} != args {h['args']}"); ok = False
        # a caller local used in the body must be a parameter (no silent capture of a same-named global)
        declared = set(re.findall(r'\b(?:int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|G)\s*[&*]?\s*(\w+)', hb))
        declared |= set(re.findall(r',\s*(\w+)\s*(?:[=;,\[])', hb))
        used = set(toks(hb)) & set(fn['locals'])
        bad = used - set(pn) - declared
        if bad: print(f"{h['name']}: uses caller locals not passed: {sorted(bad)}"); ok = False
        call = f"{h['name']}({', '.join(h['args'])})"
        if h['kind'] == 'chain':
            glue = f'if ({call}) return;'
            b = hb.rstrip(); assert b.endswith('return false;'); b = b[:-len('return false;')]
            b = b.replace('return true;', 'return;')
        else:
            glue = call + ';'; b = hb
        assert t.count(glue) == 1, glue
        t = t.replace(glue, b)
    ok &= cmp(fn['name'], func(o, fn['sig']), t)
    # rest of file: drop the helper block and the function from both sides
    hdr = f"// {fn['name']} helpers (split #161305)\n"
    assert n.count(hdr) == 1
    i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
    f = func(o, fn['sig']); o = o.replace(f, '')
ok &= cmp('rest of file', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
