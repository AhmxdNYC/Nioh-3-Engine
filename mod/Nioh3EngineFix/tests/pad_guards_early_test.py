"""The two pad map guards go in right after the game's code is readable, and only once (GitHub #377: a slow start, and the game read a half-rebuilt
pad map while Engine Fix was still patching).
py -I mod/Nioh3EngineFix/tests/pad_guards_early_test.py [src folder]"""
import re
import sys
from pathlib import Path

SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1] / "src"


def code(name):
    return re.sub(r"//[^\n]*", "", (SRC / name).read_text(encoding="utf-8").replace("\r\n", "\n"))


def body(text, head):
    at = text.find(head)
    return text[at:text.index("\n}", at)] if at >= 0 else ""


fails = []
worker, guards = body(code("dllmain.cpp"), "efboot::End Worker() {"), code("ef_guards.cpp")
steps = ["bootwait::Run(", "efguards::StartPads(ctx)", "N3PluginsWait ", "efinstall::Run("]
at = [worker.find(s) for s in steps]
if -1 in at or at != sorted(at):
    fails.append("Worker() must run these in this order: %s (found at %s)" % (", ".join(steps), at))
if worker.count("efguards::StartPads(") != 1:
    fails.append("Worker() must start the pad guards exactly once")
pads, rest = body(guards, "void StartPads(const Ctx& c) {"), body(guards, "void Start(const Ctx& c) {")
for g in ("StartPadguard(c)", "StartPadmaplock(c)"):
    if g not in pads:
        fails.append("StartPads() does not call " + g)
    if g in rest:
        fails.append("Start() still calls %s: that is after the patches" % g)
for f in fails:
    print("FAIL", f)
print("pad_guards_early_test:", "%d FAILED" % len(fails) if fails else "all passed")
sys.exit(bool(fails))
