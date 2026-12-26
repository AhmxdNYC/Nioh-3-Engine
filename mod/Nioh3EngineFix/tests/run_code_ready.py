r"""run_code_ready.py - Engine Fix looks its addresses up only once the game's code is unpacked (bootwait.cpp). Not a game test.

    py -I tests/run_code_ready.py [FOLDER]     FOLDER: another mod/Nioh3EngineFix (an older commit), to test its wait instead

1. tests/code_ready_test.cpp: the real wait on a made-up image that is unpacked piece by piece.
2. The check spots on the game dumps (skipped without them): each is there exactly once, the first lies below and the last above
   every place Engine Fix looks up, one between, and no byte pattern of any mod lies on one or close to it (a mod could change those bytes).
"""
import json
import mmap
import pathlib
import re
import struct
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, msvc_prefix  # noqa: E402
sys.path.insert(0, str(ROOT.parent / "shared" / "tests"))
import _code_ready as cr  # noqa: E402

folder = pathlib.Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT
mod = folder.parent
sites = json.loads((folder / "patches.json").read_text(encoding="utf-8"))


def spots():
    text = cr.joined(folder / "src" / "bootwait.cpp")
    m = re.search(r"kSpots\[\] = \{(.*?)\};", text, re.S)
    if not m:  # up to 2.0.28: four of the places Engine Fix patches
        ids = re.findall(r'!strcmp\(id, "(\w+)"\)', (folder / "src" / "patcher.cpp").read_text(encoding="utf-8"))
        return [next(s["pattern"] for s in sites["sites"] if s["id"] == i) for i in ("W1", "P1", "L1", "P3g") if i in ids]
    shared = re.findall(r"\"(%s+)\"" % cr.HEX, cr.joined(mod / "shared" / "code_ready.h"))
    return [shared[int(i)] if i else p for i, p in re.findall(r"codeready::kSpots\[(\d)\]|\"(%s+)\"" % cr.HEX, re.sub(r"//[^\n]*", "", m[1]))]


def run_wait(spot):
    od = ROOT / "build" / "codeready"
    od.mkdir(parents=True, exist_ok=True)
    (od / "spots.h").write_text("#define SPOTS " + ", ".join('"%s"' % s for s in spot), encoding="utf-8")
    exe = od / "code_ready_test.exe"
    cmd = msvc_prefix() + ('cl /nologo /O2 /MT /EHsc /std:c++17 /W3 /permissive- /DUNICODE /D_UNICODE /FI"{o}\\spots.h" /I"{s}" "{t}" '
                           '/Fo"{o}\\\\" /Fe"{e}" /link kernel32.lib').format(o=od, s=folder / "src", t=ROOT / "tests" / "code_ready_test.cpp", e=exe)
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode:
        sys.exit("code_ready_test.cpp did not build\n%s" % r.stdout[-4000:])
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=300, cwd=od)
    print(r.stdout.strip())
    cr.check(r.returncode == 0, "code_ready_test (exit %d)" % r.returncode)


def all_patterns(node):
    if isinstance(node, dict):
        for k, v in node.items():
            if isinstance(v, str) and k.lower().endswith("pattern"):
                yield v
            else:
                yield from all_patterns(v)
    elif isinstance(node, list):
        for v in node:
            yield from all_patterns(v)


def run_dumps(spot):
    if not all(pathlib.Path(p).exists() for p in cr.DUMPS.values()):
        print("check spots on the game dumps: SKIP (dumps not found)")
        return
    code = [f for f in cr.MOD.rglob("*") if f.suffix in (".h", ".hpp", ".c", ".cpp", ".inc", ".json") and f.name not in ("code_ready.h", "bootwait.cpp")
            and not {"tests", "build", "third_party"} & set(f.relative_to(cr.MOD).parts)]
    every = cr.patterns(code, 7)
    own = {p.upper() for p in all_patterns(sites)} | {p.upper() for p in all_patterns(json.loads((folder / "rvas.json").read_text(encoding="utf-8")))}
    cr.check(len(every) > 1000 and len(own) > 400, "patterns read: %d of all mods, %d of Engine Fix" % (len(every), len(own)))
    for build, path in cr.DUMPS.items():
        with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as img:
            e = struct.unpack_from("<I", img, 0x3C)[0]
            size, start = struct.unpack_from("<II", img, e + 24 + struct.unpack_from("<H", img, e + 20)[0] + 8)  # .text; dump offset = rva
            find = lambda p: [m.start() for m in cr.rx(p).finditer(img, start, start + size)]
            hits = [find(s) for s in spot]
            if not cr.check(all(len(h) == 1 for h in hits), "%s: matches per spot %s (want 1 each)" % (build, [len(h) for h in hits])):
                continue
            at = [h[0] for h in hits]
            places = [h[0] for h in map(find, own) if len(h) == 1]
            cr.check(len(places) > 400, "%s: only %d places found" % (build, len(places)))
            lo, hi = min(places), max(places)
            cr.check(min(at) < lo and hi < max(at), "%s: needed %X..%X, spots %X..%X" % (build, lo, hi, min(at), max(at)))
            cr.check(any(lo < a < hi for a in at), "%s: no spot between the ends" % build)
            for s, a in zip(spot, at):
                near = bytes(img[a - cr.NEAR:a + len(s.split()) + cr.NEAR])
                for p, f in every.items():
                    cr.check(not cr.rx(p).search(near), "%s: %s has a pattern at the spot %X: %s" % (build, f, a, p[:60]))
            print("%s: spots %s, needed places %X..%X" % (build, " ".join("%X" % a for a in at), lo, hi))


found = spots()
run_wait(found)
run_dumps(found)
print("CODE READY Engine Fix: %s" % ("%d FAILED" % cr.bad if cr.bad else "ALL OK"))
sys.exit(1 if cr.bad else 0)
