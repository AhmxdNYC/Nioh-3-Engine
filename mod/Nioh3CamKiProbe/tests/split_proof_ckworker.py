r"""split_proof_ckworker.py - offline proof for rw/ck-Worker-160321 (CamKiProbe main.cpp Worker -> LogBanner,
ProtonWaiting, WatchPlayer), re-landed on rewrite/untangle by regression-pc for the ops #164285 claims sweep (no game).

    py -I mod/Nioh3CamKiProbe/tests/split_proof_ckworker.py [base-rev, default f0606c946 = untangle before the split]

1. Worker rebuilt: LogBanner(); -> its body; `if (g_protonDelay && ProtonWaiting(base, protonT0)) continue;` ->
   `if (g_protonDelay) { body }` with the helper's `return 1;` -> `continue;` and its final `return 0;` dropped;
   `if (base) WatchPlayer(base);` -> `if (base) { body }`; parameters bound to the call arguments (split_bind.bind).
   The rebuilt Worker's C tokens must equal the base Worker.
2. main.cpp with Worker rebuilt and the 3 helpers removed is token-identical to base main.cpp.
3. one tamper per helper and per call must be CAUGHT.
4. warnings of main.cpp (cl, CamKi build flags) base vs split equal.
5. split_bind.gated_exit: argument binding gate + split_codegen (build.bat flags, dumpbin, every function identical,
   no call to a new helper).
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

CK = Path(__file__).resolve().parents[1]
REPO = CK.parents[1]
sys.path.insert(0, str(REPO / "mod" / "Nioh3Training" / "tests"))
sys.path.insert(0, str(REPO / "mod" / "shared"))
from split_proof_lib import base_text, bind, tokens  # noqa: E402
import split_bind  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "f0606c946"
OUT = CK / "build" / "split_ckworker"
FLAGS = "/nologo /c /O2 /MT /EHa /GS /W4 /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /DNDEBUG"
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""
REL = "mod/Nioh3CamKiProbe/src/main.cpp"
HELPERS = ["LogBanner", "ProtonWaiting", "WatchPlayer"]
C_BAN = "LogBanner();"
C_PW = "if (g_protonDelay && ProtonWaiting(base, protonT0)) continue;"
C_WP = "if (base) WatchPlayer(base);"
TAMPERS = [
    ("LogBanner", 'Log("==== %s ====", kVer);', 'Log("=== %s ====", kVer);'),
    ("ProtonWaiting", "< 8000", "< 8001"),
    ("ProtonWaiting", "Sleep(50);", "Sleep(51);"),
    ("WatchPlayer", "DiagSearchStep(base);", "DiagWatchCamera(base);"),
    ("Worker", C_PW, "if (g_protonDelay && ProtonWaiting(base, beat)) continue;"),
    ("Worker", C_WP, "if (base) WatchPlayer(0);"),
]


def func_text(text, name):
    m = re.search(r"^[A-Za-z_][^\n;{}()]*\b" + name + r"\(", text, re.M)
    if not m:
        raise KeyError(name)
    i, depth = text.index("{", m.end()), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[m.start():j + 1]
    raise ValueError(name)


class GlueError(Exception):
    pass


def put(text, old, new):
    if text.count(old) != 1:
        raise GlueError(old)
    return text.replace(old, new)


def rebuild(s):
    d = func_text(s, "Worker")
    d = put(d, C_BAN, bind(func_text(s, "LogBanner"), C_BAN))
    pw = bind(func_text(s, "ProtonWaiting"), "ProtonWaiting(base, protonT0);")
    if not pw.endswith("return 0 ;") or pw.count("return 1 ;") != 1:
        raise GlueError("ProtonWaiting shape")
    pw = pw[:-len("return 0 ;")].replace("return 1 ;", "continue ;")
    d = put(d, C_PW, "if (g_protonDelay) {" + pw + "}")
    d = put(d, C_WP, "if (base) {" + bind(func_text(s, "WatchPlayer"), "WatchPlayer(base);") + "}")
    return d


def whole(s):
    t = s.replace(func_text(s, "Worker"), rebuild(s), 1)
    for h in HELPERS:
        t = put(t, func_text(t, h), "")
    return t


def warnings(src, tag):
    o = OUT / ("obj_" + tag)
    if o.exists():
        shutil.rmtree(o)
    o.mkdir(parents=True)
    r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /Fo"{o}\\\\" "{src / "main.cpp"}""', cwd=src, capture_output=True,
                       text=True, errors="replace")
    out = r.stdout + r.stderr
    if r.returncode:
        sys.exit(f"compile failed ({tag})\n{out[-3000:]}")
    return sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)


def base_tree():
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3CamKiProbe/src", "mod/shared"], cwd=REPO, check=True,
                         capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d)
    return d / "mod" / "Nioh3CamKiProbe" / "src"


def main():
    fails = 0
    new = (REPO / REL).read_text(encoding="utf-8").replace("\r\n", "\n")
    old = base_text(REV, REL).replace("\r\n", "\n")
    b = tokens(func_text(old, "Worker"))
    got = tokens(rebuild(new))
    if got == b:
        print(f"main.cpp Worker: IDENTICAL ({len(got)} tokens) vs {REV}")
    else:
        i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
        print(f"main.cpp Worker: DIFFER at token {i}\n  base: {' '.join(b[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
        fails += 1
    same = tokens(whole(new)) == tokens(old)
    print(f"main.cpp: whole file (Worker rebuilt, helpers removed) {'IDENTICAL' if same else 'DIFFER'} vs {REV}")
    fails += not same
    caught_n = 0
    for where, o, n in TAMPERS:
        assert new.count(o) == 1 and o in func_text(new, where), (where, o)
        try:
            caught = tokens(rebuild(new.replace(o, n))) != b
        except (GlueError, ValueError):
            caught = True
        caught_n += caught
        print(f"  tamper {where}: {o[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    print(f"tampers caught {caught_n}/{len(TAMPERS)}")
    wb, wn = warnings(base_tree(), "base"), warnings(CK / "src", "new")
    print(f"warnings main.cpp: base {len(wb)}, split {len(wn)}: {'EQUAL' if wb == wn else 'DIFFER'}")
    fails += wb != wn
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    split_bind.gated_exit(main(), REV, ".", ["mod/Nioh3CamKiProbe/src"], cwd=REPO)
