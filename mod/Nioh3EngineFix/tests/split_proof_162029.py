r"""split_proof_162029.py - offline proof for the cx-pc #162029 EngineFix splits (no game), all in crashupload.cpp:
BuildMods -> BmModsJson (-> BmPutMod), BmLoadersJson; CaptureSettings -> CsParse; OnCrashImpl -> OcCopyRing, OcCapture,
OcBuild, OcWrite.

    py -I tests/split_proof_162029.py [base-rev, default ae37f3ef = rewrite/untangle with the claim rows, before this split]

The check puts every helper body back in place of its call: a plain call -> its body; 'size_t n = OcBuild(..);' -> OcBuild's
body without its trailing 'return n;' (the body declares 'size_t n = 0;' itself). Nested BmPutMod is undone after BmModsJson.
The rebuilt function's C token stream (comments and whitespace ignored) must be IDENTICAL to the base revision's. Then every
helper and each dispatcher gets one tamper and the same rebuild must DIFFER, so the check is real. Last, crashupload.cpp is
compiled with build.bat's cl flags from base and split sources: warnings must be equal (line numbers masked). Ends
"ALL SPLIT PROOFS OK". MSVC: env N3_MSVC_SETUP, else the repo's tools\msvc\setup_x64.bat, else the pmsvc one.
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
REV = sys.argv[1] if len(sys.argv) > 1 else "ae37f3ef"
REPO = EF.parents[1]
OUT = EF / "build" / "split162029"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["crashupload.cpp"]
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
    """REV's EF src + the shared headers the TUs reach under build/split162029/base"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared", "mod/settings", "mod/menu_navigation.h",
                          "mod/rematch_menu_bridge.h", "mod/Nioh3Training/src"], cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d)
    return d / "mod" / "Nioh3EngineFix" / "src"


def fn(text, sig):
    """Text of the function whose definition starts with sig (signature through matching closing brace). Braces inside
    string and char literals and comments are skipped (BmPutMod writes a JSON '{' literal)."""
    a = text.index(sig)
    depth, j, n = 0, text.index("{", a), len(text)
    while j < n:
        c = text[j]
        if c in "\"'":
            j += 1
            while text[j] != c:
                j += 2 if text[j] == "\\" else 1
        elif text.startswith("//", j):
            j = text.index(chr(10), j)
            continue
        elif text.startswith("/*", j):
            j = text.index("*/", j) + 1
        elif c in "{}":
            depth += 1 if c == "{" else -1
            if depth == 0:
                return text[a:j + 1]
        j += 1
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


# ---- crashupload.cpp ----
CU_REL = "mod/Nioh3EngineFix/src/crashupload.cpp"
BM_SIG = "void BuildMods() {"
CS_SIG = "void CaptureSettings() {"
OC_SIG = "void OnCrashImpl(const char* reason, const EXCEPTION_RECORD* er, const CONTEXT* ctx, const char* const* ring, int ringN, unsigned budget) {"


def bm_rebuild(s):
    d = fn(s, BM_SIG)
    d = put(d, "BmModsJson();", body(s, "void BmModsJson() {"))
    d = put(d, "BmPutMod(j, fd, count);", body(s, "void BmPutMod(J& j, const WIN32_FIND_DATAW& fd, int& count) {"))
    d = put(d, "BmLoadersJson();", body(s, "void BmLoadersJson() {"))
    return d


def cs_rebuild(s):
    d = fn(s, CS_SIG)
    return put(d, "CsParse(j, m, buf, got, count, truncated);", body(s, "void CsParse(J& j, const mod_roster::Mod& m, char* buf"))


def oc_rebuild(s):
    d = fn(s, OC_SIG)
    d = put(d, "OcCopyRing(ring, ringN, efN);", body(s, "void OcCopyRing(const char* const* ring, int ringN, int& efN) {"))
    d = put(d, "OcCapture(er, ctx);", body(s, "void OcCapture(const EXCEPTION_RECORD* er, const CONTEXT* ctx) {"))
    b = body(s, "size_t OcBuild(const char* reason").rstrip()
    if not b.endswith("return n;") or b.count("return") != 1:
        raise GlueError("OcBuild")
    d = put(d, "size_t n = OcBuild(reason, er, ctx, efN);", b[:-len("return n;")])
    d = put(d, "OcWrite(n, budget);", body(s, "void OcWrite(size_t n, unsigned budget) {"))
    return d


GROUPS = [("crashupload.cpp BuildMods", CU_REL, BM_SIG, bm_rebuild), ("crashupload.cpp CaptureSettings", CU_REL, CS_SIG, cs_rebuild),
          ("crashupload.cpp OnCrashImpl", CU_REL, OC_SIG, oc_rebuild)]

TAMPERS = [  # (group index, function holding it, old, new) on the split source; one per helper + one per dispatcher
    (0, "void BmPutMod(", 'snprintf(ver, sizeof ver, "%d", fn());', 'snprintf(ver, sizeof ver, "%u", fn());'),
    (0, "void BmModsJson(", "if (count >= 24) break;", "if (count >= 25) break;"),
    (0, "void BmLoadersJson(", 'l.raw(lc++ ? "," : "");', 'l.raw(++lc ? "," : "");'),
    (0, BM_SIG, "    BmModsJson();\n    BmLoadersJson();", "    BmLoadersJson();\n    BmModsJson();"),
    (1, "void CsParse(", "if (count >= 64 || strlen(val) > 512", "if (count >= 65 || strlen(val) > 512"),
    (1, CS_SIG, "if (got == 65536) truncated = true;", "if (got == 65535) truncated = true;"),
    (2, "void OcCopyRing(", "++efN;", "efN += 2;"),
    (2, "void OcCapture(", "g_events, 32);", "g_events, 31);"),
    (2, "size_t OcBuild(", "tries[nt++] = {true, lines, 20};", "tries[nt++] = {true, lines, 19};"),
    (2, "void OcWrite(", "if (budget && Uploading()) {", "if (budget || Uploading()) {"),
    (2, OC_SIG, "    if (!n) return;\n    OcWrite(n, budget);", "    OcWrite(n, budget);"),
]


def main():
    fails = 0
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


if __name__ == "__main__":
    sys.exit(main())
