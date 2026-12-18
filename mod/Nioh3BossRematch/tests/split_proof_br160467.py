"""Token-level identity proof for the #160467 BR splits: rebuild each original function from the split helpers
(undo only call / parameter / column-struct glue) and compare its C token stream with the base revision's function."""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys
_REC = ("c03ea13ef", "1b1f9ceee")  # recorded revs (#162704): branch point c03ea13ef of rw/br-split3-160467, proof commit 1b1f9ceee
_a = [a for a in sys.argv[1:] if not a.startswith("--")]
REPO = _a[0] if _a else __import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "..", "..", "..")
BASE, HEAD = (_a[1], _a[2]) if len(_a) >= 3 else _REC
def show(rev, path):
    return subprocess.run(['git', '-C', REPO, 'show', f'{rev}:{path}'], capture_output=True, text=True, check=True).stdout
def strip(s):
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S)
    return re.sub(r'//[^\n]*', '', s)
TOK = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||::|[-+*/%&|^]=|#\w+|\S')
def toks(s): return TOK.findall(strip(s))
def func(text, sig):
    i = text.index(sig); j = text.index('{', i); d = 0
    for k in range(j, len(text)):
        d += {'{': 1, '}': -1}.get(text[k], 0)
        if d == 0: return text[i:k + 1]
def body(f): return f[f.index('{') + 1:f.rindex('}')]
def cmp(name, old, new):
    a, b = toks(old), toks(new)
    if a == b: print(f'{name}: IDENTICAL ({len(a)} tokens)'); return True
    n = next(i for i in range(min(len(a), len(b)) + 1) if i >= min(len(a), len(b)) or a[i] != b[i])
    print(f'{name}: DIFF at token {n}\n old: {" ".join(a[n-8:n+12])}\n new: {" ".join(b[n-8:n+12])}'); return False
ok = True
# 1) SelfTestTick
P = 'mod/Nioh3BossRematch/src/rematch.cpp'; o, n = show(BASE, P), show(HEAD, P)
t = func(n, 'void SelfTestTick(')
for h, call in (('SelfTestStart', 'SelfTestStart(s, t, st, stt);'), ('SelfTestJudge', 'SelfTestJudge(s, t, st, stt, r);'), ('SelfTestHold', 'SelfTestHold(s, t, st, stt, r);')):
    hb = body(func(n, 'void ' + h + '('))
    assert t.count(call) == 1; t = t.replace(call, hb)
ok &= cmp('SelfTestTick', func(o, 'void SelfTestTick('), t)
# 2) ParseCatalogue
P = 'mod/Nioh3BossRematch/src/rematch/rematch_core.h'; o, n = show(BASE, P), show(HEAD, P)
t = func(n, 'inline int ParseCatalogue(')
cc = body(func(n, 'inline CatCols CatColumns('))
cc = cc[:cc.rindex('return {')]  # glue: aggregate return
t = t.replace('const CatCols cols = CatColumns(h);', cc)
t = t.replace('CatRowBasics(r, col, cols);', body(func(n, 'template <class Col> void CatRowBasics(')))
t = t.replace('CatRowFight(r, col, cols);', body(func(n, 'template <class Col> void CatRowFight(')))
t = t.replace('cols.c', 'c')  # glue: column struct member access
ok &= cmp('ParseCatalogue', func(o, 'inline int ParseCatalogue('), t)
# 3) ResetPageDefaults
P = 'mod/Nioh3BossRematch/src/menu/page_defaults_menu.h'; o, n = show(BASE, P), show(HEAD, P)
t = func(n, 'bool ResetPageDefaults(')
glue = 'if (!ResetStatPage(page, ok) && !ResetFightPage(page, ok)) {\n        if (!ResetBossPage(page, ok)) return false;  // boss gone\n    }'
def chain(sig, tail):
    b = body(func(n, sig)).rstrip(); assert b.endswith(tail), sig; return b[:-len(tail)]
s1 = chain('bool ResetStatPage(', 'else return false;\n    return true;')
s2 = chain('bool ResetFightPage(', 'else return false;\n    return true;')
s3 = chain('bool ResetBossPage(', 'return true;')
s2 = 'else ' + s2.lstrip(); s3 = 'else ' + s3.lstrip()
assert t.count(glue) == 1; t = t.replace(glue, s1 + s2 + s3)
ok &= cmp('ResetPageDefaults', func(o, 'bool ResetPageDefaults('), t)
# mutation check: one changed token must be caught
ref = func(o, 'bool ResetPageDefaults(')
print('mutation caught:', not toks(ref) == toks(t.replace('set(1,1000,1)', 'set(1,1001,1)')))
print('ALL IDENTICAL' if ok else 'FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
