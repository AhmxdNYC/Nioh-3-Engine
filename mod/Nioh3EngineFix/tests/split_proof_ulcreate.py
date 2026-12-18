r"""split_proof_ulcreate.py - offline proof for the cx-ally #162339 split of osd/draw_ctx.h UlCreate (50 lines) into
UlStage (mapped upload buffer for the layer texture footprint) + UlFail (log once, layers off, free layer i); static __forceinline (#162433): run only when an external layer image changes size, not per frame (bodies moved verbatim; no game).

    py -I tests/split_proof_ulcreate.py [base-rev, default b7956f4ea = parent of the split commit 79b2bd3e1; the claim d7fbab977 was rebased away, #162704]

The rebuild puts each helper body back in place of its call and compares the C token stream (comments and whitespace
ignored) with the base revision's UlCreate: IDENTICAL. Every call must pass exactly the helper's parameter names (a swapped
argument would rebuild identically otherwise). The rest of osd/draw_ctx.h with the helpers and UlCreate cut out must equal base with
UlCreate cut out. Each tamper must DIFFER. Last, osd/draw_ctx.h is compiled with build.bat's cl flags from base and split sources:
warnings must be equal (line numbers masked). Ends "ALL SPLIT PROOFS OK".
"""
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Nioh3Training" / "tests"))
from split_proof_lib import base_text, tokens, run_dir  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "b7956f4ea"
REPO = EF.parents[1]
OUT = run_dir(EF / "build", "split162339ulcreate")  # own dir per run: parallel runs never share base/obj
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TU = "osd/draw_ctx.h"
WTU = "osd.cpp"  # translation unit compiled for the warning check
SIG = 'bool UlCreate(Ctx& c, int i, const ExtLayer& L, bool& logged) {'
HDR = "// UlCreate helpers (split #162339)\n"
_setup = Path(os.environ.get("N3_MSVC_SETUP") or REPO / "tools" / "msvc" / "setup_x64.bat")
if not _setup.exists():
    _setup = Path(r"tools\msvc\setup_x64.bat")
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""

CALLS = [  # (call statement in UlCreate, helper signature start[, wrap[, prefix]]); the call is replaced by the helper body (in braces
    # when wrap; wrap "case" = `case X: H(..); break;` for a braced case block; wrap "ret" = bool helper called as `if (H(..)) return;`: its return true -> return, final return false dropped) after removing prefix, a statement the helper repeats from UlCreate's head (e.g. its using-directive)
    ('UlStage(c, i, td, fp, total, hr);', 'static __forceinline void UlStage(', ''),
    ('UlFail(c, i, L, logged, hr);', 'static __forceinline void UlFail(', ''),
]
TAMPERS = [  # (old, new) on the split source; each must make the rebuild DIFFER
    ('hr = c.lstage[i]->Map(0, &none, (void**)&c.lmap[i]);', 'hr = c.lstage[i]->Map(0, nullptr, (void**)&c.lmap[i]);'),
    ('UlStage(c, i, td, fp, total, hr);', 'UlStage(c, i, td, fp, total, hr); hr = S_OK;'),
    ('UlFail(c, i, L, logged, hr);', 'UlFail(c, i, L, logged, S_OK);'),
    ('InterlockedExchange(&g_layerFail, 1);\n    if (c.lstage', 'InterlockedExchange(&g_layerFail, 0);\n    if (c.lstage'),
]


def warnings(src, tag):
    """warning lines of TU compiled from src (a mod/Nioh3EngineFix/src dir); line numbers masked"""
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
    r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /c /Fo"{o}\\\\" "{src / WTU}""', cwd=src, capture_output=True,
                       text=True, errors="replace")
    out = r.stdout + r.stderr
    if r.returncode:
        sys.exit(f"compile failed ({tag}): {WTU}\n{out[-3000:]}")
    return sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)


def base_tree():
    """REV's mod/Nioh3EngineFix/src + mod/shared under this run's build dir (headers resolve like the real build)"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared", "mod/settings", "mod/menu_navigation.h",
                          "mod/rematch_menu_bridge.h", "mod/Nioh3Training/src", "mod/Nioh3EngineFix/third_party"], cwd=REPO, check=True,
                         capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d)
    return d / "mod" / "Nioh3EngineFix" / "src"


def fn(text, sig):
    """Text of the function whose definition starts with sig (signature through matching closing brace)."""
    a = text.index(sig)
    i, depth = text.index("{", a), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[a:j + 1]
    raise ValueError(sig)


def body(text, sig):
    """Statements of a function (between its outer braces)."""
    f = fn(text, sig)
    return f[f.index("{") + 1:f.rindex("}")]


def params(text, sig):
    """parameter names of the helper whose definition starts with sig (top-level commas only)"""
    f = fn(text, sig)
    p = f[f.index("(") + 1:f.index(") {")]
    return [re.findall(r"\w+", re.sub(r"\)?\s*(\[\d*\])*\s*$", "", x))[-1] for x in re.split(r",(?![^<]*>)", p)] if p.strip() else []


def rebuild(s):
    """original UlCreate from the split source"""
    f = fn(s, SIG)
    for call, sig, *opt in CALLS:
        b = body(s, sig)
        if len(opt) > 1:
            assert b.lstrip().startswith(opt[1].strip()), (sig, opt[1])
            b = b.lstrip()[len(opt[1].strip()):]
        if opt and opt[0] == "case":  # `case X: H(..); break;` <- `{ body break; }`
            b = "{" + b + " break; }"
        elif opt and opt[0] == "ret":  # bool helper: `if (H(..)) return;` <- body with return true -> return, final return false dropped
            b = b.rstrip()
            if b.endswith("return false;"):  # a tampered tail stays in place and so DIFFERs
                b = b[:-len("return false;")]
            b = b.replace("return true;", "return;")
        elif opt and opt[0]:
            b = "{" + b + "}"
        f = f.replace(call, b)  # a changed call (tamper) is left in place and so DIFFERs
    return f


def report(name, base, got):
    if got == base:
        print(f"{name}: IDENTICAL ({len(base)} tokens) vs {REV}")
        return 0
    i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
    print(f"{name}: DIFFER at token {i}\n  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
    return 1


def main():
    fails = 0
    rel = "mod/Nioh3EngineFix/src/" + TU
    old = base_text(REV, rel).replace("\r\n", "\n")
    new_src = (EF / "src" / TU).read_text(encoding="utf-8").replace("\r\n", "\n")
    base = tokens(fn(old, SIG))
    fails += report(f"{TU} " + SIG.replace(chr(10), " ").rstrip(" {("), base, tokens(rebuild(new_src)))
    for call, sig, *_ in CALLS:
        name = sig.split()[-1].rstrip("(")
        a0 = re.search(re.escape(name) + r"(<[^<>()]*>)?\(", call).end()  # template call H<W>(..) too
        depth, a1 = 1, a0
        while depth:
            depth += {"(": 1, ")": -1}.get(call[a1], 0)
            a1 += 1
        args = [a.strip() for a in call[a0:a1 - 1].split(",") if a.strip()]
        pn = params(new_src, sig)
        ok = args == pn and new_src.count(call) == 1
        print(f"  args {call}: {'BOUND' if ok else 'MISMATCH params ' + str(pn)}")
        fails += not ok
    rest_new = new_src[:new_src.index(HDR)] + new_src[new_src.index(fn(new_src, SIG)) + len(fn(new_src, SIG)):]
    rest_old = old.replace(fn(old, SIG), "", 1)
    fails += report(f"rest of {TU}", tokens(rest_old), tokens(rest_new))
    for o, n in TAMPERS:
        assert new_src.count(o) == 1, o
        caught = tokens(rebuild(new_src.replace(o, n))) != base
        print(f"  tamper {o[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    wb, wn = warnings(base_tree(), "base"), warnings(EF / "src", "new")
    same = wb == wn
    print(f"warnings {WTU}: base {len(wb)}, split {len(wn)}: {'EQUAL' if same else 'DIFFER'}")
    if not same:
        print("  base :", wb, "\n  split:", wn)
    fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


# #163151 recut: split 79b2bd3e1 e45b99dfb changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ['79b2bd3e1', 'e45b99dfb']
RECUT_PATHS = ['mod/Nioh3EngineFix/src/osd/draw_ctx.h']


if __name__ == "__main__":
    _osr = __import__("os").path  # (#163151 recut)
    sys.path.insert(0, _osr.join(_osr.dirname(_osr.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut  # noqa: E402
    _rc = proof_recut(__file__, "Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS)
    if _rc is not None:
        sys.exit(_rc)
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
