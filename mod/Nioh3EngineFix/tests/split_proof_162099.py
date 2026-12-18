r"""split_proof_162099.py - offline proof for the cx-pc2/1 #162099 EngineFix splits (41-60 tier, no game):
gimerge.cpp HookDevice -> GmHookDevVt, GmProbeResVt; gpuprof.cpp InternName -> GpNameAscii, GpNameDigits, GpNameInsert;
psoswap.cpp IndexHot -> PshName, PshScanDir, PshCommit.

    py -I tests/split_proof_162099.py [base-rev, default c350e088b = rewrite/untangle before this split]

Also checks every helper is declared __forceinline (the call check is tests/split_disasm_162099.py).

The check puts every helper body back in place of its call (each is a plain call -> its body).
The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, gimerge.cpp, gpuprof.cpp and psoswap.cpp
are compiled with build.bat's cl flags from base and split sources: warnings must be equal
(line numbers masked). Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else
the pmsvc one.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "c350e088b"
REPO = EF.parents[1]
OUT = EF / "build" / "split162099"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["gimerge.cpp", "gpuprof.cpp", "psoswap.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split162099/base"""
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
    f = fn(text, sig)
    return f[f.index("{") + 1:f.rindex("}")]


class GlueError(Exception):
    pass


def put(text, old, new):
    if text.count(old) != 1:
        raise GlueError(old)
    return text.replace(old, new)


def bool_body(s, sig):
    """a 'false = stop' helper as the original inline code: drop the trailing 'return true;', 'return false;' -> 'return;'"""
    b = body(s, sig).rstrip()
    if not b.endswith("return true;") or b.count("return false;") != 1:
        raise GlueError(sig)
    return b[:-len("return true;")].replace("return false;", "return;")


def ret_body(s, sig, ok, bad, repl):
    """a helper whose trailing 'ok' return and early 'bad' returns map back to the inline code: drop the trailing ok, bad -> repl"""
    b = body(s, sig).rstrip()
    if not b.endswith(ok) or bad not in b:
        raise GlueError(sig)
    b = b[:-len(ok)]
    if ok in b:
        raise GlueError(sig)
    return b.replace(bad, repl)


def blk(s, sig):
    return "{" + body(s, sig) + "}"


def cont_body(s, sig, ok, bad, repl):
    """helper body mapped back to inline loop code: drop the trailing ok return (if any), bad -> repl"""
    b = body(s, sig).rstrip()
    if ok:
        if not b.endswith(ok):
            raise GlueError(sig)
        b = b[:-len(ok)]
        if ok in b:
            raise GlueError(sig)
    if bad not in b:
        raise GlueError(sig)
    return b.replace(bad, repl)


def rebuild_with(steps):
    def rb(s, sig):
        d = fn(s, sig)
        for call, hsig, kind in steps:
            if kind == "body":
                d = put(d, call, body(s, hsig))
            elif kind == "cont":
                d = put(d, call, cont_body(s, hsig, "return false;", "return true;", "continue;"))
            else:  # "loop": a loop body whose 'continue;' became 'return;'
                d = put(d, call, cont_body(s, hsig, None, "return;", "continue;"))
        return d
    return rb


GMD_SIG = "void HookDevice(IUnknown* obj) {"
GMD = [("GmHookDevVt(vt);", "void GmHookDevVt(", "body"), ("GmProbeResVt(dev);", "void GmProbeResVt(", "body")]
GPN_SIG = "int InternName(UINT meta, const void* data, UINT size) {"
GPN = [("GpNameAscii(meta, data, size, buf, n);", "void GpNameAscii(", "body"), ("GpNameDigits(buf, n);", "void GpNameDigits(", "body"),
       ("return GpNameInsert(buf, h);", "int GpNameInsert(", "body")]
PSH_SIG = "int IndexHot() {"
PSH = [("PshName(s, sd);", "void PshName(", "body"), ("PshScanDir(s, dir);", "void PshScanDir(", "body"),
       ("PshCommit(s);", "void PshCommit(", "body")]
SRC = "mod/Nioh3EngineFix/src/"
GROUPS = [("gimerge.cpp HookDevice", SRC + "gimerge.cpp", GMD_SIG, lambda s: rebuild_with(GMD)(s, GMD_SIG)),
          ("gpuprof.cpp InternName", SRC + "gpuprof.cpp", GPN_SIG, lambda s: rebuild_with(GPN)(s, GPN_SIG)),
          ("psoswap.cpp IndexHot", SRC + "psoswap.cpp", PSH_SIG, lambda s: rebuild_with(PSH)(s, PSH_SIG))]
HELPERS = [(0, h) for _, h, _ in GMD] + [(1, h) for _, h, _ in GPN] + [(2, h) for _, h, _ in PSH]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "void GmHookDevVt(", "known |= g_dev[i].vt == vt;", "known |= g_dev[i].vt != vt;"),
    (0, "void GmProbeResVt(", "rd.Width = 65536;", "rd.Width = 65535;"),
    (0, GMD_SIG, "GmProbeResVt(dev);", "GmProbeResVt(nullptr);"),
    (1, "void GpNameAscii(", "const bool wide = meta != 1", "const bool wide = meta != 0"),
    (1, "void GpNameDigits(", "if (runs >= 2) {", "if (runs >= 3) {"),
    (1, "int GpNameInsert(", "InterlockedIncrement(&g_nameCount);", "InterlockedDecrement(&g_nameCount);"),
    (1, GPN_SIG, "GpNameDigits(buf, n);", "GpNameDigits(buf, n - 1);"),
    (2, "void PshName(", "s.name[k] = 0;", "s.name[k + 1] = 0;"),
    (2, "void PshScanDir(", "int pol = 1;", "int pol = 0;"),
    (2, "void PshCommit(", "++g_hotN;", "--g_hotN;"),
    (2, PSH_SIG, "PshCommit(s);", "PshCommit(g_hotSets[0]);"),
]


def main():
    fails = 0
    for gi, hsig in HELPERS:
        ok = ("__forceinline " + hsig) in (REPO / GROUPS[gi][1]).read_text(encoding="utf-8")
        print(f"  {hsig.split(' ', 1)[1][:-1]}: {'__forceinline' if ok else 'NOT __forceinline'}")
        fails += not ok
    srcs, bases = [], []
    for label, rel, sig, rb in GROUPS:
        old = base_text(REV, rel).replace("\r\n", "\n")
        new = (REPO / rel).read_text(encoding="utf-8").replace("\r\n", "\n")
        srcs.append(new)
        b = tokens(fn(old, sig))
        bases.append(b)
        got = tokens(rb(new))
        if got == b:
            print(f"{label}: IDENTICAL ({len(got)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
            print(f"{label}: DIFFER at token {i} (base {len(b)}, rebuilt {len(got)})\n  base: {' '.join(b[max(0, i - 8):i + 8])}\n"
                  f"  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
    caught_n = 0
    for gi, where, old, new in TAMPERS:
        s = srcs[gi]
        assert s.count(old) == 1, (where, old)
        assert old in fn(s, where), (where, old)
        t = s.replace(old, new)
        try:
            caught = tokens(GROUPS[gi][3](t)) != bases[gi]
        except GlueError:
            caught = True
        caught_n += caught
        print(f"  tamper {where.split('(')[0]}: {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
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


# #163154 recut: split b23e2b81d (HookDevice/InternName/IndexHot) changed /O2 code (split_codegen gate 10e4f20ca, b23e2b81d^..b23e2b81d CHANGED:
# __forceinline kept no helper call, but HookDevice/InternName/IndexHot and psoswap dtors compile differently), so the split is undone on the tip. With GmHookDevVt gone this proof is the recut check: the tip == the tip with
# the split undone.
RECUT_SPLITS = ["b23e2b81d"]
RECUT_PATHS = ["mod/Nioh3EngineFix/src/gimerge.cpp", "mod/Nioh3EngineFix/src/gpuprof.cpp", "mod/Nioh3EngineFix/src/psoswap.cpp"]


def recut():
    if "void GmHookDevVt(" in (EF / "src" / "gimerge.cpp").read_text(encoding="utf-8"):
        return None
    from split_recut import recut_gate, recut_rev  # noqa: E402
    rev = recut_rev(Path(__file__).name, RECUT_PATHS, REPO)
    print(f"#162099 split undone (recut #163154): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate("Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS, rev, REPO)


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    _rc = recut()
    if _rc is not None:
        sys.exit(_rc)
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
