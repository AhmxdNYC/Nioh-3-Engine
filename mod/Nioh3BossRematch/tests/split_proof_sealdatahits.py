"""Token-level identity proof for the #160839 BR split of SealDataHits (bosslog.cpp): rebuild the original from the sdhs helpers
(undo only call / return glue) and compare C token streams with the base revision. Also checks the rest of the file and each call's args == helper params.
--mutate plants one token change in a helper and must make the proof FAIL."""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys
_REC = ("3ee3893b8", "59a51001c")  # recorded revs (#162704): claim commit 3ee3893b8, split commit 59a51001c (merged into untangle da500895a)
_a = [a for a in sys.argv[1:] if not a.startswith("--")]
REPO = _a[0] if _a else __import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "..", "..", "..")
BASE, HEAD = (_a[1], _a[2]) if len(_a) >= 3 else _REC
MUT = '--mutate' in sys.argv
P = 'mod/Nioh3BossRematch/src/bosslog.cpp'
def show(rev): return subprocess.run(['git', '-C', REPO, 'show', f'{rev}:{P}'], capture_output=True, text=True, check=True).stdout
def strip(s):
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S)
    return re.sub(r'//[^\n]*', '', s)
TOK = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||::|[-+*/%&|^]=|#\w+|\S')
def toks(s): return TOK.findall(strip(s))
def span(text, sig):
    assert text.count(sig) == 1, sig
    i = text.index(sig); j = text.index('{', i); d = 0
    for k in range(j, len(text)):
        d += {'{': 1, '}': -1}.get(text[k], 0)
        if d == 0: return i, k + 1
def func(text, sig): a, b = span(text, sig); return text[a:b]
def body(f): return f[f.index('{') + 1:f.rindex('}')]
def notail(b, tail):
    b = b.rstrip(); assert b.endswith(tail), tail; return b[:-len(tail)]
def put(t, call, code):
    assert t.count(call) == 1, call; return t.replace(call, code)
def cmp(name, a, b):
    a, b = toks(a), toks(b)
    if a == b: print(f'{name}: IDENTICAL ({len(a)} tokens)'); return True
    n = next(i for i in range(min(len(a), len(b)) + 1) if i >= min(len(a), len(b)) or a[i] != b[i])
    print(f'{name}: DIFF at token {n}\n old: {" ".join(a[n-8:n+12])}\n new: {" ".join(b[n-8:n+12])}'); return False
o, n = show(BASE), show(HEAD)
if MUT: n = n.replace('if (!Rd(P + 0x30, X) || !X || !Rd(X + 0x88, A)', 'if (!Rd(P + 0x31, X) || !X || !Rd(X + 0x88, A)', 1)
ok = True
ns = func(n, 'namespace sdhs {')
def hb(sig): return body(func(ns, sig))
def params(sig):
    f = func(ns, sig); h = f[:f.index('{')]; h = h[h.index('(') + 1:h.rindex(')')]
    return [re.findall(r'\w+', p)[-1] for p in h.split(',')]
def flag(sig): return notail(hb(sig), 'return 0;').replace('return 1;', 'return -1;')
t = func(n, 'int SealDataHits(')
for call, sig, kind in (('sdhs::Header(', 'int Header(', 'flag'), ('sdhs::Stride(', 'int Stride(', 'flag'), ('sdhs::ReadActs(', 'int ReadActs(', 'flag'),
                        ('sdhs::DumpAll(', 'void DumpAll(', 'v'), ('sdhs::Kinds(', 'void Kinds(', 'v'), ('sdhs::SpawnObjs(', 'void SpawnObjs(', 'v'), ('sdhs::LiveTable(', 'void LiveTable(', 'v')):
    m = re.search(r'(if \()?' + re.escape(call) + r'([^;]*?)\)(\) return -1)?;', t) if kind == 'v' else re.search(r'if \(' + re.escape(call) + r'([^;]*?)\)\) return -1;', t)
    args = [a.strip() for a in m.group(2 if kind == 'v' else 1).split(',')] if kind == 'v' else [a.strip() for a in m.group(1).split(',')]
    assert args == params(sig), (call, args, params(sig)); print(f'{call} args == helper params: {args}')
    t = t.replace(m.group(0), flag(sig) if kind == 'flag' else hb(sig))
ok &= cmp('SealDataHits', func(o, 'int SealDataHits('), t)
# rest of file: remove helper block and function from head, function from base
a, b = span(n, 'namespace sdhs {'); n2 = n[:a] + n[b:]
a, b = span(n2, 'int SealDataHits('); n2 = n2[:a] + n2[b:]
a, b = span(o, 'int SealDataHits('); o2 = o[:a] + o[b:]
ok &= cmp('rest of file', o2, n2)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
