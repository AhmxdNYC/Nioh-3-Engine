r"""run_split_diff_161012.py - three pieces of our own code still answer exactly as before (cx-pc #161012), no game:
vpad_core.h Parse (test pad commands), psojournal_ser.cpp SerStream (shader journal records), crashreport.cpp Specs (the PC lines of a
crash report).

    py -I tests/run_split_diff_161012.py            must end ALL PASSED
    py -I tests/run_split_diff_161012.py --print    prints the numbers for KNOWN, after a wanted change of the answers

1. Answers: tests/vpad_parse_diff.cpp, tests/psojournal_serstream_diff.cpp and tests/crashreport_specs_diff.cpp run fixed and seeded random
   input through the code; line count and hash of their output must be those in KNOWN. KNOWN is the output of the code before its split
   (rev 1170c65a), which was compared line by line then; that rev is in no branch of ours, so its hashes stand here.
2. Mutations: one changed constant / branch per helper on a copy; each one must change the driver's output (the drivers catch a real change).
"""
import hashlib
import pathlib
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, msvc_prefix  # noqa: E402

MOD = ROOT.parent
OUT = ROOT / "build" / "split161012"
FLAGS = "/nologo /O2 /MT /GS /Gy /Gw /EHsc /std:c++17 /W4 /permissive- /DNDEBUG /DUNICODE /D_UNICODE"
KNOWN = {  # driver -> (lines, first 16 digits of the SHA-256 of the output)
    "vpad_parse_diff": (503299, "406ca2f697f3bcdb"),
    "psojournal_serstream_diff": (20001, "dffe2b60c84af511"),
    "crashreport_specs_diff": (67978, "8c151e5e3ef2e20b"),
}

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
WHERE = {"vpad_core.h": "tools/testkit", "psojournal_ser.cpp": "perf", "crashreport.cpp": "tools/reports/src"}  # under mod/
DRIVERS = {  # driver -> (source file it proves, sources to compile with it)
    "vpad_parse_diff": ("vpad_core.h", []),
    "psojournal_serstream_diff": ("psojournal_ser.cpp", sorted(p.name for p in (MOD / "perf").glob("psojournal*.cpp"))),
    "crashreport_specs_diff": ("crashreport.cpp", []),
}
TREE = OUT / "tree" / "mod"  # a copy of the sources, so a mutation never touches the real ones


def make_tree():
    shutil.rmtree(TREE, ignore_errors=True)
    for d in ("perf", "shared", "common", "n3engine/src", "Nioh3EngineFix/src", "tools/testkit", "tools/reports/src"):
        shutil.copytree(MOD / d, TREE / d, ignore=shutil.ignore_patterns("build", "tests", "*.obj"))
    (TREE / "Nioh3EngineFix" / "tests").mkdir()
    for name in DRIVERS:
        shutil.copy(ROOT / "tests" / (name + ".cpp"), TREE / "Nioh3EngineFix" / "tests")


def snippet():
    """crashreport.cpp's Specs and its helpers, for the driver to include"""
    d = TREE / WHERE["crashreport.cpp"]
    s = (d / "crashreport.cpp").read_text(encoding="utf-8")
    a, b = s.index("std::string Utf8(const wchar_t* w) {"), s.index("DWORD WINAPI SpecsThread(LPVOID)")
    (d / "specs_snippet.inc").write_text(s[a:b], encoding="utf-8")


def run(name):
    """(output, "") or (None, why)"""
    if name == "crashreport_specs_diff":
        snippet()
    o = OUT / ("drv_" + name)
    o.mkdir(parents=True, exist_ok=True)
    where = TREE / WHERE[DRIVERS[name][0]]
    extra = " ".join(f'"{where / x}"' for x in DRIVERS[name][1])
    cmd = (f'cl {FLAGS} /I"{where}" "{TREE / "Nioh3EngineFix" / "tests" / (name + ".cpp")}" {extra} /Fo"{o}\\\\" /Fe"{o}\\{name}.exe" '
           '/link d3d12.lib dxgi.lib d3dcompiler.lib kernel32.lib user32.lib advapi32.lib')
    r = subprocess.run('cmd /s /c "' + msvc_prefix() + cmd + '"', capture_output=True, text=True, errors="replace")
    if r.returncode:
        return None, (r.stdout + r.stderr)[-3000:]
    p = subprocess.run([str(o / (name + ".exe"))], capture_output=True, timeout=600)
    return (None, "exit %d" % p.returncode) if p.returncode else (p.stdout, "")


def digest(out):
    return len(out.splitlines()), hashlib.sha256(out).hexdigest()[:16]


def main():
    make_tree()
    fails, ref = 0, {}
    for name, known in KNOWN.items():
        out, why = run(name)
        if out is None:
            print(f"{name}: BUILD/RUN FAILED\n{why}")
            fails += 1
            continue
        ref[name] = out
        if "--print" in sys.argv:
            print(f'    "{name}": {digest(out)},')
            continue
        same = digest(out) == known
        fails += not same
        print(f"{name}: {digest(out)} {'as before' if same else 'DIFFERS from %s: the answers of %s changed' % (known, DRIVERS[name][0])}")
    if "--print" in sys.argv:
        return 1 if fails else 0
    for i, (fn, helper, old, newtxt) in enumerate(MUTATIONS):
        name = next(k for k, v in DRIVERS.items() if v[0] == fn)
        path = TREE / WHERE[fn] / fn
        src = path.read_text(encoding="utf-8")
        if src.count(old) != 1:
            print(f"mutation {i} {helper}: pattern found {src.count(old)}x (must be 1)")
            fails += 1
            continue
        path.write_text(src.replace(old, newtxt), encoding="utf-8", newline="")
        out, why = run(name)
        path.write_text(src, encoding="utf-8", newline="")
        caught = out is not None and name in ref and out != ref[name]
        fails += not caught
        print(f"mutation {i} {fn} {helper}: {'CAUGHT' if caught else 'BUILD FAILED ' + why if out is None else 'NOT CAUGHT'}")
    print("ALL PASSED" if fails == 0 else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
