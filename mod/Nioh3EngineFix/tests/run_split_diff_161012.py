r"""run_split_diff_161012.py - offline proof for the cx-pc #161012 EngineFix splits (no game):
vpad_core.h Parse, psojournal_ser.cpp SerStream, crashreport.cpp Specs.

    py -I tests/run_split_diff_161012.py [base-rev, default 1170c65a = rewrite/untangle before the splits]

1. Warnings: the three real module TUs (vpad.cpp, psojournal_ser.cpp, crashreport.cpp) compiled with build.bat's exact cl flags,
   base vs split: the warning lines must be equal.
2. Drivers: tests/vpad_parse_diff.cpp, tests/psojournal_serstream_diff.cpp, tests/crashreport_specs_diff.cpp built against the
   base and the split sources (same flags); outputs must be byte-identical.
3. Mutations: one changed constant / branch per split helper on a copy of the split sources; every one must make its driver's
   output DIFFER from base (the drivers catch a real change).
Ends "ALL SPLIT CHECKS OK". MSVC: cl on PATH or the main checkout's tools\msvc\setup_x64.bat.
"""
import hashlib
import io
import pathlib
import re
import shutil
import subprocess
import sys
import tarfile

EF = pathlib.Path(__file__).resolve().parent.parent
REPO = EF.parent.parent
OUT = EF / "build" / "split161012"
REV = sys.argv[1] if len(sys.argv) > 1 else "1170c65a"
setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():
    alt = pathlib.Path(r"tools\msvc\setup_x64.bat")
    setup = alt if alt.exists() else setup
PRE = ('call "%s" >nul && ' % setup) if setup.exists() else ""
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"

MUTATIONS = [  # (file, split helper, old, new)
    ("vpad_core.h", "Tokenize", r"while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') *p++ = 0;",
     r"while (*p == ' ' || *p == '\t' || *p == '\n') *p++ = 0;"),
    ("vpad_core.h", "ParseRealPads", 'c.value = IEq(tok[1], "on") ? 1 : 0;', 'c.value = IEq(tok[1], "on") ? 1 : 2;'),
    ("vpad_core.h", "ParseLog", "r += 3;", "r += 2;"),
    ("vpad_core.h", "ParsePad", "m > 0xFFFF)", "m > 0xFFFE)"),
    ("vpad_core.h", "ParseWait", "c.ms > 60000)", "c.ms > 59999)"),
    ("vpad_core.h", "ParseButtonCmd", "c.op = IEq(v, \"hold\") ? Op::Hold : Op::Release;", "c.op = IEq(v, \"hold\") ? Op::Release : Op::Hold;"),
    ("vpad_core.h", "ParseStick", "if (n == 5 && !ParseMs(tok[4], c.ms))", "if (n == 5 && !ParseMs(tok[3], c.ms))"),
    ("vpad_core.h", "ParseTrigger", 'IEq(tok[1], "LT")) c.side', 'IEq(tok[1], "XT")) c.side'),
    ("vpad_core.h", "ParseKeyCmd", "    c.ms = 100;\n    if (n == 3 && !ParseMs(tok[2], c.ms)) return Bad(\"bad ms\");\n    c.op = Op::Key;",
     "    c.ms = 101;\n    if (n == 3 && !ParseMs(tok[2], c.ms)) return Bad(\"bad ms\");\n    c.op = Op::Key;"),
    ("vpad_core.h", "ParseMenu", 'IEq(tok[3], "false")) c.value = 0;', 'IEq(tok[3], "false")) c.value = 3;'),
    ("psojournal_ser.cpp", "SerSubCopy", "case 10: memcpy(o, in, sizeof(D3D12_RASTERIZER_DESC));", "case 10: memcpy(o, in, sizeof(D3D12_RASTERIZER_DESC) - 4);"),
    ("psojournal_ser.cpp", "SerSubCopy", "case 9: case 13: case 14: case 16: case 18: case 20:", "case 9: case 13: case 14: case 16: case 20:"),
    ("psojournal_ser.cpp", "SerSub", "if (s.ilOff != ~0u) return s.why = 2, false;", "if (s.ilOff != ~0u) return s.why = 3, false;"),
    ("psojournal_ser.cpp", "SerSub", "->Flags = v.Flags;", "->Flags = (D3D12_VIEW_INSTANCING_FLAGS)(v.Flags ^ 1);"),
    ("psojournal_ser.cpp", "SerSub", "->RasterizedStream = so.RasterizedStream;", "->RasterizedStream = so.RasterizedStream + 1;"),
    ("psojournal_ser.cpp", "SerStream", "if (!SerSub(s, type, inner, src + inner, out + inner)) return false;",
     "if (!SerSub(s, type, inner, src + inner, out + inner)) return true;"),
    ("crashreport.cpp", "SpecsOs", "vi.dwBuildNumber >= 22000", "vi.dwBuildNumber > 22000"),
    ("crashreport.cpp", "SpecsOs", 'std::string(sys ? sys : "?")', 'std::string(sys ? sys : "!")'),
    ("crashreport.cpp", "SpecsCpuRam", "ms.ullAvailPhys >> 20", "ms.ullAvailPhys >> 21"),
    ("crashreport.cpp", "SpecsCpuRam", "(unsigned)r[0] >= 0x80000004u", "(unsigned)r[0] >= 0x80000009u"),
    ("crashreport.cpp", "SpecsGpus", "for (UINT i = 0; i < 8 &&", "for (UINT i = 0; i < 7 &&"),
    ("crashreport.cpp", "SpecsGpus", "if (!gpus) o +=", "if (gpus < 0) o +="),
    ("crashreport.cpp", "Specs", "    SpecsCpuRam(o);\n    SpecsGpus(o);", "    SpecsGpus(o);\n    SpecsCpuRam(o);"),
]
DRIVERS = {  # driver -> (source file it proves, extra sources from src)
    "vpad_parse_diff": ("vpad_core.h", []),
    "psojournal_serstream_diff": ("psojournal_ser.cpp", ["psojournal.cpp", "psojournal_ser.cpp", "psojournal_file.cpp", "psojournal_pl.cpp",
                                                         "psojournal_prewarm.cpp", "psoswap.cpp", "vrs_capture.cpp"]),
    "crashreport_specs_diff": ("crashreport.cpp", []),
}
TUS = ["vpad.cpp", "psojournal_ser.cpp", "crashreport.cpp"]


def sh(cmd, cwd):
    r = subprocess.run('cmd /s /c "' + PRE + cmd + '"', cwd=cwd, capture_output=True, text=True, errors="replace")
    return r.returncode, r.stdout + r.stderr


def tree(name, src_root):
    """build/split161012/<name>/mod/... with src copied from src_root (a mod/ dir) - headers resolve like the real build"""
    d = OUT / name
    if d.exists():
        shutil.rmtree(d)
    shutil.copytree(src_root / "Nioh3EngineFix" / "src", d / "mod" / "Nioh3EngineFix" / "src")
    shutil.copytree(src_root / "shared", d / "mod" / "shared")
    return d / "mod" / "Nioh3EngineFix" / "src"


def warnings(src):
    o = src.parent / "wobj"
    o.mkdir(exist_ok=True)
    res = {}
    for tu in TUS:
        rc, out = sh(f'cl {FLAGS} /c /Fo"{o}\\\\" "{src / tu}"', src)
        if rc:
            sys.exit(f"compile failed: {src / tu}\n{out[-3000:]}")
        # file + warning text; line numbers move with the split, so they are masked
        res[tu] = sorted(re.sub(r"\(\d+\)", "(L)", re.sub(r"^.*?\\src\\", "", l)).strip() for l in out.splitlines() if "warning" in l)
    return res


def snippet(src):
    s = (src / "crashreport.cpp").read_text(encoding="utf-8")
    a, b = s.index("std::string Utf8(const wchar_t* w) {"), s.index("DWORD WINAPI SpecsThread(LPVOID)")
    (src / "specs_snippet.inc").write_text(s[a:b], encoding="utf-8")


def driver(name, src, tag):
    snippet(src)
    o = src.parent / ("drv_" + name + "_" + tag)
    o.mkdir(exist_ok=True)
    extra = " ".join(f'"{src / x}"' for x in DRIVERS[name][1])
    rc, out = sh(f'cl {FLAGS} /I"{src}" "{EF / "tests" / (name + ".cpp")}" {extra} /Fo"{o}\\\\" /Fe"{o}\\{name}.exe" '
                 '/link d3d12.lib dxgi.lib d3dcompiler.lib kernel32.lib user32.lib advapi32.lib', src)
    if rc:
        return None, out
    p = subprocess.run([str(o / (name + ".exe"))], capture_output=True, timeout=600)
    if p.returncode:
        return None, "rc %d" % p.returncode
    warn = sorted(l.strip() for l in out.splitlines() if "warning" in l and "specs_snippet" not in l and "\\tests\\" not in l)
    return p.stdout, warn


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    tf = OUT / "base.tar"
    with open(tf, "wb") as f:
        subprocess.run(["git", "archive", REV, "mod/Nioh3EngineFix/src", "mod/shared"], cwd=REPO, check=True, stdout=f)
    bx = OUT / "base_x"
    if bx.exists():
        shutil.rmtree(bx)
    with tarfile.open(tf) as t:
        t.extractall(bx, filter="data")
    base = tree("base", bx / "mod")
    new = tree("new", REPO / "mod")
    fails = 0
    wb, wn = warnings(base), warnings(new)
    for tu in TUS:
        same = wb[tu] == wn[tu]
        fails += not same
        print(f"warnings {tu}: base {len(wb[tu])} split {len(wn[tu])} {'EQUAL' if same else 'DIFFER'}")
        if not same:
            print("  base :", wb[tu][:5], "\n  split:", wn[tu][:5])
    ref = {}
    for name in DRIVERS:
        ob, w1 = driver(name, base, "base")
        on, w2 = driver(name, new, "new")
        if ob is None or on is None:
            print(f"{name}: BUILD/RUN FAILED\n{(w1 if ob is None else w2)[-3000:]}")
            fails += 1
            continue
        ref[name] = ob
        same = ob == on
        fails += not same
        print(f"{name}: {len(ob.splitlines())} lines sha {hashlib.sha256(ob).hexdigest()[:12]} vs {hashlib.sha256(on).hexdigest()[:12]} "
              f"{'IDENTICAL' if same else 'DIFFER'}; driver warnings base {len(w1)} split {len(w2)}")
        fails += w1 != w2
    for i, (fn, helper, old, newtxt) in enumerate(MUTATIONS):
        name = next(k for k, v in DRIVERS.items() if v[0] == fn)
        src = (new / fn).read_text(encoding="utf-8")
        if src.count(old) != 1:
            print(f"mutation {i} {helper}: pattern found {src.count(old)}x (must be 1)")
            fails += 1
            continue
        mut = tree("mut", REPO / "mod")
        (mut / fn).write_text(src.replace(old, newtxt), encoding="utf-8", newline="")
        om, _ = driver(name, mut, "mut")
        caught = om is not None and om != ref.get(name)
        fails += not caught
        print(f"mutation {i} {fn} {helper}: {'CAUGHT' if caught else 'BUILD FAILED' if om is None else 'NOT CAUGHT'}")
    print("ALL SPLIT CHECKS OK" if fails == 0 else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
