r"""test_livegate.py - every source that asks shared/livegate.h for a mod's on / off flag has bound the flag itself.

    py -I mod/shared/tests/test_livegate.py     must end ALL PASSED

g_lg_flag is static, so each .c / .cpp has its own, and one that never calls lg_bind stays "on" for ever: that part of the mod would
go on after the player turned it off. Headers count for every source that includes them.
"""
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).resolve().parents[2]
GATE = MOD / "shared" / "livegate.h"
INC = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
ASKS = re.compile(r"\b(?:lg_on|lg_flag|lg_tick_enabled|LG_GATE)\s*\(")
BINDS = re.compile(r"\blg_bind(?:_ptr)?\s*\(")
_seen = {}


def look(p):
    if p not in _seen:
        t = p.read_text(encoding="utf-8", errors="replace")
        c = re.sub(r"//[^\n]*|/\*.*?\*/", "", t, flags=re.S)
        _seen[p] = ([q for i in INC.findall(c) if (q := (p.parent / i).resolve()).is_file()], ASKS.search(c), BINDS.search(c))
    return _seen[p]


bad, users = [], []
for src in sorted(p for e in ("*.c", "*.cpp") for p in MOD.rglob(e)):
    rel = src.relative_to(MOD)
    if {"build", "tests"} & set(rel.parts):
        continue
    todo, unit = [src.resolve()], set()
    while todo:
        p = todo.pop()
        if p not in unit:
            unit.add(p)
            todo += look(p)[0]
    if GATE not in unit:
        continue
    unit.discard(GATE)
    if any(look(p)[1] for p in unit):
        users.append(rel.as_posix())
        if not any(look(p)[2] for p in unit):
            bad.append(rel.as_posix())
for b in bad:
    print("FAIL: %s asks the live flag but never calls lg_bind: it stays on after the player turns the mod off" % b)
if len(users) < 7:
    bad.append("")
    print("FAIL: only %d sources use shared/livegate.h: %s" % (len(users), users))
print("LIVEGATE: FAILED" if bad else "LIVEGATE: ALL PASSED (%d sources: %s)" % (len(users), ", ".join(users)))
sys.exit(bool(bad))
