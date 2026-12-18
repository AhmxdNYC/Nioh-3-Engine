r"""split_proof_161999.py - offline proof for the performance-pc2 #161999 split (no game):
soul_core_tuning_menu.h ScEqChange (62 lines) -> ScOverlayChange / ScEqCatChange / ScEqIdxChange (15 left).

    py -I tests/split_proof_161999.py [base-rev, default 7e46f9245 = rewrite/untangle before the split]

Each helper body is put back in place of its `return Helper(...)` call (wrapped in { } where the original was an if
block) and the C token stream (comments/whitespace ignored) must be IDENTICAL to the base function; tampers on each
helper must DIFFER; rematch.cpp (the one TU that includes the header) compiled with build.bat's cl flags must give
equal warnings for base and split sources. Ends "ALL SPLIT PROOFS OK".
"""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Nioh3Training" / "tests"))
from split_proof_lib import base_text, tokens  # noqa: E402

BR = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "7e46f9245"
REPO = BR.parents[1]
OUT = BR / "build" / "split161999"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE /DBR_SOULCORE=1"
TU = "rematch.cpp"
REL = "mod/Nioh3BossRematch/src/soul_cores/soul_core_tuning_menu.h"
SIG = "bool ScEqChange(int item, int dir) {"
_setup = Path(os.environ.get("N3_MSVC_SETUP") or REPO / "tools" / "msvc" / "setup_x64.bat")
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""

CALLS = [  # (call in the split ScEqChange, helper signature, wrap in { })
    ("return ScOverlayChange(dir);", "bool ScOverlayChange(int dir) {", True),
    ("return ScEqCatChange(cat, dir);", "bool ScEqCatChange(const ScCat& cat, int dir) {", True),
    ("return ScEqIdxChange(st, dir);", "bool ScEqIdxChange(const ScEqState& st, int dir) {", False),
]
TAMPERS = [  # (old, new) on the split source; each must make the rebuilt function DIFFER
    ('v ? L"1" : L"0"', 'v ? L"0" : L"1"'),
    ("g_scOverlay.store(v ? 1 : 0);", "g_scOverlay.store(v ? 1 : 1);"),
    ("ScwStepId(g_scEqPick, dir, inItem, cat.ids, cat.n)", "ScwStepId(g_scEqPick, -dir, inItem, cat.ids, cat.n)"),
    ("(uint16_t)g_scEqPick, 1, inItem)", "(uint16_t)g_scEqPick, 0, inItem)"),
    ("if (q == 1) snprintf(g_msg, sizeof g_msg, \"Equipping core %X into %s...\", (unsigned)", "if (q != 1) snprintf(g_msg, sizeof g_msg, \"Equipping core %X into %s...\", (unsigned)"),
    ("ScwStep(g_scEqPick, dir, inSlot, st.idx, st.n)", "ScwStep(g_scEqPick, dir, inSlot, st.idx, st.n - 1)"),
    ("const int q = eq ? eq(g_scEqSlot, (int)g_scEqPick) : -1;", "const int q = eq ? eq(g_scEqSlot, (int)g_scEqPick) : 0;"),
    ("return ScEqIdxChange(st, dir);", "return ScEqIdxChange(st, 0);"),
]


def fn(text, sig):
    a = text.index(sig)
    assert text.count(sig) == 1, sig
    i, depth = text.index("{", a), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[a:j + 1]
    raise ValueError(sig)


def body(text, sig):
    f = fn(text, sig)
    return f[f.index("{") + 1:f.rindex("}")]


def rebuild(s):
    f = fn(s, SIG)
    for call, hsig, wrap in CALLS:
        b = body(s, hsig)
        f = f.replace(call, "{" + b + "}" if wrap else b)  # a changed call (tamper) is left in place and so DIFFERs
    return f


def warnings(src, tag):
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
    r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /c /Fo"{o}\\\\" "{src / TU}""', cwd=src, capture_output=True,
                       text=True, errors="replace")
    out = r.stdout + r.stderr
    if r.returncode:
        sys.exit(f"compile failed ({tag}): {TU}\n{out[-3000:]}")
    return sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)


def base_tree():
    """REV's BR + TR src, mod/shared, mod/settings + the top-level mod headers under build/split161999/base"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tops = subprocess.run(["git", "ls-tree", "--name-only", REV, "mod/"], cwd=REPO, check=True, capture_output=True,
                          text=True).stdout.split()
    paths = ["mod/Nioh3BossRematch/src", "mod/Nioh3Training/src", "mod/shared", "mod/settings"] + [p for p in tops if p.endswith(".h")]
    tar = subprocess.run(["git", "archive", REV] + paths, cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d, filter="data")
    return d / "mod" / "Nioh3BossRematch" / "src"


def main():
    fails = 0
    base = tokens(fn(base_text(REV, REL).replace("\r\n", "\n"), SIG))
    new_src = (REPO / REL).read_text(encoding="utf-8").replace("\r\n", "\n")
    got = tokens(rebuild(new_src))
    if got == base:
        print(f"ScEqChange: IDENTICAL ({len(base)} tokens) vs {REV}")
    else:
        i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
        print(f"ScEqChange: DIFFER at token {i}\n  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
        fails += 1
    for old, new in TAMPERS:
        assert new_src.count(old) == 1, old
        caught = tokens(rebuild(new_src.replace(old, new))) != base
        print(f"  tamper {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    wb, wn = warnings(base_tree(), "base"), warnings(BR / "src", "new")
    same = wb == wn
    print(f"warnings {TU}: base {len(wb)}, split {len(wn)}: {'EQUAL' if same else 'DIFFER'}")
    if not same:
        print("  base :", wb, "\n  split:", wn)
    fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3BossRematch/src"], cwd=_os.path.join(_t, "..", "..", ".."))
