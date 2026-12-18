r"""split_proof_161560.py - offline proof for the cx-pc #161560 EngineFix splits (no game):
dllmain.cpp LoadConfig, menu/actions.h Change, menu.cpp Configure.

    py -I tests/split_proof_161560.py [base-rev, default a7fb025f = rewrite/untangle before the splits]

Each check puts the helper bodies back in place of their calls, undoing only the glue:
  LoadConfig: every helper re-declares the I (and A) ini lambdas; they are dropped and A goes back after wineHost.
  Change: row helpers turn `return;` into `return true;` and end in `return false;`; ChangePerfItem ends its chain in
          `} else return false; return true;` and ChangeOverlayItem holds the `o` reference and the switch.
  Configure: plain moves (f and the b buffer are parameters).
The C token stream (comments and whitespace ignored) must equal the base revision's original function: IDENTICAL.
Every helper then gets one tamper and the same rebuild must DIFFER. Last, dllmain.cpp and menu.cpp (which includes
menu/actions.h) are compiled with build.bat's cl flags from base and split sources: warnings must be equal.
Ends "ALL SPLIT PROOFS OK".
"""
# shared proof helpers (same as tests/split_proof_161503.py on rw/ef-split4-161503)
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Nioh3Training" / "tests"))
from split_proof_lib import base_text, tokens, run_dir  # noqa: E402

EF = Path(__file__).resolve().parents[1]
REV = next((a for a in sys.argv[1:] if not a.startswith("--")), "a7fb025f")
REPO = EF.parents[1]
OUT = run_dir(EF / "build", "split161560")  # own dir per run: parallel runs never share base/obj
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
TUS = ["dllmain.cpp", "menu.cpp"]
_setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not _setup.exists():
    _setup = Path(r"tools\msvc\setup_x64.bat")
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
    """REV's mod/ tree under this run's build/split161560-* dir (headers resolve like the real build)"""
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tar = subprocess.run(["git", "archive", REV, "mod"], cwd=REPO, check=True,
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



ILAM = "    auto I = [&](const wchar_t* sec, const wchar_t* key, int def) { return (int)patchdef::SecIniInt(sec, key, def, f); };\n"
LC_HELPERS = ["MigrateLoadDefaults", "MigrateShadingHoldDefaults", "ApplyKidstsCap", "LoadVrrKeys", "LoadTimerKeys",
              "LoadInputGpuKeys", "LoadDsKeys", "LoadProfilerKeys"]


def rb_loadconfig(s):
    main = fn(s, "Config LoadConfig() {")
    alam = None
    for nm in LC_HELPERS:
        b = body(s, f"static void {nm}(")
        assert b.startswith("\n" + ILAM), nm
        b = b[len(ILAM) + 1:]
        if b.startswith("    auto A = [&]"):
            k = b.index("    };\n") + len("    };\n")
            assert alam in (None, b[:k]), nm
            alam, b = b[:k], b[k:]
        main, n = re.subn(r"    %s\([^)]*\);\n" % nm, lambda m: b, main)
        assert n == 1, nm
    w = "    const bool wineHost = IsWineHost();\n"
    return main.replace(w, w + alam)


def rb_change(s):
    main = fn(s, "void Change(int id, int dir) {")
    for nm in ["ChangeSaveRow", "ChangePageRow", "ChangeToolRow"]:
        b = body(s, f"static bool {nm}(int id, int dir) {{")
        assert b.endswith("    return false;\n"), nm
        b = b[1:-len("    return false;\n")].replace("return true;", "return;")
        line = f"    if ({nm}(id, dir)) return;\n"
        assert main.count(line) == 1, nm
        main = main.replace(line, b)
    chain = body(s, "static bool ChangePerfItem(int id, int dir) {")
    tail = "    } else return false;\n    return true;\n"
    assert chain.endswith(tail)
    chain = chain[1:-len(tail)] + "    } else\n"
    ov = body(s, "static bool ChangeOverlayItem(int id, int dir) {")
    for nm in ["OvMaxLatency", "OvR1Timeout", "OvOffset", "OvScale", "OvWorkerCap"]:  # #162031 nested split: case blocks back in place
        if f"static void {nm}(" in s:
            b = body(s, f"static void {nm}(")
            ov, n = re.subn(r"%s\([^)]*\); break;" % nm, lambda m: "{" + b + " break; }", ov)
            assert n == 1, nm
    OV = "\n    osd::OverlaySettings& o = osd::Overlay();\n"
    assert ov.startswith(OV) and ov.endswith("    return true;\n")
    sw = ov[len(OV):-len("    return true;\n")].replace("return false;", "return;")
    line = "    if (!ChangePerfItem(id, dir) && !ChangeOverlayItem(id, dir)) return;\n"
    assert main.count(line) == 1
    return main.replace(line, OV[1:] + chain + sw)


def rb_configure(s):
    main = fn(s, "void Configure(const Host& h) {")
    for nm in ["ConfigureBootState", "ConfigureMenuKeys", "ConfigureGesture", "ConfigureDisplays", "ConfigureScalePause",
               "ConfigureSignals"]:
        b = body(s, f"static void {nm}(")[1:]
        main, n = re.subn(r"    %s\([^)]*\);\n" % nm, lambda m: b, main)
        assert n == 1, nm
    return main


CASES = [  # (file, original signature, rebuild, tampers on the split source)
    ("dllmain.cpp", "Config LoadConfig() {", rb_loadconfig, [
        ('if (I(L"Patches", L"RC", 2) == 0)', 'if (I(L"Patches", L"RC", 2) == 1)'),                    # MigrateLoadDefaults
        ('L"VrsWideExclude", L"6", f);', 'L"VrsWideExclude", L"5", f);'),                              # MigrateShadingHoldDefaults
        ("std::clamp(n, 6, 31) < logical ? std::clamp(n, 6, 31)", "std::clamp(n, 6, 30) < logical ? std::clamp(n, 6, 31)"),  # Kidsts
        ("std::clamp(c.t120Floor, 61, 119)", "std::clamp(c.t120Floor, 61, 118)"),                     # LoadVrrKeys
        ("c.e1N != 8) c.e1N = 2;", "c.e1N != 8) c.e1N = 4;"),                                         # LoadTimerKeys
        ('A(L"Patches", L"GF", c.gf, 1, 0,', 'A(L"Patches", L"GF", c.gf, 0, 1,'),                     # LoadInputGpuKeys
        ('c.bpoTableBits), 10, 18)', 'c.bpoTableBits), 10, 17)'),                                     # LoadDsKeys
        ("        c.rwb = 0;\n", "        c.rwb = 1;\n"),                                               # LoadProfilerKeys
    ]),
    ("menu/actions.h", "void Change(int id, int dir) {", rb_change, [
        ("now-g_saveConfirmAt<5000){g_saveName=name;", "now-g_saveConfirmAt<4000){g_saveName=name;"),  # ChangeSaveRow
        ("if (id == kCloseTopRow) { if (dir == 0) Close", "if (id == kCloseTopRow) { if (dir != 0) Close"),  # ChangePageRow
        ("if (id == kKiWindowRow) { ChangeKiWindow(); return true; }", "if (id == kKiWindowRow) { ChangeKiWindow(); return false; }"),  # Tool
        ("g_vrsVals.wide = 6; }", "g_vrsVals.wide = 7; }"),                                            # ChangePerfItem
        ("    } else return false;\n    return true;\n", "    } else return true;\n    return true;\n"),  # ChangePerfItem glue
        ("case kPerfNote: return false;", "case kPerfNote: return true;"),                              # ChangeOverlayItem
        ("std::min(v + 1, 31) : 6;", "std::min(v + 1, 31) : 7;"),                                      # ChangeOverlayItem
    ]),
    ("menu.cpp", "void Configure(const Host& h) {", rb_configure, [
        ('L"VrsLayouts", 7, g_ini.c_str()', 'L"VrsLayouts", 6, g_ini.c_str()'),                        # ConfigureBootState
        ("g_cfg.dik = 0x44;", "g_cfg.dik = 0x45;"),                                                    # ConfigureMenuKeys
        ("g_cfg.holdMs < 500) g_cfg.holdMs = 500;", "g_cfg.holdMs < 500) g_cfg.holdMs = 501;"),        # ConfigureGesture
        ("inputhist::kMinRows, inputhist::kMaxRows", "inputhist::kMinRows + 1, inputhist::kMaxRows"),   # ConfigureDisplays
        ('!_wcsicmp(b, L"Fast") ? 2 : 1;', '!_wcsicmp(b, L"Fast") ? 1 : 2;'),                          # ConfigureScalePause
        ("g_cfg.pauseMask = m ? m : 0x18;", "g_cfg.pauseMask = m ? m : 0x10;"),                        # ConfigureSignals
    ]),
]


def main():
    fails = 0
    for f, sig, rb, tampers in CASES:
        rel = "mod/Nioh3EngineFix/src/" + f
        base = tokens(fn(base_text(REV, rel).replace("\r\n", "\n"), sig))
        new_src = (EF / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n")
        got = tokens(rb(new_src))
        if got == base:
            print(f"{f} {sig[:-2]}: IDENTICAL ({len(base)} tokens) vs {REV}")
        else:
            i = next((k for k, (x, y) in enumerate(zip(base, got)) if x != y), min(len(base), len(got)))
            print(f"{f} {sig[:-2]}: DIFFER at token {i} (base {len(base)}, rebuilt {len(got)})\n"
                  f"  base: {' '.join(base[max(0, i - 8):i + 8])}\n  new : {' '.join(got[max(0, i - 8):i + 8])}")
            fails += 1
        for old, new in tampers:
            assert new_src.count(old) == 1, (f, old)
            try:
                caught = tokens(rb(new_src.replace(old, new))) != base
            except AssertionError:
                caught = True  # the glue check itself refused the tampered source
            print(f"  tamper {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
            fails += not caught
    if "--no-build" not in sys.argv:
        wb, wn = warnings(base_tree(), "base"), warnings(EF / "src", "new")
        for tu in TUS:
            same = wb[tu] == wn[tu]
            print(f"warnings {tu}: base {len(wb[tu])}, split {len(wn[tu])}: {'EQUAL' if same else 'DIFFER'}")
            if not same:
                print("  base :", wb[tu], "\n  split:", wn[tu])
            fails += not same
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


# #163151 recut: split 1032f5ced ea6719a62 changed /O2 code; once recut this proof is the recut check.
RECUT_SPLITS = ['1032f5ced', 'ea6719a62']
RECUT_PATHS = ['mod/Nioh3EngineFix/src/dllmain.cpp', 'mod/Nioh3EngineFix/src/menu.cpp', 'mod/Nioh3EngineFix/src/menu/actions.h']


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
