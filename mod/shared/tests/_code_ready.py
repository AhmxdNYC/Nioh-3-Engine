r"""_code_ready.py - the checks behind every mod's tests/run_code_ready.py: run() for the mods with a WaitDecrypted() of
their own (Frame Pacing, Diagnostics, Saves, the menu), run_start() for the others.

1. The mod's tests/code_ready_test.cpp runs the real wait of the mod's source on a made-up image that is unpacked piece by piece.
2. The check spots on the game dumps (skipped without them): each is there exactly once, the first lies below and the last above
   every place the mod looks up, the middle one above Group Think's code, and no byte pattern of any mod lies on one or close to it
   (a mod could change those bytes)."""
import json
import os
import pathlib
import re
import struct
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent.parent
DUMPS = {"3.00.02": r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe", "3.00.01": r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = str(NEWEST)
HEX = r"(?:[0-9A-Fa-f]{2}|\?\?)(?: (?:[0-9A-Fa-f]{2}|\?\?))"
NEAR = 64
bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def build_and_run(test, inc, folders=(), helpers=""):
    """test: the mod's code_ready_test.cpp; inc: its start code; folders: where the mod's own sources come from"""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        (pathlib.Path(tmp) / "wait_decrypted.inc").write_text(inc, encoding="utf-8")
        (pathlib.Path(tmp) / "wait_helpers.inc").write_text(helpers, encoding="utf-8")
        exe = pathlib.Path(tmp) / "code_ready_test.exe"
        cmd = [sys.executable, "-m", "ziglang", "c++", "-mcx16", "-std=c++17", "-O2", "-fms-extensions", "-Xclang", "-fasync-exceptions",
               "-fno-exceptions", "-Wno-unused-function", "-Wno-nullability-completeness", "-I", tmp]  # with both exception kinds clang crashes
        for f in folders:
            cmd += ["-I", str(f)]
        r = subprocess.run([*cmd, str(test), "-o", str(exe), "-luser32", "-lversion"], capture_output=True, text=True)
        if r.returncode:
            sys.exit("%s did not build\n%s" % (test, r.stderr[-4000:]))
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120, cwd=tmp)
        print(r.stdout.strip())
        check(r.returncode == 0, "code_ready_test (exit %d)" % r.returncode)


def run_wait(mod, source):
    m = re.search(r"^\S+ WaitDecrypted\(\) \{\n.*?^\}\n", pathlib.Path(source).read_text(encoding="utf-8"), re.S | re.M)
    if not m:
        sys.exit("FAIL: no WaitDecrypted() in %s" % source)
    build_and_run(mod / "tests/code_ready_test.cpp", m[0])


def joined(path):
    return re.sub(r"\"\s*\"", "", path.read_text(encoding="utf-8", errors="replace"))


def rx(pattern):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pattern.split()), re.S)


def matches(img, pattern, lo, hi):
    """where the pattern is in img[lo:hi]: its longest run without a wildcard is looked for first"""
    run = max(re.finditer(r"(?:[0-9A-F]{2} ?)+", pattern), key=lambda m: len(m[0]))
    head, run, out, r = run.start() // 3, bytes.fromhex(run[0]), [], rx(pattern)
    at = img.find(run, lo, hi)
    while at >= 0:
        if r.match(img, at - head):
            out.append(at - head)
        at = img.find(run, at + 1, hi)
    return out


def patterns(files, least):
    """the byte patterns ("48 8B ?? ..") and byte lists (0x48, 0x8B, ..) in the files"""
    out = {}
    for f in files:
        text = joined(f)
        for m in re.finditer(r"\"(%s{%d,})\"" % (HEX, least - 1), text):
            out.setdefault(m[1].upper(), f.relative_to(MOD).as_posix())
        for m in re.finditer(r"\{\s*(0x[0-9A-Fa-f]{2}(?:,\s*0x[0-9A-Fa-f]{2}){%d,}),?\s*\}" % (least - 1), text):
            out.setdefault(" ".join(re.findall(r"0x(..)", m[1])).upper(), f.relative_to(MOD).as_posix())
    return out


def run_dumps(name, own_files, least=30):
    """least: how many patterns of its own the mod surely has, so that a reader that finds none does not pass"""
    if not all(pathlib.Path(p).exists() for p in DUMPS.values()):
        print("check spots on the game dumps: SKIP (dumps not found)")
        return
    spots = re.findall(r"\"(%s+)\"" % HEX, joined(MOD / "shared/code_ready.h"))
    check(len(spots) == 3 and not any("?" in s for s in spots), "code_ready.h: %d spots" % len(spots))
    code = [f for f in MOD.rglob("*") if f.suffix in (".h", ".hpp", ".c", ".cpp", ".inc", ".json") and f.name != "code_ready.h"
            and not {"tests", "build", "third_party"} & set(f.relative_to(MOD).parts)]
    every = patterns(code, 7)
    own = patterns([f for f in own_files if f in code], 5)
    check(len(every) > 1000 and len(own) > least, "patterns read: %d of all mods, %d of %s" % (len(every), len(own), name))
    gt = next(e["pattern"] for e in json.loads((MOD / "framepacing/rvas.json").read_text(encoding="utf-8"))["rvas"] if int(e["rva"], 16) == 0x23D81A3)
    for build, path in DUMPS.items():
        with open(path, "rb") as f:
            img = f.read()
            e = struct.unpack_from("<I", img, 0x3C)[0]
            size, start = struct.unpack_from("<II", img, e + 24 + struct.unpack_from("<H", img, e + 20)[0] + 8)  # .text; dump offset = rva
            find = lambda p: matches(img, p, start, start + size)
            hits = [find(s) for s in spots]
            if not check(all(len(h) == 1 for h in hits), "%s: matches per spot %s (want 1 each)" % (build, [len(h) for h in hits])):
                continue
            at = [h[0] for h in hits]
            places = {p: find(p) for p in own}
            places = {h[0]: p for p, h in places.items() if len(h) == 1}
            check(len(places) > least, "%s: only %d places found" % (build, len(places)))
            check(at[0] < min(places) and max(places) < at[2], "%s: needed %X..%X, spots %X..%X" % (build, min(places), max(places), at[0], at[2]))
            groupthink = find(gt)[0]
            check(groupthink < at[1] < at[2], "%s: the middle spot is not above Group Think's code" % build)
            for s, a in zip(spots, at):
                near = bytes(img[a - NEAR:a + len(s.split()) + NEAR])
                for p, f in every.items():
                    check(not rx(p).search(near), "%s: %s has a pattern at the spot %X: %s" % (build, f, a, p[:60]))
            print("%s: spots %s, needed places %X..%X, Group Think %X" % (build, " ".join("%X" % a for a in at), min(places), max(places), groupthink))


def done(name):
    print("CODE READY %s: %s" % (name, "%d FAILED" % bad if bad else "ALL OK"))
    return 1 if bad else 0


def run(mod, source, least=30):
    run_wait(mod, source)
    run_dumps(mod.name, mod.glob("*"), least)
    return done(mod.name)


def run_start(tests, home, source, first, last, own_files, least=30, helpers=None, whole_line=False, test="code_ready_test.cpp"):
    """a mod whose worker starts right after the wait: the lines after `first` up to and with `last` in home/source are run
    helpers: a pattern for the functions of the source those lines call; test: the test file they are built into"""
    folder = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else home
    text = (folder / source).read_text(encoding="utf-8")
    m = re.search(re.escape(first) + r"\n(.*?^ *" + re.escape(last) + (r"[^\n]*" if whole_line else "") + r")", text, re.S | re.M)
    if not m:
        sys.exit("FAIL: no start code in %s" % (folder / source))
    body = m[1]
    used = "".join(h[0] for h in re.finditer(helpers, text, re.S | re.M)) if helpers else ""
    build_and_run(tests / test, body + "\n", (folder, home), used)
    run_dumps(tests.parent.name, own_files, least)
    return done(tests.parent.name)
