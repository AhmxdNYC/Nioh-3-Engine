r"""split_proof_explainrows.py - offline proof for the cx-pc2 #161747 EngineFix menu/draw.h splits (no game):
ExplainMenuRows -> ExplainNavRows, ExplainInfoRows, ExplainOverlayRows; ExplainSettingRows -> ExplainLookRows,
ExplainCamKiRows, ExplainPageRows (both stay as 3-call dispatchers, so the caller in DrawImpl is unchanged).

    py -I tests/split_proof_explainrows.py [base-rev, default 1e010ff44 = rw/ef-drawrows-161704 before this split]

Each helper is one slice of the original first-match 'if / else if' chain, in the original order. The check rebuilds
each original function in token space (comments and whitespace ignored): helper 1 tokens minus its trailing
'else return false; return true;', then 'else', then helper 2 the same way, then the last helper whole; it first
asserts the dispatcher is exactly the 'if (H1(what, effect)) return ...; if (H2(...)) return ...; [return] H3(...);' glue.
The rebuilt stream must be IDENTICAL to the base revision's function. Then every helper and each dispatcher gets one
tamper and the rebuild must DIFFER (or the glue check must fail). Last, menu.cpp (which #includes draw.h) is compiled
with build.bat's cl flags from base and split sources: warnings must be equal (line numbers masked).
Ends "ALL SPLIT PROOFS OK".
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
from split_proof_lib import base_text, tokens  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = sys.argv[1] if len(sys.argv) > 1 else "1e010ff44"
REPO = EF.parents[1]
OUT = EF / "build" / "split161747"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["menu.cpp"]
REL = "mod/Nioh3EngineFix/src/menu/draw.h"
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
if not _setup.exists():
    _setup = Path(r"C:\Users\User\pmsvc\msvc\setup_x64.bat")
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""


def warnings(src, tag):
    """warning lines of the TUs compiled from src (a mod/Nioh3EngineFix/src dir); line numbers masked"""
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
    res = {}
    for tu in TUS:
        r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /c /Fo"{o}\\\\" "{src / tu}""', cwd=src, capture_output=True,
                           text=True, errors="replace")
        out = r.stdout + r.stderr
        if r.returncode:
            sys.exit(f"compile failed ({tag}): {tu}\n{out[-3000:]}")
        res[tu] = sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)
    return res


def base_tree():
    """REV's EF src + the shared headers menu.cpp reaches under build/split161747/base (headers resolve like the real build)"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared", "mod/settings", "mod/menu_navigation.h",
                          "mod/rematch_menu_bridge.h", "mod/Nioh3Training/src"], cwd=REPO, check=True, capture_output=True).stdout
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



ARGS = "(char (&what)[200], char (&effect)[200]) {"
TAIL = ["else", "return", "false", ";", "return", "true", ";"]
GROUPS = [  # (dispatcher, its return type, helpers, last helper's return type)
    ("ExplainMenuRows", "bool", ["ExplainNavRows", "ExplainInfoRows", "ExplainOverlayRows"], "bool"),
    ("ExplainSettingRows", "void", ["ExplainLookRows", "ExplainCamKiRows", "ExplainPageRows"], "void"),
]


class GlueError(Exception):
    pass


def rebuild(s, name, ret, helpers, last_ret):
    """token stream of the original name() rebuilt from the split source s"""
    sig = f"static {ret} {name}{ARGS}"
    early = "return true" if ret == "bool" else "return"
    glue = "".join(f"if ({h}(what, effect)) {early};" for h in helpers[:-1])
    glue += (f"return {helpers[-1]}(what, effect);" if ret == "bool" else f"{helpers[-1]}(what, effect);")
    if tokens(body(s, sig)) != tokens(glue):
        raise GlueError(name)
    out = tokens(sig)
    for k, h in enumerate(helpers):
        hret = "bool" if k + 1 < len(helpers) else last_ret
        t = tokens(body(s, f"static {hret} {h}{ARGS}"))
        if k + 1 < len(helpers):
            if t[-len(TAIL):] != TAIL:
                raise GlueError(h)
            t = t[:-len(TAIL)] + ["else"]
        out += t
    return out + ["}"]


TAMPERS = [  # (function holding it, old, new) on the split source; one per helper + one per dispatcher
    ("ExplainNavRows", "g_sel == kPlayerRow", "g_sel == kPracticeRow"),
    ("ExplainInfoRows", "g_sel < kPatchLineFirst + kPatchLineMax", "g_sel <= kPatchLineFirst + kPatchLineMax"),
    ("ExplainOverlayRows", "5%% steps (0 top .. 90)", "5%% steps (0 top .. 95)"),
    ("ExplainMenuRows", "if (ExplainInfoRows(what, effect)) return true;", "if (ExplainInfoRows(what, effect)) return false;"),
    ("ExplainLookRows", "gpuopt::VrsSupport() < 0", "gpuopt::VrsSupport() <= 0"),
    ("ExplainCamKiRows", "g_sel != kCamRowFirst + kCamReset", "g_sel == kCamRowFirst + kCamReset"),
    ("ExplainPageRows", "index == g_configReplyRow", "index != g_configReplyRow"),
    ("ExplainSettingRows", "if (ExplainLookRows(what, effect)) return;", "ExplainLookRows(what, effect);"),
]


def main():
    fails = 0
    old_src = base_text(REV, REL).replace("\r\n", "\n")
    new_src = (EF / "src" / "menu" / "draw.h").read_text(encoding="utf-8").replace("\r\n", "\n")
    base = {g[0]: tokens(fn(old_src, f"static {g[1]} {g[0]}{ARGS}")) for g in GROUPS}
    for g in GROUPS:
        got = rebuild(new_src, *g)
        if got == base[g[0]]:
            print(f"menu/draw.h {g[0]}: IDENTICAL ({len(got)} tokens) vs {REV}")
        else:
            b = base[g[0]]
            i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
            print(f"menu/draw.h {g[0]}: DIFFER at token {i} (base {len(b)}, rebuilt {len(got)})\n"
                  f"  base: {' '.join(b[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
    caught_n = 0
    for where, old, new in TAMPERS:
        assert new_src.count(old) == 1, (where, old)
        assert old in fn(new_src, f" {where}(char"), (where, old)
        t = new_src.replace(old, new)
        try:
            caught = any(rebuild(t, *g) != base[g[0]] for g in GROUPS)
        except GlueError:
            caught = True
        caught_n += caught
        print(f"  tamper {where}: {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    print(f"tampers caught {caught_n}/{len(TAMPERS)}")
    wb, wn = warnings(base_tree(), "base"), warnings(EF / "src", "new")
    for tu in TUS:
        same = wb[tu] == wn[tu]
        print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu], "\n  split:", wn[tu])
        fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
