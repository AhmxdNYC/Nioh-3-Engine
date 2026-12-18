"""Token identity proof for the #161406 BR split (HkFormBlockPad in bosslog.cpp).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_hkformblockpad.py [<repo> 61b449efe ea2eea463] [--mutate]  (base = claim commit, split = ea2eea463)"""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys, os
SPEC = [{'name': 'HkFormBlockPad',
  'file': 'mod/Nioh3BossRematch/src/bosslog.cpp',
  'sig': 'DWORD WINAPI HkFormBlockPad(DWORD user, void* st) {',
  'locals': ['user', 'st', 'r', 's', 'nextRd', 't'],
  'helpers': [{'name': 'FbEatCrouchL3',
               'kind': 'block',
               'anchor': 'if (r == ERROR_SUCCESS && st && user < 4) {',
               'params': 'DWORD user, void* st',
               'args': ['user', 'st']},
              {'name': 'FbMaskActive',
               'kind': 'block',
               'anchor': 'if (r == ERROR_SUCCESS && st && g_fbActive.load(std::memory_order_relaxed) && '
                         'GetTickCount64() - g_fbSince.load(std::memory_order_relaxed) < 30000) {',
               'params': 'DWORD user, void* st',
               'args': ['user', 'st']},
              {'name': 'FbStyleReplay',
               'kind': 'block',
               'anchor': 'if (r == ERROR_SUCCESS && st && !g_fbActive.load(std::memory_order_relaxed) && '
                         'g_fbInjT0.load(std::memory_order_relaxed) && (int)user == g_fbInjUser.load()) {',
               'params': 'void* st',  # #161511: unused 'user' dropped (MSVC C4100)
               'args': ['st']}]}]
_REC = ("61b449efe", "ea2eea463")  # recorded revs (#162704): claim commit 61b449efe, split commit ea2eea463 (merged into untangle 0a779d2e9)
# #163153 recut: the split (ea2eea463) and its follow-up (1f37a93ec, FbStyleReplay drops the unused user param) are undone
# together on the tip; split_codegen_audit judges the recut commit with split_recut over both (newest first).
RECUT_SPLITS = ["1f37a93ec", "ea2eea463"]
RECUT_PATHS = ["mod/Nioh3BossRematch/src/bosslog.cpp"]
_a = [a for a in sys.argv[1:] if not a.startswith("--")]
REPO = _a[0] if _a else __import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "..", "..", "..")
BASE, HEAD = (_a[1], _a[2]) if len(_a) >= 3 else _REC
MUT = '--mutate' in sys.argv
ONLY = _a[3:]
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
            # params come from the proven rev itself: SPEC params/args describe the current tree, where #161511 dropped
            # FbStyleReplay's unused 'user'; the split commit ea2eea463 still passes it (#162704)
            hm = re.findall(r'static void ' + h['name'] + r'\(([^)]*)\) \{', n); assert len(hm) == 1, h['name']
            hsig = f"static void {h['name']}({hm[0]}) {{"
            hf = func(n, hsig); hb = body(hf)
            pn = [re.findall(r'\w+', p)[-1] for p in hm[0].split(',')] if hm[0].strip() else []
            args = h['args'] if hm[0] == h['params'] else pn
            declared = set(re.findall(r'\b(?:int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|ULONGLONG|WORD|BYTE|DWORD|FbState|FbUserSt)\s*[&*]?\s*(\w+)', hb))
            declared |= set(re.findall(r',\s*(\w+)\s*(?:[=;,\[])', hb))
            tk = toks(hb); used = {x for i, x in enumerate(tk) if not (i and tk[i - 1] in ('.', '->'))} & set(fn['locals'])  # member names are not locals
            bad = used - set(pn) - declared
            if bad: print(f"{h['name']}: uses caller locals not passed: {sorted(bad)}"); ok = False
            glue = f"{h['name']}({', '.join(args)});"  # call passes exactly the helper's parameter names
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
