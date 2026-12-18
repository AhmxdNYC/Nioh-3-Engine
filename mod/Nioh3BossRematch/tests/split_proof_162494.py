r"""split_proof_162494.py - offline proof for the PstFooter split of #162458 (the two soul_core_tuning_menu.h cuts
were dropped: MSVC /O2 code differed, #162494). BossRematch 41-60 tier, no game:
  practice_stats_menu.h    PstFooter    44 -> 20  (PstFooterSwitch: the final item - kItPstBase switch, verbatim; returned)
  Helpers are static __forceinline from the start (MSVC C4714 tells if one is not inlined).

    py -I mod/Nioh3BossRematch/tests/split_proof_162494.py [base-rev, default 21d8db85d = untangle tip]

Each helper body is put back in place of its call and the C++ token stream (comments and whitespace ignored) must be
IDENTICAL to the base function; the rest of each file minus the split functions and their helpers token-identical; every
call passes each helper parameter by its own name; every tamper must DIFFER; rematch.cpp (the TU including both headers)
compiled with zig clang++ -Wall -Wextra -fms-extensions and build.bat's defines must give equal warnings for base and
split. Ends "ALL SPLIT PROOFS OK". (MSVC cl /W4: run on Windows by the independent prover.)
"""
import io
import re
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

EF = Path(__file__).resolve().parents[1]  # mod/Nioh3BossRematch
sys.path.insert(0, str(EF.parent / "Nioh3Training" / "tests"))
from split_proof_lib import REPO, base_text, compare, tokens  # noqa: E402


def zig_cxx(args, cwd):
    """`python -m ziglang c++ ARGS` with a fresh zig cache (a cache hit prints no warnings; split_proof_lib.zig_cc)"""
    import os
    import shutil
    cache = tempfile.mkdtemp(prefix="zigcache-")
    try:
        return subprocess.run([sys.executable, "-m", "ziglang", "c++"] + list(args), cwd=cwd, capture_output=True,
                              text=True, errors="replace", env=dict(os.environ, ZIG_LOCAL_CACHE_DIR=cache, ZIG_GLOBAL_CACHE_DIR=cache))
    finally:
        shutil.rmtree(cache, ignore_errors=True)


def func_text(text, name):
    """definition of name (signature line through matching brace); split_proof_lib.func_text sees top-level only and
    also finds static/inline/namespaced definitions"""
    ms = list(re.finditer(r"^[ \t]*[A-Za-z_][^\n;=]*\b%s\([^\n;]*\)\s*\{" % re.escape(name), text, re.M))
    assert len(ms) == 1, (name, len(ms))
    i, depth = ms[0].end() - 1, 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[ms[0].start():j + 1]
    raise KeyError(name)

REV = sys.argv[1] if len(sys.argv) > 1 else "21d8db85d"
# #163859: the split side is the recorded split commit, not the working tree (later commits edit these files); "." = working tree
SPLIT = sys.argv[2] if len(sys.argv) > 2 else "dc58fd48e"
# (file, function, [(call statement, template that puts the helper body B back, helper, dropped helper lines)])
SPLITS = [
    ("practice_stats_menu.h", "PstFooter", [("return PstFooterSwitch(item);", "{B}", "PstFooterSwitch", [])]),
]
TUS = ["rematch.cpp"]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("practice_stats_menu.h", "case PS_KI_LOG: return \"Write", "case PS_KI_FLOOR: return \"Write"),
    ("practice_stats_menu.h", "    switch (item - kItPstBase) {", "    switch (item - kItPstBase - 1) {"),
    ("practice_stats_menu.h", "    return PstFooterSwitch(item);", "    return PstFooterSwitch(item + 1);"),
]

def rel(f):
    return "mod/Nioh3BossRematch/src/" + f


def body(src, name):
    t = func_text(src, name)
    return t[t.index("{") + 1:t.rindex("}")]


def params(src, name):
    t = func_text(src, name)
    return [re.findall(r"\w+", p)[-1] for p in t[t.index("(") + 1:t.index(")")].split(",")]


def rebuild(src, fn, calls):
    f = func_text(src, fn)
    for call, tmpl, helper, drop in calls:
        b = body(src, helper)
        for d in drop:  # the added final line; a tampered one stays and so DIFFERs
            i = b.rfind("    " + d + "\n")
            if i >= 0:
                b = b[:i] + b[i + len(d) + 5:]
        assert f.count(call) <= 1, call
        f = f.replace(call, tmpl.format(B=b))  # a changed call (tamper) stays in place and so DIFFERs
    return f


def rest(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return tokens(src)


def args_bound(src, calls):
    bad = 0
    for call, _, helper, _ in calls:
        got = [a.strip() for a in call[call.index(helper + "(") + len(helper) + 1:].split(")")[0].split(",")]
        want = params(src, helper)
        if got != want:
            print(f"  args {helper}: call {got} != params {want}")
            bad += 1
    return bad


def check(srcs, quiet=False):
    bad = 0
    for f, fn, calls in SPLITS:
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        new = srcs[f]
        if quiet:
            bad += tokens(rebuild(new, fn, calls)) != tokens(func_text(base, fn))
            continue
        bad += compare(f"{f} {fn} rebuilt vs {REV}", func_text(base, fn), rebuild(new, fn, calls))
        nb = args_bound(new, calls)
        print(f"  args of {fn} helpers: {'BOUND' if not nb else 'MISMATCH'}")
        bad += nb
    for f in sorted({sp[0] for sp in SPLITS}):
        if quiet:
            break
        fns = [fn for ff, fn, _ in SPLITS if ff == f]
        helpers = [c[2] for ff, _, calls in SPLITS if ff == f for c in calls]
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        same = rest(srcs[f], fns + helpers) == rest(base, fns)
        bad += not same
        print(f"  rest of {f}: {'IDENTICAL' if same else 'DIFFER'}")
    return bad


def warnings(tree):
    res = {}
    with tempfile.TemporaryDirectory() as td:
        for f in TUS:
            r = zig_cxx(["-target", "x86_64-windows-gnu", "-std=c++17", "-O2", "-fms-extensions", "-DUNICODE", "-D_UNICODE", "-DNDEBUG", "-DBR_SOULCORE=1", "-Wall", "-Wextra", "-c", "src/" + f,
                        "-o", str(Path(td) / (f + ".o"))], tree)
            out = r.stdout + r.stderr
            if r.returncode:
                sys.exit(f"compile failed ({tree} {f})\n{out[-3000:]}")
            res[f] = sorted(re.sub(r":\d+:\d+:", ":L:", re.sub(r"^.*?src[\\/]", "", l)).strip() for l in out.splitlines() if "warning:" in l)
    return res


def base_warnings(rev=None):
    if rev == ".":
        return warnings(EF)
    with tempfile.TemporaryDirectory() as td:
        tar = subprocess.run(["git", "archive", rev or REV, "mod"], cwd=REPO, check=True,
                             capture_output=True).stdout
        tarfile.open(fileobj=io.BytesIO(tar)).extractall(td, filter="data")
        return warnings(Path(td) / "mod" / "Nioh3BossRematch")


def main():
    srcs = {f: ((EF / "src" / f).read_text(encoding="utf-8") if SPLIT == "." else base_text(SPLIT, rel(f))).replace("\r\n", "\n")
            for f in {sp[0] for sp in SPLITS}}
    fails = check(srcs)
    for f, old, new in TAMPERS:
        assert srcs[f].count(old) == 1, old
        caught = check(dict(srcs, **{f: srcs[f].replace(old, new)}), quiet=True) > 0
        print(f"  tamper {f} {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    wb, wn = base_warnings(), base_warnings(SPLIT)
    for f in wb:
        same = wb[f] == wn[f]
        print(f"warnings {f}: base {len(wb[f])}, split {len(wn[f])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base only :", sorted(set(wb[f]) - set(wn[f])), "\n  split only:", sorted(set(wn[f]) - set(wb[f])))
        fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, SPLIT, ["mod/Nioh3BossRematch/src"], cwd=_os.path.join(_t, "..", "..", ".."))
