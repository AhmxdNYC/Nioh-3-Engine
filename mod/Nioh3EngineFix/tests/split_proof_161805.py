r"""split_proof_161805.py - offline proof for the performance-pc2 #161805 splits (no game):
psojournal Start (77) -> PjPlGate/PjFolderAndClock/PjStartThreads, replayprof HookD3D (89) -> RpfDummyLists/
RpfDummyResource/RpfReleaseDummies/RpfHookEngine, savelib LiveImport (89) -> LiCandidates/LiPickNewest/LiBackup/
LiFreeSlot/LiCheckStage/LiPrepared/LiPublish.

    py -I tests/split_proof_161805.py [base-rev, default 3e920f232 = rewrite/untangle before the splits]

Each helper body is put back in place of its call and the C token stream (comments/whitespace ignored) must be
IDENTICAL to the base function; every helper gets a tamper that must DIFFER; the three TUs compiled with build.bat's
cl flags must give equal warnings for base and split sources. Ends "ALL SPLIT PROOFS OK".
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
REV = sys.argv[1] if len(sys.argv) > 1 else "3e920f232"
REPO = EF.parents[1]
OUT = EF / "build" / "split161805"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["psojournal.cpp", "replayprof.cpp", "savelib.cpp"]
_setup = Path(os.environ.get("N3_MSVC_SETUP") or REPO / "tools" / "msvc" / "setup_x64.bat")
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
    """REV's mod/Nioh3EngineFix/src + mod/shared under build/split161805/base (headers resolve like the real build)"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared"], cwd=REPO, check=True,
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


def rebuild(s, sig, calls):
    """the original function from the split source: each call -> its helper's body minus the prelude lines that repeat
    the caller's locals (each must be there exactly once), wrapped in { } where the original was a block"""
    f = fn(s, sig)
    for call, hsig, prelude, wrap in calls:
        b = body(s, hsig)
        for p in prelude:
            assert b.count(p) == 1, (hsig, p)
            b = b.replace(p, "", 1)
        f = f.replace(call, "{" + b + "}" if wrap else b)  # a changed call (tamper) is left in place and so DIFFERs
    return f


CASES = [  # (file, original signature, calls (call, helper sig, prelude, wrap), tampers (old, new) on the split source)
    ("psojournal.cpp", "void Start(const StartInfo& info) {", [
        ("PjPlGate(info, ini, pl, plWhy);", "static void PjPlGate(", [], False),
        ("PjFolderAndClock(info, ini);", "static void PjFolderAndClock(", [], False),
        ("PjStartThreads(mode, pjh, mb);", "static void PjStartThreads(", [], False),
    ], [
        ("if (plWhy) pl = 2;", "if (plWhy) pl = 0;"),
        ("n100 < 36000000000ll", "n100 < 3600000000ll"),
        ('Nioh3EngineFix_pj"', 'Nioh3EngineFix_pl"'),
        ("g_loadedEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);", "g_loadedEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);"),
        ('pjh == 1 ? "hand-over ON"', 'pjh == 2 ? "hand-over ON"'),
    ]),
    ("replayprof.cpp", "void HookD3D() {", [
        ("RpfDummyLists(dev, al, li, ty);", "static void RpfDummyLists(", [], False),
        ("RpfDummyResource(dev, res);", "static void RpfDummyResource(", [], True),
        ("RpfReleaseDummies(al, li, q, f, res, dev);", "static void RpfReleaseDummies(", [], False),
        ("RpfHookEngine(g, o);", "static void RpfHookEngine(", [], False),
    ], [
        ("li[t]->Close();", "li[t]->Release();"),
        ("rd.Width = 65536;", "rd.Width = 65535;"),
        ("    dev->Release();\n}", "}"),
        ('"eng.dev2"', '"eng.dev"'),
        ("synOff[i] - 0x10", "synOff[i] - 0x8"),
    ]),
    ("savelib.cpp", "bool LiveImport(const std::wstring& sandbox,", [
        ("LiCandidates(source, cands);", "static void LiCandidates(", [], False),
        ("LiPickNewest(source, cands, account, pick);", "static void LiPickNewest(", [], False),
        ("LiBackup(root, txDir, before);", "static void LiBackup(", [], False),
        ("LiFreeSlot(accountDir, target);", "static void LiFreeSlot(", [], False),
        ("LiCheckStage(expected, blob);", "static void LiCheckStage(", [], False),
        ("LiPrepared(receipt, record, root, txDir, stage, target, meta, before, expected);", "static void LiPrepared(", [], False),
        ("LiPublish(receipt, g, stage, target, txDir, record);", "static void LiPublish(", [], False),
    ], [
        ("if (IsProfileDir(p, kGameMaxFirstDigit))", "if (IsProfileDir(p, kGameMaxFirstDigit + 1))"),
        ("pk.savedAt > pick.savedAt", "pk.savedAt >= pick.savedAt"),
        ("!= before) Fail(\"Root changed during mandatory backup\")", "== before) Fail(\"Root changed during mandatory backup\")"),
        ("if (!Exists(accountDir + n)) target", "if (Exists(accountDir + n)) target"),
        ("if (kv.second.sha != want)", "if (kv.second.sha == want)"),
        ("if (Inventory(stage) != expected)", "if (Inventory(root) != expected)"),
        ("Fail(\"Import publication failed (\"", "Fail(\"Import publication failed: (\""), ("receipt.S(\"state\", \"imported\")", "receipt.S(\"state\", \"loaded\")"),
    ]),
]


def main():
    fails = 0
    for f, sig, calls, tampers in CASES:
        rel = "mod/Nioh3EngineFix/src/" + f
        base = tokens(fn(base_text(REV, rel).replace("\r\n", "\n"), sig))
        new_src = (EF / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        got = tokens(rebuild(new_src, sig, calls))
        if got == base:
            print(f"{f} {sig.split('(')[0]}: IDENTICAL ({len(base)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
            print(f"{f} {sig.split('(')[0]}: DIFFER at token {i}\n  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
        for old, new in tampers:
            assert new_src.count(old) == 1, (f, old)
            caught = tokens(rebuild(new_src.replace(old, new), sig, calls)) != base
            print(f"  tamper {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
            fails += not caught
    wb, wn = warnings(base_tree(), "base"), warnings(EF / "src", "new")
    for tu in TUS:
        same = wb[tu] == wn[tu]
        print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu], "\n  split:", wn[tu])
        fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


# #163154 recut: split 5bfe1358c (psojournal Start/replayprof HookD3D/savelib LiveImport) changed /O2 code (split_codegen gate 10e4f20ca, 5bfe1358c^..5bfe1358c CHANGED:
# Li*/Pj*/Rpf* helpers called out of line, lambda COMDATs moved), so the split is undone on the tip. With LiBackup gone this proof is the recut check: the tip == the tip with
# the split undone.
RECUT_SPLITS = ["5bfe1358c"]
RECUT_PATHS = ["mod/Nioh3EngineFix/src/psojournal.cpp", "mod/Nioh3EngineFix/src/replayprof.cpp", "mod/Nioh3EngineFix/src/savelib.cpp"]


def recut():
    if "void LiBackup(" in (EF / "src" / "savelib.cpp").read_text(encoding="utf-8"):
        return None
    from split_recut import recut_gate, recut_rev  # noqa: E402
    rev = recut_rev(Path(__file__).name, RECUT_PATHS, REPO)
    print(f"#161805 split undone (recut #163154): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate("Nioh3EngineFix", RECUT_SPLITS, RECUT_PATHS, rev, REPO, rebuild=recut_rebuild)


def recut_rebuild(path, text):
    """the split source with the split undone (later edits kept): each CASES function rebuilt, its helpers removed"""
    for f, sig, calls, _ in CASES:
        if path.endswith("/" + f) and sig in text and all(c[1] in text for c in calls):  # no helpers: already unsplit
            text = text.replace(fn(text, sig), rebuild(text, sig, calls), 1)
            for _, hsig, _, _ in calls:
                h = fn(text, hsig)
                a = text.index(h)
                e = a + len(h)
                up = text.rfind("\n", 0, max(0, a - 1)) + 1  # start of the line above the helper
                if text[up:a].lstrip().startswith("template"):
                    a = up  # its template<...> line goes with it
                text = text[:a] + text[e:]
    return text


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    _rc = recut()
    if _rc is not None:
        sys.exit(_rc)
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3EngineFix/src"], cwd=_os.path.join(_t, "..", "..", ".."))
