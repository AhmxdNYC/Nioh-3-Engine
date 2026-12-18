"""Token-level identity proof for the #160664 BR splits: rebuild each original function from the split helpers
(undo only call / return glue) and compare its C token stream with the base revision's function.
--mutate plants one token change in a helper and must make the proof FAIL."""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys
_REC = ("86ab6ace2", "40718a088")  # recorded revs (#162704): parent of split db6623197 = 86ab6ace2, split commit 40718a088 (branch rw/br-split5-160664)
_a = [a for a in sys.argv[1:] if not a.startswith("--")]
REPO = _a[0] if _a else __import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "..", "..", "..")
BASE, HEAD = (_a[1], _a[2]) if len(_a) >= 3 else _REC
MUT = '--mutate' in sys.argv
def show(rev, path):
    return subprocess.run(['git', '-C', REPO, 'show', f'{rev}:{path}'], capture_output=True, text=True, check=True).stdout
def strip(s):
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S)
    return re.sub(r'//[^\n]*', '', s)
TOK = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||::|[-+*/%&|^]=|#\w+|\S')
def toks(s): return TOK.findall(strip(s))
def func(text, sig):
    assert text.count(sig) == 1, sig
    i = text.index(sig); j = text.index('{', i); d = 0
    for k in range(j, len(text)):
        d += {'{': 1, '}': -1}.get(text[k], 0)
        if d == 0: return text[i:k + 1]
def body(f): return f[f.index('{') + 1:f.rindex('}')]
def notail(b, tail):
    b = b.rstrip(); assert b.endswith(tail), tail; return b[:-len(tail)]
def put(t, call, code):
    assert t.count(call) == 1, call; return t.replace(call, code)
def cmp(name, old, new):
    a, b = toks(old), toks(new)
    if a == b: print(f'{name}: IDENTICAL ({len(a)} tokens)'); return True
    n = next(i for i in range(min(len(a), len(b)) + 1) if i >= min(len(a), len(b)) or a[i] != b[i])
    print(f'{name}: DIFF at token {n}\n old: {" ".join(a[n-8:n+12])}\n new: {" ".join(b[n-8:n+12])}'); return False
ok = True
def nsblock(text, name):  # the static lines of namespace `name`, in order
    b = body(func(text, 'namespace ' + name + ' {'))
    return [l for l in b.split('\n') if l.startswith('static ')]
# 1) SoulTune (bosslog.cpp)
P = 'mod/Nioh3BossRematch/src/bosslog.cpp'; o, n = show(BASE, P), show(HEAD, P)
if MUT: n = n.replace('case 3: g_fxrRepeatMs.store((int)v); break;', 'case 3: g_fxrRepeatMs.store((int)v + 1); break;')
t = func(n, 'double SoulTune(')
t = put(t, 'double v = SoulTuneRead(which);', notail(body(func(n, 'double SoulTuneRead(')), 'return v;'))
t = put(t, 'SoulTuneStore(which, v);', body(func(n, 'void SoulTuneStore(')))
ok &= cmp('SoulTune', func(o, 'double SoulTune('), t)
# 2) SealIdleEndTick (bosslog.cpp): statics go back where they were declared
st = nsblock(n, 'sie'); assert len(st) == 8 and st[-1] == 'static bool wasOn = false;'
t = func(n, 'void SealIdleEndTick(')
t = put(t, 'using namespace sie;', '\n'.join(st[:7]))
t = put(t, 'const bool on = g_fh4.owner != 0;', st[7] + '\nconst bool on = g_fh4.owner != 0;')
t = put(t, 'Segment(s, change, both, ms, formOn, now, lg);', body(func(n, 'void Segment(const SieSample& s,')))
t = put(t, 'Fire(s, change, both, ms, formOn, now, mode, hitFallback);', body(func(n, 'void Fire(const SieSample& s,')))
ok &= cmp('SealIdleEndTick', func(o, 'void SealIdleEndTick('), t)
# 3) NativeGateRetryTick (rematch.cpp)
P = 'mod/Nioh3BossRematch/src/rematch.cpp'; o, n = show(BASE, P), show(HEAD, P)
st = nsblock(n, 'ngr'); assert len(st) == 6
t = func(n, 'void NativeGateRetryTick(')
t = put(t, 'using namespace ngr;', '')
c = notail(body(func(n, 'bool Cancelled(const Snap& s, ULONGLONG t)')), 'return false;').replace('return true;', 'return;')
w = notail(body(func(n, 'bool Settling(const Snap& s, ULONGLONG t)')), 'return false;').replace('return true;', 'return;')
t = put(t, 'if (Cancelled(s, t)) return;', '\n'.join(st[:2]) + c)
t = put(t, 'if (Settling(s, t)) return;', '\n'.join(st[2:]) + w)
ok &= cmp('NativeGateRetryTick', func(o, 'void NativeGateRetryTick('), t)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
