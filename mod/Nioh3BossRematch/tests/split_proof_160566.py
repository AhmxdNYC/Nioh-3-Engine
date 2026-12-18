"""Token-level identity proof for the #160566 BR splits: rebuild each original function from the split helpers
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
_REC = ("7e627961f", "5330f8bc5")  # recorded revs (#162704): claim commit 7e627961f, split commit 5330f8bc5 (merged into untangle 0447011df)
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
# 1) UiThread (ui.cpp)
P = 'mod/Nioh3BossRematch/src/ui.cpp'; o, n = show(BASE, P), show(HEAD, P)
if MUT: n = n.replace('rematch::UiMove(up ? -1 : 1)', 'rematch::UiMove(up ? 1 : 1)')
t = func(n, 'DWORD WINAPI UiThread(')
h = notail(body(func(n, 'bool UiHostAttached(')), 'return false;')
t = put(t, 'if (UiHostAttached()) return HostedThread(nullptr);', put(h, 'return true;', 'return HostedThread(nullptr);'))
t = put(t, 'UiOverlayInit();', body(func(n, 'void UiOverlayInit(')))
t = put(t, 'UiInputTick(fg);', body(func(n, 'void UiInputTick(')))
t = put(t, 'UiDrawTick(shown);', body(func(n, 'void UiDrawTick(')))
ok &= cmp('UiThread', func(o, 'DWORD WINAPI UiThread('), t)
# 2) HkFxRec (bosslog.cpp)
P = 'mod/Nioh3BossRematch/src/bosslog.cpp'; o, n = show(BASE, P), show(HEAD, P)
t = func(n, 'void HkFxRec(')
t = put(t, 'FxColdCoverLog(c, d, sp);', body(func(n, 'void FxColdCoverLog(')))
h = notail(body(func(n, 'bool FxStyleHide(')), 'return false;')
t = put(t, 'if (FxStyleHide(c, d, sp)) return;', put(h, 'return true;', 'return;'))
t = put(t, 'FxRecordExit(id, d, sp, now, t0);', body(func(n, 'void FxRecordExit(')))
ok &= cmp('HkFxRec', func(o, 'void HkFxRec('), t)
# 3) ExecEmaki (rematch.cpp)
P = 'mod/Nioh3BossRematch/src/rematch.cpp'; o, n = show(BASE, P), show(HEAD, P)
t = func(n, 'void ExecEmaki(')
t = put(t, 'EmakiNoItemKey(sc);', body(func(n, 'void EmakiNoItemKey(')))
def refuse(b): return re.sub(r'return ("[^"]*");', r'return Refuse(\1);', notail(b, 'return nullptr;'))
t = put(t, 'if (const char* why = EmakiSeedPick(row, tab, sc)) return Refuse(why);', refuse(body(func(n, 'const char* EmakiSeedPick('))))
t = put(t, 'if (const char* why = EmakiRedirect(row, tab, start)) return Refuse(why);', refuse(body(func(n, 'const char* EmakiRedirect('))))
ok &= cmp('ExecEmaki', func(o, 'void ExecEmaki('), t)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
