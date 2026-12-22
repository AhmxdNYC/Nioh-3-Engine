r"""_code_ready.py - run(mod folder, source): the checks behind mod/framepacing/tests and mod/diagnostics/tests run_code_ready.py.

1. The mod's tests/code_ready_test.cpp runs the real WaitDecrypted() of the source on a made-up image that is unpacked piece by piece.
2. The check spots on the game dumps (skipped without them): each is there exactly once, the first lies below and the last above
   every place the mod looks up, the middle one above Group Think's code, and no byte pattern of any mod lies on one or close to it
   (a mod could change those bytes)."""
import json
import mmap
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent.parent
DUMPS = {"3.00.02": r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe", "3.00.01": r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"}
HEX = r"(?:[0-9A-Fa-f]{2}|\?\?)(?: (?:[0-9A-Fa-f]{2}|\?\?))"
NEAR = 64
bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def run_wait(mod, source):
    m = re.search(r"^\S+ WaitDecrypted\(\) \{\n.*?^\}\n", pathlib.Path(source).read_text(encoding="utf-8"), re.S | re.M)
    if not m:
        sys.exit("FAIL: no WaitDecrypted() in %s" % source)
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        (pathlib.Path(tmp) / "wait_decrypted.inc").write_text(m[0], encoding="utf-8")
        exe = pathlib.Path(tmp) / "code_ready_test.exe"
        r = subprocess.run([sys.executable, "-m", "ziglang", "c++", "-std=c++17", "-O2", "-fms-extensions", "-Xclang", "-fasync-exceptions",
                            "-Wno-unused-function", "-I", tmp, str(mod / "tests/code_ready_test.cpp"), "-o", str(exe), "-luser32", "-lversion"],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit("code_ready_test.cpp did not build\n%s" % r.stderr[-4000:])
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120, cwd=tmp)
        print(r.stdout.strip())
        check(r.returncode == 0, "code_ready_test (exit %d)" % r.returncode)


def joined(path):
    return re.sub(r"\"\s*\"", "", path.read_text(encoding="utf-8", errors="replace"))


def rx(pattern):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pattern.split()), re.S)


def patterns(files, least):
    out = {}
    for f in files:
        for m in re.finditer(r"\"(%s{%d,})\"" % (HEX, least - 1), joined(f)):
            out.setdefault(m[1].upper(), f.relative_to(MOD).as_posix())
    return out


def run_dumps(mod):
    if not all(pathlib.Path(p).exists() for p in DUMPS.values()):
        print("check spots on the game dumps: SKIP (dumps not found)")
        return
    spots = re.findall(r"\"(%s+)\"" % HEX, joined(MOD / "shared/code_ready.h"))
    check(len(spots) == 3 and not any("?" in s for s in spots), "code_ready.h: %d spots" % len(spots))
    code = [f for f in MOD.rglob("*") if f.suffix in (".h", ".hpp", ".c", ".cpp", ".inc", ".json") and f.name != "code_ready.h"
            and not {"tests", "build", "third_party"} & set(f.relative_to(MOD).parts)]
    every = patterns(code, 7)
    own = patterns([f for f in mod.glob("*") if f in code], 5)
    check(len(every) > 1000 and len(own) > 30, "patterns read: %d of all mods, %d of %s" % (len(every), len(own), mod.name))
    gt = next(e["pattern"] for e in json.loads((MOD / "framepacing/rvas.json").read_text(encoding="utf-8"))["rvas"] if int(e["rva"], 16) == 0x23D81A3)
    for build, path in DUMPS.items():
        with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as img:
            e = struct.unpack_from("<I", img, 0x3C)[0]
            size, start = struct.unpack_from("<II", img, e + 24 + struct.unpack_from("<H", img, e + 20)[0] + 8)  # .text; dump offset = rva
            find = lambda p: [m.start() for m in rx(p).finditer(img, start, start + size)]
            hits = [find(s) for s in spots]
            if not check(all(len(h) == 1 for h in hits), "%s: matches per spot %s (want 1 each)" % (build, [len(h) for h in hits])):
                continue
            at = [h[0] for h in hits]
            places = {p: find(p) for p in own}
            places = {h[0]: p for p, h in places.items() if len(h) == 1}
            check(len(places) > 30, "%s: only %d places found" % (build, len(places)))
            check(at[0] < min(places) and max(places) < at[2], "%s: needed %X..%X, spots %X..%X" % (build, min(places), max(places), at[0], at[2]))
            groupthink = find(gt)[0]
            check(groupthink < at[1] < at[2], "%s: the middle spot is not above Group Think's code" % build)
            for s, a in zip(spots, at):
                near = bytes(img[a - NEAR:a + len(s.split()) + NEAR])
                for p, f in every.items():
                    check(not rx(p).search(near), "%s: %s has a pattern at the spot %X: %s" % (build, f, a, p[:60]))
            print("%s: spots %s, needed places %X..%X, Group Think %X" % (build, " ".join("%X" % a for a in at), min(places), max(places), groupthink))


def run(mod, source):
    run_wait(mod, source)
    run_dumps(mod)
    print("CODE READY %s: %s" % (mod.name, "%d FAILED" % bad if bad else "ALL OK"))
    return 1 if bad else 0
