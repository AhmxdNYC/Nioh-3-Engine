r"""split_proof_164050.py - offline proof for the cx-pc/1 #164050 EngineFix splits (POD-only fns >40 lines, no game):
frameoverlap.cpp TestAction 52->48 (TestWatchdogPath: the case 8 block),
zinflate.cpp Repl<W> 50->37 (ReplPre: the W 2 sum precheck; ReplFallback: the fallback log + game inflate tail,
`return ReplFallback(...);` <- its body ending in its own return),
menu/present.h SampleRates 49->38 (SampleSnap: the counter re-base block).

    py -I mod/Nioh3EngineFix/tests/split_proof_164050.py [base-rev, default a16a97a6 = rewrite/untangle before the split]

Steps as split_proof_163862.py: (1) helpers static __forceinline; (2) each call replaced by its bound body (+ glue) must
give the base function's C tokens; (3) whole file with helpers removed token-IDENTICAL; (4) tampers CAUGHT;
(5) TUs compile with build.bat's cl flags to equal warnings; (6) split_bind.gated_exit: binding + MSVC /O2 codegen gate.
Undone because MSVC /O2 code changed (split_codegen CHANGED): TestAction case 11 block (TestStagedRestore, bigger
frame), its per-group restore loop body (TestRestoreGroup), Repl's verify-chunk block (ReplVerify, VerifyEnd inlined
differently). Ends "ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else tools\msvc\setup_x64.bat.
"""
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

EF = Path(__file__).resolve().parents[1]
REPO = EF.parents[1]
sys.path.insert(0, str(REPO / "mod" / "shared"))
import split_bind as sb  # noqa: E402

BASE = sys.argv[1] if len(sys.argv) > 1 else "a16a97a6"
OUT = EF / "build" / "split164050"
FLAGS = "/nologo /c /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["frameoverlap.cpp", "zinflate.cpp", "menu.cpp"]
_setup = Path(os.environ["N3_MSVC_SETUP"]) if os.environ.get("N3_MSVC_SETUP") else REPO / "tools" / "msvc" / "setup_x64.bat"
PRE = ('call "%s" >nul && ' % _setup) if _setup.exists() else ""


class GlueError(Exception):
    pass


def fn(text, sig):
    """function text from its signature through the matching closing brace"""
    if text.count(sig) != 1:
        raise GlueError(sig)
    a = text.index(sig)
    i, depth = text.index("{", a + len(sig) - 1), 0
    for j in range(i, len(text)):
        depth += {"{": 1, "}": -1}.get(text[j], 0)
        if depth == 0:
            return text[a:j + 1]
    raise GlueError(sig)


def seq_find(t, pat, start=0):
    for i in range(start, len(t) - len(pat) + 1):
        if t[i:i + len(pat)] == pat:
            return i
    return -1


def calls(t, name):
    """[(start, end)] token spans of every `name ( ... )` call in t"""
    out, i = [], 0
    while True:
        i = seq_find(t, [name, "("], i)
        if i < 0:
            return out
        out.append((i, sb._close(t, i + 1) + 1))
        i += 1


def bound(src, hsig, call_toks):
    """helper body tokens with the parameters bound to the call's arguments"""
    return sb.tokens(sb.bind(fn(src, hsig), " ".join(call_toks)))


def expand(src, t, h, inner=()):
    """replace every call statement of helper h in token list t by its bound body + glue (h: name, sig, kind); helper
    calls inside that body (inner: RemoteSetDefault -> MarkSet) are expanded first"""
    name, hsig, kind = h
    while True:
        cs = calls(t, name)
        if not cs:
            return t
        a, b = cs[0]
        body = bound(src, hsig, t[a:b])
        for ih in inner:
            body = expand(src, body, ih)
        if kind == "stmt":  # `H(args);` <- body
            if t[b] != ";":
                raise GlueError(name)
            t = t[:a] + body + t[b + 1:]
        elif kind == "ret":  # `return H(args);` <- body (which ends in its own `return ...;`)
            if t[a - 1] != "return" or t[b] != ";":
                raise GlueError(name)
            t = t[:a - 1] + body + t[b + 1:]
        elif kind == "retbreak":  # `H(args);` inside a switch case <- body with `return;` -> `break;`
            if t[b] != ";":
                raise GlueError(name)
            body = sb.tokens(" ".join(body).replace("return ;", "break ;"))
            t = t[:a] + body + t[b + 1:]
        elif kind == "bad2":  # `if (H(args)) return 2;` <- body minus trailing `return false;`, `return true;` -> `return 2;`
            if t[a - 2:a] != ["if", "("] or t[b:b + 4] != [")", "return", "2", ";"]:
                raise GlueError(name)
            s = " ".join(body)
            if not s.endswith("return false ;") or "return false ;" in s[:-len("return false ;")]:
                raise GlueError(name)
            body = sb.tokens(s[:-len("return false ;")].replace("return true ;", "return 2 ;"))
            t = t[:a - 2] + body + t[b + 4:]
        elif kind == "retf":  # `uint8_t* f = H(args);` <- body minus trailing `return f;`
            if t[a - 4:a] != ["uint8_t", "*", "f", "="] or t[b] != ";":
                raise GlueError(name)
            s = " ".join(body)
            if not s.endswith("return f ;") or "return" in s[:-len("return f ;")]:
                raise GlueError(name)
            t = t[:a - 4] + sb.tokens(s[:-len("return f ;")]) + t[b + 1:]
        else:
            raise GlueError(kind)


SRC = "mod/Nioh3EngineFix/src/"
TA_SIG = "void TestAction(int v) {"
TWP = ("TestWatchdogPath", "static __forceinline void TestWatchdogPath(", "stmt")
REPL_SIG = "uint64_t Repl(void* dst, uint32_t cap, uint64_t* outLen, const void* src, uint32_t csize) {"
RPRE = ("ReplPre", "static __forceinline void ReplPre(", "stmt")
RFB = ("ReplFallback", "static __forceinline uint64_t ReplFallback(", "ret")
SR_SIG = "void SampleRates(ULONGLONG t) {"
SNAP = ("SampleSnap", "static __forceinline void SampleSnap(", "stmt")
GROUPS = [("frameoverlap.cpp TestAction", SRC + "frameoverlap.cpp", TA_SIG, [TWP], [TWP]),
          ("zinflate.cpp Repl", SRC + "zinflate.cpp", REPL_SIG, [RPRE, RFB], [RPRE, RFB]),
          ("menu/present.h SampleRates", SRC + "menu/present.h", SR_SIG, [SNAP], [SNAP])]


def untemplate(t, helpers):
    """`H < W > (` -> `H (`: Repl's helpers are template <int W> (pc2 #164224: a runtime W lost C4127); the body's W
    is Repl's own template argument, so the bound body reads the same W"""
    names = {h[0] for h in helpers}
    out, i = [], 0
    while i < len(t):
        out.append(t[i])
        i += 4 if t[i] in names and t[i + 1:i + 5] == ["<", "W", ">", "("] else 1
    return out


def rebuild(src, sig, helpers):
    """the split function's tokens with every helper call replaced by its bound body (+ glue)"""
    t = untemplate(sb.tokens(fn(src, sig)), helpers)
    for h in helpers:
        t = expand(src, t, h, [x for x in helpers if x is not h])
    return t


def base_text(rev, rel):
    return subprocess.run(["git", "show", f"{rev}:{rel}"], cwd=REPO, check=True, capture_output=True).stdout.decode("utf-8")


def whole(src, gi):
    """the split file with the function rebuilt and every helper definition removed, as tokens"""
    label, rel, sig, helpers, defs = GROUPS[gi]
    t = src.replace(fn(src, sig), " ".join(rebuild(src, sig, helpers)), 1)
    for _, hsig, _ in defs:
        f = fn(t, hsig)
        tf = "template <int W>" + chr(10) + f
        t = t.replace(tf, "", 1) if tf in t else t.replace(f, "", 1)
    return sb.tokens(t)


def check_fn(src, gi):
    label, rel, sig, helpers, defs = GROUPS[gi]
    return rebuild(src, sig, helpers)


TAMPERS = [  # (group, function holding it, old, new): helper body tampers + one call-site argument change per call
    (0, "static __forceinline void TestWatchdogPath(", "Disable(12, ", "Disable(13, "),
    (0, "static __forceinline void TestWatchdogPath(", "Restore(\"test: watchdog path without a stall\")", "Restore(\"test: watchdog path\")"),
    (0, TA_SIG, "        TestWatchdogPath();\n", "        Rearm();\n"),
    (1, "static __forceinline void ReplPre(", "plen = csize - 8;", "plen = csize;"),
    (1, "static __forceinline void ReplPre(", "if (csize < 8 + 6)", "if (csize < 8 + 5)"),
    (1, "static __forceinline uint64_t ReplFallback(", "if (k < 3 || k == 100", "if (k < 4 || k == 100"),
    (1, "static __forceinline uint64_t ReplFallback(", "return Game(W)(dst, cap, outLen, src, csize);", "return Game(W)(dst, cap, outLen, src, cap);"),
    (1, REPL_SIG, "ReplPre<W>(src, csize, pay, plen, pre)", "ReplPre<W>(src, plen, pay, csize, pre)"),
    (1, REPL_SIG, "ReplPre<W>(src, csize, pay", "ReplPre<0>(src, csize, pay"),
    (1, REPL_SIG, "ReplFallback<W>(t, pre, dst, cap, outLen, src, csize)", "ReplFallback<W>(t, pre, dst, cap, outLen, pay, plen)"),
    (2, "static __forceinline void SampleSnap(", "r.gf = ReadPtr(g_host.gfWaits);", "r.gf = ReadPtr(g_host.gfTicks);"),
    (2, "static __forceinline void SampleSnap(", "    r.ds = ReadPtr(g_host.dsWaits);\n", ""),
    (2, SR_SIG, "    SampleSnap(r);\n", "    SampleSnap(g_rates);\n"),
]


def warnings(src, tag):
    """warning lines of TUS compiled from src (a mod/Nioh3EngineFix/src dir) with build.bat's cl flags; line numbers masked"""
    o = OUT / ("obj_" + tag)
    o.mkdir(parents=True, exist_ok=True)
    res = {}
    for tu in TUS:
        r = subprocess.run('cmd /s /c "' + PRE + f'cl {FLAGS} /Fo"{o}\\\\" "{src / tu}""', cwd=src, capture_output=True,
                           text=True, errors="replace")
        out = r.stdout + r.stderr
        if r.returncode:
            sys.exit(f"compile failed ({tag}): {tu}\n{out[-3000:]}")
        res[tu] = sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)
    return res


def base_tree():
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tops = [t for t in subprocess.run(["git", "ls-tree", "--name-only", BASE], cwd=REPO, check=True, capture_output=True,
                                      text=True).stdout.split() if t == "mod" or t.endswith(".h")]
    tar = subprocess.run(["git", "archive", BASE, *tops], cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d, filter="data")
    return d / "mod" / "Nioh3EngineFix" / "src"


def main():
    fails = 0
    for label, rel, sig, helpers, defs in GROUPS:
        s = (REPO / rel).read_text(encoding="utf-8")
        for _, hsig, _ in defs:
            ok = s.count(hsig) == 1
            print(f"  {hsig.split('(')[0].split()[-1]}: {'static __forceinline' if ok else 'NOT static __forceinline'}")
            fails += not ok
    srcs, bases = [], []
    for gi, (label, rel, sig, helpers, defs) in enumerate(GROUPS):
        old = base_text(BASE, rel).replace("\r\n", "\n")
        new = (REPO / rel).read_text(encoding="utf-8").replace("\r\n", "\n")
        srcs.append(new)
        b = sb.tokens(fn(old, sig))
        bases.append(b)
        try:
            got = check_fn(new, gi)
        except GlueError as e:
            got = [f"GLUE ERROR {e}"]
        if got == b:
            print(f"{label}: IDENTICAL ({len(got)} tokens) vs {BASE}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(b, got)) if x != y), min(len(b), len(got)))
            print(f"{label}: DIFFER at token {i} (base {len(b)}, rebuilt {len(got)})\n  base: {' '.join(b[max(0, i - 8):i + 8])}\n"
                  f"  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
        same = whole(new, gi) == sb.tokens(old)
        print(f"{label}: whole file (function rebuilt, helpers removed) {'IDENTICAL' if same else 'DIFFER'} vs {BASE}")
        fails += not same
    caught_n = 0
    for gi, where, old, new in TAMPERS:
        s = srcs[gi]
        assert s.count(old) == 1, (where, old)
        assert old in fn(s, where), (where, old)
        t = s.replace(old, new)
        try:
            caught = check_fn(t, gi) != bases[gi]
        except (GlueError, ValueError):
            caught = True
        caught_n += caught
        print(f"  tamper {where.split('(')[0].split()[-1]}: {old.strip()[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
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
    sb.gated_exit(main(), BASE, ".", ["mod/Nioh3EngineFix/src"], cwd=str(REPO))
