"""Game functions Boss Rematch uses that are compiled differently before and after DLC2: MissionRequestById, MissionClearedGetSlot and
MissionFlagsFresh. All must be found by byte pattern on every dump, as the function the game itself uses for that job:

  * cleared = the function that returns bit 0 of the record's byte +0x38, called from 40+ places, first of all by the game's own
    SetMissionClearFlag. A second function has the same start and returns another byte (+0x21, a menu value, 2 callers). From the DLC2
    port (7948502b1) to 2.0.28 Boss Rematch read that one on 3.00.x, so 'cleared' was wrong there.
  * fresh = the reset of a mission's own flags (Fight again directly reads its offsets, bossrush/one/fresh_mission_calc.h): the flag row
    is the one the game's SetMissionFlag writes, and the function that leaves a mission does this reset (3.00.x calls it, 2.02 has a copy
    of it inline). To 2.0.28 this one was listed as gone on 3.00.x, so 'Fight again directly' always went through the shrine there.
  * request = the function that asks for the mission's record and is called with the start point in r8.

The real resolver (bossrush/one/sites.cpp) runs on the dumps. The hook prologue length must end on an instruction. (TestKit's tour asks
the same 'cleared' function; its own test proves it by the same two facts.) Needs no dump: the generated headers match sites.json.
    py -I mod/bossrush/tests/test_older_build_sites.py     (dumps: NIOH3_DUMP_30002 / _30001 / _202; skips what is not here)
"""
import json
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parents[1]
sys.path[:0] = [str(HERE.parent / "tools"), str(MOD / "Nioh3EngineFix" / "tests")]
import _gamedump  # noqa: E402

CLEARED, REQUEST, FRESH = "MissionClearedGetSlot", "MissionRequestById", "MissionFlagsFresh"
RETURN = "MissionRequestReturn"
SAVE = "SaveFileWriteAtomic"
SITES = ["fn:" + SAVE, "call:" + SAVE, "fn:" + CLEARED, "fn:" + REQUEST, CLEARED, REQUEST, "fn:" + FRESH]
SET_FLAG = 0x70275C  # SetMissionFlag on 2.02; a script native, so found by its first bytes on the others
LEAVE = ("48 89 5C 24 08 57 48 83 EC 20 40 8A F9 8A DA 48 8B 0D ?? ?? ?? ??")  # the function that leaves a mission, every version
bad = []


def check(ok, msg):
    if not ok:
        bad.append(msg)
        print("FAIL:", msg)


def headers_in_sync():
    try:
        import derive_sites as d
    except ImportError as e:
        print("SKIP: header check needs", e.name)
        return
    doc = json.loads((HERE.parent / "sites.json").read_text())
    t, z = int(doc["build"]["timestamp"], 16), int(doc["build"]["size_of_image"], 16)
    for path, sc in ((MOD / "bossrush/one/common/sites_gen.h", False), (MOD / "soulcores/sc_sites_gen.h", True)):
        check(path.read_text() == d.render_h(doc["sites"], t, z, soulcores=sc), f"{path.name} differs from sites.json (derive_sites.py --render)")


def boundaries(img, a, n):
    import capstone
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    out = {0}
    for i in md.disasm(bytes(img.data[a:a + 32]), a):
        out.add(i.address + i.size - a)
        if i.address + i.size - a >= n:
            break
    return out


def main():
    headers_in_sync()
    imgs = _gamedump.dumps()
    if not imgs:
        return
    env_paths = {v: p for v, p in _gamedump_paths()}
    with tempfile.TemporaryDirectory() as td:
        exe = pathlib.Path(td) / "r.exe"
        subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-O0", "-fno-sanitize=all", "-fno-exceptions",
                        "-fms-extensions", "-Xclang", "-fasync-exceptions", "-w", "-I", str(MOD / "bossrush" / "one"),
                        str(HERE / "older_build_sites.cpp"), "-o", str(exe)], check=True)
        for img in imgs:
            r = subprocess.run([str(exe), str(env_paths[img.version]), *SITES], capture_output=True, text=True)
            check(r.returncode == 0, f"{img.version}: resolver ended with {r.returncode}")
            got = {n: (int(a, 16), int(h)) for n, a, h in (x.split() for x in r.stdout.splitlines())}
            print(f"  {img.version}: " + ", ".join(f"{n} {a:X}" for n, (a, _) in got.items()))
            # the Trips tool hooks MissionRequestReturn before Boss Match looks: found all the same, at the same place (12-24: it was lost)
            r = subprocess.run([str(exe), str(env_paths[img.version]), "fn:" + RETURN, "+fn:" + RETURN], capture_output=True, text=True)
            free, hooked = ([int(x.split()[1], 16) for x in r.stdout.splitlines()] + [0, 0])[:2]
            check(free and hooked == free, f"{img.version}: {RETURN} at {free:X}, with another mod's hook on it at {hooked:X}")
            # the call that writes a save, found by its own place and not by where it leads (another mod may hold it): the one way to the writer
            fn, at = got.get("fn:" + SAVE, (0, 0))[0], got.get("call:" + SAVE, (0, 0))[0]
            ways = img.callers(fn, b"\xE8\xE9") if fn else []
            check(fn and ways == [at], f"{img.version}: the save writer {fn:X} is called at {[hex(w) for w in ways]}, found {at:X}")
            for n in (CLEARED, REQUEST):
                fn, (at, head) = got.get("fn:" + n, (0, 0))[0], got.get(n, (0, 0))
                check(fn, f"{img.version}: fn:{n} not found")
                check(at == fn, f"{img.version}: the {n} hook is at {at:X}, not at the function {fn:X}")
                if at:
                    check(head in boundaries(img, at, head), f"{img.version}: {n} hook prologue of {head} bytes cuts an instruction")
            fn = got.get("fn:" + CLEARED, (0, 0))[0]
            if fn:
                body = bytes(img.data[fn:fn + 0xA0])
                check(re.search(rb"\x48\x63\xC8\x8A\x44\x11\x38\x24\x01", body), f"{img.version}: {CLEARED} at {fn:X} does not return record +0x38 bit 0")
                # Boss Match difficulty (journey_calc.h) hands it a copy of the header: it may read only the first byte and +8
                pick = [img.callee(fn + m.start()) for m in re.finditer(rb"\xE8", body[:-5])]
                check(any(p and bytes(img.data[p:p + 4]) == b"\x8A\x01\x3C\x06" for p in pick), f"{img.version}: {CLEARED} does not take the Journey from the header's first byte")
                check(re.search(rb"[\x48\x4C]\x8B[\x59\x49]\x08", body[:0x20]), f"{img.version}: {CLEARED} does not take the data from the header's +8")
                n = len(img.callers(fn))
                check(n >= 30, f"{img.version}: {CLEARED} at {fn:X} has only {n} callers")
                if img.version == "2.02":
                    clear = 0x1C1DB88  # SetMissionClearFlag: its own pattern is the 3.00.x one
                else:
                    s = next(s for s in json.loads((HERE.parent / "sites.json").read_text())["sites"] if s["name"] == "SetMissionClearFlag")
                    clear = img.one(s["pattern"], s["name"])
                calls = {img.callee(a) for a in range(clear, clear + 0x80)}
                check(fn in calls, f"{img.version}: the game's SetMissionClearFlag does not ask {fn:X}")
            fn = got.get("fn:" + REQUEST, (0, 0))[0]
            if fn:
                body = bytes(img.data[fn:fn + 0x60])
                check(b"\x41\x8B\xD8" in body and b"\x45\x85\xC0" in body, f"{img.version}: {REQUEST} at {fn:X} does not take the start point from r8d")

            fresh(img, got.get("fn:" + FRESH, (0, 0))[0], pathlib.Path(td))


def fresh(img, fn, td):
    check(fn, f"{img.version}: fn:{FRESH} not found")
    if not fn:
        return
    exe = td / "f.exe"
    if not exe.exists():
        (td / "f.cpp").write_text('#include "fresh_mission_calc.h"\n#include <cstdio>\n#include <cstdlib>\nint main(int n, char** v) { uint8_t c[kFreshCodeSize]; '
                                  'if (n != 1 + (int)sizeof c) return 2; for (int i = 1; i < n; ++i) c[i - 1] = (uint8_t)strtoul(v[i], nullptr, 16); FreshLayout l; '
                                  'if (!FreshLayoutOf(c, l)) return 1; printf("%x %x %x %x", l.counter[0], l.counter[1], l.counter[2], l.row); }')
        subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-I", str(MOD / "bossrush" / "one"),
                        str(td / "f.cpp"), "-o", str(exe)], check=True)
    r = subprocess.run([str(exe), *("%02x" % b for b in img.data[fn:fn + 68])], capture_output=True, text=True)
    if not check_ok(r.returncode == 0, f"{img.version}: {FRESH} at {fn:X}: its offsets cannot be read"):
        return
    *counters, row = (int(x, 16) for x in r.stdout.split())
    print(f"  {img.version}: mission flags +{row:X}, counters " + " ".join(f"+{c:X}" for c in counters))
    s = next(s for s in json.loads((HERE.parent / "sites.json").read_text())["sites"] if s["name"] == "SetMissionFlag")
    setter = SET_FLAG if img.version == "2.02" else img.one(s["pattern"], s["name"])
    m = re.search(rb"\x88\x9C\x0A(....)", bytes(img.data[setter:setter + 0xA0]), re.S)  # mov [mission + 400h * slot + flag + row], bl
    check(m and int.from_bytes(m[1], "little") == row, f"{img.version}: the game's SetMissionFlag does not write the row at +{row:X}")
    leave = [a for a in img.find(LEAVE) if img.callee(a + 22) == fn or bytes(img.data[a + 24:a + 30]) == b"\x41\xB8\x00\x04\x00\x00"]
    check(len(leave) == 1, f"{img.version}: {len(leave)} functions leave a mission with this reset, not one")


def check_ok(ok, msg):
    check(ok, msg)
    return ok


def _gamedump_paths():
    import os
    for var, usual in _gamedump.USUAL.items():
        for p in ([pathlib.Path(os.environ[var])] if os.environ.get(var) else usual):
            if p.is_file():
                yield _gamedump.Image(p).version, p
                break


main()
print("older build sites: " + ("ALL OK" if not bad else f"{len(bad)} FAILURE(S)"))
sys.exit(1 if bad else 0)
