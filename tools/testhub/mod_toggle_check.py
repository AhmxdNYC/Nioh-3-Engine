r"""mod_toggle_check.py - rule 13 on the running game: each mod off and on again, one at a time, while everything else stays up.

    py -I tools\testhub\mod_toggle_check.py               Nioh 3 must be running (title screen or a quiet spot); about 1-2 minutes
    py -I tools\testhub\mod_toggle_check.py --only A,B    only these [Mods] names
    py -I tools\testhub\mod_toggle_check.py --unit        the judging rules only, no game

It writes [Mods] <Name>=0 / 1 into Nioh3Engine.ini the way Mod Forge does (Core re-reads it within 500 ms) and reads Nioh3Engine.log.
A step passes when the game still runs and its window answers, no other mod's switch flipped, and no new line says "faulted". A mod
whose own flip Core never logs is listed as "next start": it does not follow its switch live (the Jumpscare mod reads the ini itself). The ini is put back byte for byte at the end, also after Ctrl+C. It never starts or closes the game.
"""
import argparse
import csv
import ctypes
import io
import os
import re
import subprocess
import sys
import time
from pathlib import Path

GAME = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Nioh3")
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "release"))
FLIP = re.compile(r"live: \[Mods\] (.+?)=(-?\d+) \(")
LOADED = re.compile(r"\] Loader: (\S+) loaded(?: dormant .*?| from manifest)?(?: \+ init)? \(-?\d+\)")
FAULT = re.compile(r"faulted|0xC0000005", re.I)


def loaded_mods(log):
    """Modules of the newest start in the log, in load order."""
    log = log[log.rfind("Core API v"):] if "Core API v" in log else log
    return list(dict.fromkeys(LOADED.findall(log)))


def judge(name, value, lines, alive, answers):
    """What is wrong after [Mods] name=value was written; lines = the log since then. Empty list = pass."""
    bad = []
    if not alive:
        return ["the game closed"]
    if not answers:
        bad.append("the game window does not answer")
    flips = [(m[1], int(m[2])) for m in map(FLIP.search, lines) if m]
    others = sorted({n for n, _ in flips if n.lower() != name.lower()})
    if others:
        bad.append("other mods flipped too: " + ", ".join(others))
    bad += ["fault: " + l.strip()[:160] for l in lines if FAULT.search(l)]
    return bad


def flipped(name, value, lines):
    return any(m[1].lower() == name.lower() and int(m[2]) == value for m in map(FLIP.search, lines) if m)


def game_pid():
    r = subprocess.run(["tasklist", "/FI", "IMAGENAME eq Nioh3.exe", "/FO", "CSV", "/NH"], capture_output=True, text=True, errors="replace")
    for row in csv.reader(io.StringIO(r.stdout)):
        if row and row[0].lower() == "nioh3.exe":
            return int(row[1])
    return 0


def window_answers(pid):
    """True when no visible top window of the game is hung."""
    u = ctypes.windll.user32
    hung = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_void_p)
    def each(h, _):
        p = ctypes.c_ulong()
        u.GetWindowThreadProcessId(ctypes.c_void_p(h), ctypes.byref(p))
        if p.value == pid and u.IsWindowVisible(ctypes.c_void_p(h)) and u.IsHungAppWindow(ctypes.c_void_p(h)):
            hung.append(h)
        return True
    u.EnumWindows(each, None)
    return not hung


def unit():
    line = "[12:00:00] [Core] live: [Mods] SoulCores=0 (Nioh3Engine.ini changed on disk)"
    log = "Core API v4\n[x] Loader: Old loaded + init (7)\nCore API v4\n[x] Loader: A loaded + init (7)\n[x] Loader: B loaded dormant ([Mods] B=0, live toggle) + init (7)\n[x] Loader: C loaded from manifest + init (7)\n[x] Loader: D loaded (0)\n[x] Loader: manifest D (Mods\\D): built-in mod, menu rows only\n"
    cases = [(judge("SoulCores", 0, [line], True, True), 0), (judge("SoulCores", 1, [], True, True), 0), (judge("Weather", 0, [line], True, True), 1),
             (judge("SoulCores", 0, [line, "X faulted (0xC0000005)"], True, True), 1), (judge("SoulCores", 0, [line], False, True), 1),
             (judge("SoulCores", 0, [line], True, False), 1)]
    bad = [i for i, (got, n) in enumerate(cases, 1) if len(got) != n]
    if loaded_mods(log) != ["A", "B", "C", "D"] or not flipped("soulcores", 0, [line]) or flipped("SoulCores", 1, [line]):
        bad.append("loaded_mods")
    print("mod_toggle_check unit:", "OK" if not bad else f"FAIL {bad}")
    return 1 if bad else 0


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--game-dir", type=Path, default=GAME)
    p.add_argument("--only", default="")
    p.add_argument("--settle", type=float, default=1.0, help="seconds to watch after each flip")
    p.add_argument("--unit", action="store_true")
    a = p.parse_args()
    if a.unit:
        return unit()
    import engine_layout
    pid = game_pid()
    if not pid:
        print("Nioh 3 is not running: start it, wait for the title screen, run this again.")
        return 2
    root = engine_layout.detect(a.game_dir).engine
    ini, log = root / engine_layout.ENGINE_INI, root / "Nioh3Engine.log"
    read = lambda: log.read_text(encoding="utf-8", errors="replace")
    mods = loaded_mods(read())
    if a.only:
        want = [x.strip().lower() for x in a.only.split(",")]
        mods = [m for m in mods if m.lower() in want]
    if not mods:
        print(f"No loaded mods found in {log}")
        return 2
    before = ini.read_bytes()
    put = ctypes.windll.kernel32.WritePrivateProfileStringW
    get = ctypes.windll.kernel32.GetPrivateProfileIntW
    failed, later = {}, []
    try:
        for m in mods:
            was = 1 if get("Mods", m, 1, str(ini)) else 0
            for value in (1 - was, was):
                start = log.stat().st_size
                put("Mods", m, str(value), str(ini))
                end = time.time() + 1.5  # Core looks every 500 ms
                while True:
                    with log.open("rb") as f:
                        f.seek(start)
                        lines = f.read().decode("utf-8", "replace").splitlines()
                    if flipped(m, value, lines) or time.time() > end:
                        break
                    time.sleep(0.1)
                if not flipped(m, value, lines) and m not in later:
                    later.append(m)
                time.sleep(a.settle)
                with log.open("rb") as f:
                    f.seek(start)
                    lines = f.read().decode("utf-8", "replace").splitlines()
                bad = judge(m, value, lines, game_pid() == pid, window_answers(pid))
                if bad:
                    failed.setdefault(m, []).extend(f"{'on' if value else 'off'}: {b}" for b in bad)
                if "the game closed" in bad:
                    raise SystemExit
            print(f"{'FAIL' if m in failed else 'ok  '} {m}", *failed.get(m, []), sep="\n       " if m in failed else " ", flush=True)
    except (KeyboardInterrupt, SystemExit):
        print("stopped")
    finally:
        tmp = ini.with_name(ini.name + ".toggle-check")
        tmp.write_bytes(before)
        os.replace(tmp, ini)
    print("switch live: " + ", ".join(m for m in mods if m not in later))
    print("next start:  " + (", ".join(later) or "none"))
    print(f"{len(mods) - len(failed)} of {len(mods)} mods passed" + (": " + ", ".join(failed) + " failed" if failed else ""))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
