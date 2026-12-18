r"""split_proof_162343.py - offline proof for the performance-ally #162343 EngineFix splits (41-60 tier, no game):
  psomemo.cpp  PmFind     44 -> 33  (PmGeneration: the count/capacity/root generation check, verbatim)
  psoswap.cpp  ParseBlob  41 -> 30  (ParseBlobHash: the HASH part read, verbatim;
                                     ParseBlobKey: the container key / FNV-1a of an unsigned container, verbatim)

    py -I mod/Nioh3EngineFix/tests/split_proof_162343.py [base-rev, default 60e252347 = untangle + claims row]

Each helper body is put back in place of its call ({ } where the original was a block) and the C++ token stream
(comments and whitespace ignored) must be IDENTICAL to the base function; the rest of each file minus the split
function and its helpers must be token-identical too; every call passes each helper parameter by its own name; every
tamper must DIFFER; each TU compiled with zig clang++ (-Wall -Wextra -fms-extensions; -fasync-exceptions
crashes clang 22 on psoswap.cpp's __try, base too) must give equal warnings for base
and split sources. Ends "ALL SPLIT PROOFS OK". (MSVC cl /W4 warnings: run on Windows by the independent prover.)
"""
import io
import re
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

EF = Path(__file__).resolve().parents[1]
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
    PmFind sits in namespace psomemo { namespace {"""
    ms = list(re.finditer(r"^[ \t]*[A-Za-z_][^\n;=]*\b%s\([^\n;]*\)\s*\{" % re.escape(name), text, re.M))
    assert len(ms) == 1, (name, len(ms))
    i, depth = ms[0].end() - 1, 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[ms[0].start():j + 1]
    raise KeyError(name)

REV = sys.argv[1] if len(sys.argv) > 1 else "60e252347"
# (file, function, [(call statement, template that puts the helper body B back, helper)])
SPLITS = [
    ("psomemo.cpp", "PmFind", [("PmGeneration(cache);", "{B}", "PmGeneration")]),
    ("psoswap.cpp", "ParseBlob", [
        ("ParseBlobHash(part, out);", "{B}", "ParseBlobHash"),
        ("ParseBlobKey(p, size, out);", "{B}", "ParseBlobKey"),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("psomemo.cpp", "if (cnt != g_count || cap != g_cap || root != g_root) {", "if (cnt != g_count || cap != g_cap) {"),
    ("psomemo.cpp", "g_tab[i].valid = 0;", "g_tab[i].valid = 1;"),
    ("psomemo.cpp", "        ++g_flush;\n", "        ++g_look;\n"),
    ("psomemo.cpp", "*reinterpret_cast<const uint32_t*>(cb + kCapOff);", "*reinterpret_cast<const uint32_t*>(cb + kCountOff);"),
    ("psomemo.cpp", "    PmGeneration(cache);", "    PmGeneration(key);"),
    ("psoswap.cpp", "memcpy(&out.hkey.b, part + 20, 8);", "memcpy(&out.hkey.b, part + 16, 8);"),
    ("psoswap.cpp", "out.hasHash = out.hkey.a || out.hkey.b;", "out.hasHash = out.hkey.a && out.hkey.b;"),
    ("psoswap.cpp", "            ParseBlobHash(part, out);", "            ParseBlobHash(p, out);"),
    ("psoswap.cpp", "memcpy(&out.key.b, p + 12, 8);", "memcpy(&out.key.b, p + 8, 8);"),
    ("psoswap.cpp", "h = (h ^ p[i]) * 0x100000001b3ull;", "h = (h + p[i]) * 0x100000001b3ull;"),
    ("psoswap.cpp", "        out.key.fnv = 1;", "        out.key.fnv = 0;"),
    ("psoswap.cpp", "    ParseBlobKey(p, size, out);", "    ParseBlobKey(p, len, out);"),
]


def rel(f):
    return "mod/Nioh3EngineFix/src/" + f


def body(src, name):
    t = func_text(src, name)
    return t[t.index("{") + 1:t.rindex("}")]


def params(src, name):
    t = func_text(src, name)
    return [re.findall(r"\w+", p)[-1] for p in t[t.index("(") + 1:t.index(")")].split(",")]


def rebuild(src, fn, calls):
    f = func_text(src, fn)
    for call, tmpl, helper in calls:
        assert f.count(call) <= 1, call
        f = f.replace(call, tmpl.format(B=body(src, helper)))  # a changed call (tamper) stays in place and so DIFFERs
    return f


def rest(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return tokens(src)


def args_bound(src, calls):
    bad = 0
    for call, _, helper in calls:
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
        same = rest(new, [fn] + [c[2] for c in calls]) == rest(base, [fn])
        bad += not same
        print(f"  rest of {f}: {'IDENTICAL' if same else 'DIFFER'}")
    return bad


def warnings(tree):
    res = {}
    with tempfile.TemporaryDirectory() as td:
        for f, _, _ in SPLITS:
            r = zig_cxx(["-target", "x86_64-windows-gnu", "-std=c++17", "-O2", "-fms-extensions", "-DUNICODE", "-D_UNICODE", "-DNDEBUG", "-Wall", "-Wextra", "-c", "src/" + f,
                        "-o", str(Path(td) / (f + ".o"))], tree)
            out = r.stdout + r.stderr
            if r.returncode:
                sys.exit(f"compile failed ({tree} {f})\n{out[-3000:]}")
            res[f] = sorted(re.sub(r":\d+:\d+:", ":L:", re.sub(r"^.*?src[\\/]", "", l)).strip() for l in out.splitlines() if "warning:" in l)
    return res


def base_warnings():
    with tempfile.TemporaryDirectory() as td:
        tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared"], cwd=REPO, check=True,
                             capture_output=True).stdout
        tarfile.open(fileobj=io.BytesIO(tar)).extractall(td, filter="data")
        return warnings(Path(td) / "mod" / "Nioh3EngineFix")


def main():
    srcs = {f: (EF / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n") for f, _, _ in SPLITS}
    fails = check(srcs)
    for f, old, new in TAMPERS:
        assert srcs[f].count(old) == 1, old
        caught = check(dict(srcs, **{f: srcs[f].replace(old, new)}), quiet=True) > 0
        print(f"  tamper {f} {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    wb, wn = base_warnings(), warnings(EF)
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
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
