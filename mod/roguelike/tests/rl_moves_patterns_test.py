r"""rl_moves_patterns_test.py - the one place the moves on the screen look for themselves (mod/roguelike/rl_moves_game.h, kMvSet): the game's function that says which set
of quick slots is on. It is there exactly once on the dumps of 3.00.02, 3.00.01 and 2.02. Skips a dump that is not there.

    py -I mod/roguelike/tests/rl_moves_patterns_test.py
"""
import pathlib
import re
import sys

SRC = (pathlib.Path(__file__).resolve().parents[1] / "rl_moves_game.h").read_text(encoding="utf-8")
PAT = re.search(r'kMvSet\[\] = "([0-9A-F? ]+)"', SRC)[1]
RX = re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in PAT.split()), re.S)
bad = 0
for name, want in (("exe-dlc3-30101", None), ("exe-dlc2-30002", 0x32B3DC), ("exe-dlc2-day1", None), ("exe-baseline-pre-dlc2-e22c4a63", None)):
    p = pathlib.Path("D:/nioh3-re") / name / "Nioh3.dump.exe"
    if not p.exists():
        print("skipped, not here:", p)
        continue
    at = [m.start() for m in RX.finditer(p.read_bytes())]
    ok = len(at) == 1 and want in (None, at[0])
    bad += not ok
    print("ok  " if ok else "FAIL", name, [hex(a) for a in at])
sys.exit(bad != 0)
