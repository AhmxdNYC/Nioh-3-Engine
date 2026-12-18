"""Token-level identity proof for the #160839 BR split of FormFollow: rebuild the original function from the helpers
(undo only call / return glue, plus moving `float pos[4] = {};` back below the seal-present check) and compare C token
streams with the base revision. Also checks every call passes exactly the helper's parameter names.
--mutate plants one token change in a helper and must make the proof FAIL."""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys
_REC = ("3ee3893b8", "9771f0b3b")  # recorded revs (#162704): claim commit 3ee3893b8, split commit 9771f0b3b (merged into untangle 9058d0e30)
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
def put(t, call, code):
    assert t.count(call) == 1, call; return t.replace(call, code)
def cmp(name, old, new):
    a, b = toks(old), toks(new)
    if a == b: print(f'{name}: IDENTICAL ({len(a)} tokens)'); return True
    n = next(i for i in range(min(len(a), len(b)) + 1) if i >= min(len(a), len(b)) or a[i] != b[i])
    print(f'{name}: DIFF at token {n}\n old: {" ".join(a[n-8:n+12])}\n new: {" ".join(b[n-8:n+12])}'); return False
P = 'mod/Nioh3BossRematch/src/bosslog.cpp'; o, n = show(BASE, P), show(HEAD, P)
if MUT: n = n.replace('float ny = y - d * 0.01745329f;', 'float ny = y - d * 0.01745328f;')
def params(sig):
    return [re.sub(r'.*?(\w+)\s*(\[\d+\])?$', r'\1', p.strip().replace('(&', ' ').replace(')', '')) for p in
            re.search(r'\((.*?)\)\s*\{', func(n, sig)).group(1).split(',')]
def hb(sig): return body(func(n, sig))
def callargs(t, name):
    m = re.search(name + r'\(([^;()]*)\)', t); assert m, name
    return [a.strip() for a in m.group(1).split(',')]
ok = True
t = func(n, 'bool FormFollow(uint64_t pchr, uint64_t cap)')
for name, sig in (('FormFollowSealPos', 'int FormFollowSealPos('), ('FormFaceTurn', 'void FormFaceTurn('), ('FormFaceHoldTick', 'void FormFaceHoldTick('),
                  ('FormFaceCheckLog', 'void FormFaceCheckLog('), ('FormFaceRotWrite', 'void FormFaceRotWrite(')):
    a, p = callargs(t, name), params(sig)
    if a != p: print(f'{name}: call args {a} != params {p}'); ok = False
    else: print(f'{name}: call args == helper params {p}')
if callargs(hb('void FormFaceTurn('), 'FormFaceMoveComp') != params('void FormFaceMoveComp('): print('MoveComp args mismatch'); ok = False
# helper 1: int -> return false; `float pos[4] = {};` goes back between the present check and the Copy line
s = hb('int FormFollowSealPos(').rstrip()
assert s.endswith('return 0;'); s = s[:-len('return 0;')].replace('return 1;', 'return false;')
k = s.index('if (!Copy(pos,'); s = s[:k] + 'float pos[4] = {};\n' + s[k:]
t = put(t, 'float pos[4] = {};\n    if (FormFollowSealPos(cap, pos)) return false;', s)
mc = hb('void FormFaceMoveComp(')
t = put(t, 'FormFaceTurn(cap, pos, ro, m, sm);', put(hb('void FormFaceTurn('), 'FormFaceMoveComp(cap, d, yawS);', '{' + mc + '}'))
t = put(t, 'if (g_faceHold.cap == cap) FormFaceHoldTick(cap, ro, sm);', 'if (g_faceHold.cap == cap) {' + hb('void FormFaceHoldTick(') + '}')
t = put(t, 'if (g_faceChk.cap == cap && g_faceChk.n < 3) FormFaceCheckLog(cap, sm);', 'if (g_faceChk.cap == cap && g_faceChk.n < 3) {' + hb('void FormFaceCheckLog(') + '}')
t = put(t, 'FormFaceRotWrite(pchr, ro, m, sm, warped, rot);', hb('void FormFaceRotWrite('))
ok &= cmp('FormFollow', func(o, 'bool FormFollow(uint64_t pchr, uint64_t cap)'), t)
# rest of file: everything outside FormFollow + the new helper block must be identical
def cut(text, first, last_sig):
    i = text.index(first); f = func(text, last_sig); j = text.index(f) + len(f); return text[:i] + text[j:]
o2 = cut(o, 'bool FormFollow(uint64_t pchr', 'bool FormFollow(uint64_t pchr, uint64_t cap)')
n2 = cut(n, '// FormFollow helpers (split #160839)', 'bool FormFollow(uint64_t pchr, uint64_t cap)')
ok &= cmp('rest of file', o2, n2)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
