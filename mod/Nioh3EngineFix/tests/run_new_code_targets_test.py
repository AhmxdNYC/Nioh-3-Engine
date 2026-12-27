r"""run_new_code_targets_test.py - code we write over the game's names only addresses the game's own code names there, on every game version.
Not a game test.

    py -I tests/run_new_code_targets_test.py [dump ...]        (default: every dump _gamedump.py finds)

S1 kept the distance of 3.00.02 in its new code: on 3.00.01 and 3.01.01 it set a wrong byte of the game's data and never the right one. Here
ef_patch.cpp's own BuildRepl makes the new code of every "bytes" site of patches.json out of each dump, and capstone says what it names.
"""
import json
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps  # noqa: E402
from _harness import ROOT, msvc_prefix  # noqa: E402

try:
    import capstone
except ImportError:
    print("SKIP: capstone missing")
    sys.exit(0)
cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
cs.detail = True
od = ROOT / "build" / "newcode"
od.mkdir(parents=True, exist_ok=True)
src = (ROOT / "src" / "ef_patch.cpp").read_text(encoding="utf-8").replace("\r\n", "\n")
i = src.index("bool BuildRepl(Item& it) {")
cpp, exe = od / "new_code_targets_test.cpp", od / "new_code_targets_test.exe"
cpp.write_text((ROOT / "tests" / "new_code_targets_test.cpp").read_text(encoding="utf-8").replace("// BUILDREPL", src[i:src.index("\n}", i) + 3]), encoding="utf-8")
r = subprocess.run('cmd /s /c "' + msvc_prefix() + f'cl /nologo /O2 /MT /EHsc /std:c++17 /D_CRT_SECURE_NO_WARNINGS /I"{ROOT / "src"}" "{cpp}" /Fo"{od}\\\\" /Fe"{exe}""', capture_output=True, text=True)
if r.returncode:
    sys.exit("compile failed\n" + r.stdout[-6000:] + r.stderr[-2000:])


def named(code, at):
    """addresses outside the code itself that it reads, writes or calls through (rip-relative)"""
    return {x.address + x.size + op.mem.disp for x in cs.disasm(code, at) for op in x.operands
            if op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP}


sites = [s for s in json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))["sites"] if s["kind"] == "bytes"]
bad = naming = 0
for img in dumps(sys.argv[1:]):
    at = {}
    for s in sites:
        hits = img.find(s["pattern"])
        if len(hits) == 1:
            at[s["id"]] = hits[0] + s.get("offset", 0)
    r = subprocess.run([str(exe), str(img.path)] + ["%s=%X" % kv for kv in at.items()], capture_output=True, text=True)
    made = dict(x.split() for x in r.stdout.splitlines())
    if set(made) != set(at):
        bad += 1
        print("FAIL %s: %d of %d sites made" % (img.version, len(made), len(at)))
    for s in sites:
        a = at.get(s["id"])
        if a is None or s["id"] not in made:
            continue
        if made[s["id"]] == "refused":
            bad += 1
            print("FAIL %s: %s refused" % (img.version, s["id"]))
            continue
        new, old = named(bytes.fromhex(made[s["id"]]), a), named(img[a:a + s["len"]], a)
        naming += bool(new)
        if not new <= old:
            bad += 1
            print("FAIL %s: %s at %X names %s, the game's code there names %s" % (img.version, s["id"], a, ["%X" % x for x in new], ["%X" % x for x in old]))
    print("%s: new code of %d sites" % (img.version, len(at)))
if naming == 0:
    print("no new code names an address: nothing was checked")
print("run_new_code_targets_test: %s" % ("%d FAILED" % bad if bad else "ALL PASSED (%d times new code names game data)" % naming))
sys.exit(1 if bad else 0)
