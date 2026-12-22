"""Two game functions Boss Rematch calls are compiled differently before and after DLC2: MissionRequestById and MissionClearedGetSlot.
Both must be found by byte pattern on every dump, as the function the game itself uses for that job:

  * cleared = the function that returns bit 0 of the record's byte +0x38, called from 40+ places, first of all by the game's own
    SetMissionClearFlag. A second function has the same start and returns another byte (+0x21, a menu value, 2 callers). From the DLC2
    port (7948502b1) to 2.0.28 Boss Rematch read that one on 3.00.x, so 'cleared' was wrong there.
  * request = the function that asks for the mission's record and is called with the start point in r8.

The real resolver (boss_rematch/sites.cpp) runs on the dumps, and Engine Fix's table must name the same 'cleared' function. The hook
prologue length must end on an instruction. Needs no dump: the generated headers match sites.json.
    py -I mod/Nioh3BossRematch/tests/test_older_build_sites.py     (dumps: NIOH3_DUMP_30002 / _30001 / _202; skips what is not here)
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

CLEARED, REQUEST = "MissionClearedGetSlot", "MissionRequestById"
SITES = ["fn:" + CLEARED, "fn:" + REQUEST, CLEARED, REQUEST]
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
    for path, sc in ((MOD / "boss_rematch/common/sites_gen.h", False), (MOD / "soulcores/sc_sites_gen.h", True)):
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
                        "-fms-extensions", "-Xclang", "-fasync-exceptions", "-w", "-I", str(MOD / "boss_rematch"),
                        str(HERE / "older_build_sites.cpp"), "-o", str(exe)], check=True)
        for img in imgs:
            r = subprocess.run([str(exe), str(env_paths[img.version]), *SITES], capture_output=True, text=True)
            check(r.returncode == 0, f"{img.version}: resolver ended with {r.returncode}")
            got = {n: (int(a, 16), int(h)) for n, a, h in (x.split() for x in r.stdout.splitlines())}
            print(f"  {img.version}: " + ", ".join(f"{n} {a:X}" for n, (a, _) in got.items()))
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
                n = len(img.callers(fn))
                check(n >= 30, f"{img.version}: {CLEARED} at {fn:X} has only {n} callers")
                if img.version == "2.02":
                    clear = 0x1C1DB88  # SetMissionClearFlag: its own pattern is the 3.00.x one
                else:
                    s = next(s for s in json.loads((HERE.parent / "sites.json").read_text())["sites"] if s["name"] == "SetMissionClearFlag")
                    clear = img.one(s["pattern"], s["name"])
                calls = {img.callee(a) for a in range(clear, clear + 0x80)}
                check(fn in calls, f"{img.version}: the game's SetMissionClearFlag does not ask {fn:X}")
                check(img.grva(0x702B64) == fn, f"{img.version}: Engine Fix's rvas.json 702B64 is {img.grva(0x702B64):X}, not {fn:X}")
            fn = got.get("fn:" + REQUEST, (0, 0))[0]
            if fn:
                body = bytes(img.data[fn:fn + 0x60])
                check(b"\x41\x8B\xD8" in body and b"\x45\x85\xC0" in body, f"{img.version}: {REQUEST} at {fn:X} does not take the start point from r8d")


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
