"""run_padrec_game_test.py - #170464 offline tests: game lines (mission / player HP / Ki / boss) in pad recordings
(tools/testmatrix/padrec.py; EngineFix side: ../input/inrec_core.h, unit-tested by run_inrec_test.py). Not a game test.

    py -I tests/run_padrec_game_test.py

1. sample file (tests/data/padrec_sample_170464.jsonl, EngineFix InputRecord shape with game lines): load keeps the 8 pad
   events apart from the 4 game lines; info reports mission 0x1CBC, 2 HP drops, lowest HP 700.
2. state reply parsing: the #170464 suffix (hp= ki= mission=) -> dict; '-' parts -> None; an older EngineFix reply -> None.
3. GameGate (same rule as EngineFix SnapGate): HP / mission / boss at once, Ki under 1 point never, Ki-only every 250 ms.
4. BossLog: slot set / character swap / release / names; incremental poll reads only appended lines; a rotated (shorter)
   file is read from 0; the file is never held open between polls (rename succeeds right after a poll).
5. annotate: the sample Training log on the sample's clock -> Yamagata Masakage (chr 16102) at t=0, swap to chr 307259 at
   1300 ms, empty at 1900 ms; the 5000 ms line is after the last recorded line (2620 ms) and dropped; a second annotate replaces, not doubles.
6. record: scripted pad + game source + a Training log appended mid-recording -> pad events unchanged, game lines with the
   HP drop and the boss, load() round trip.
7. replay of the annotated sample into a fake VirtualPad pipe: exactly the 8 pad commands in order (game lines never sent),
   then the neutral pad.
Must end ALL PASSED.
"""
import ctypes
import json
import os
import pathlib
import shutil
import sys
import tempfile
import threading
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
sys.path.insert(0, str(REPO / "tools" / "testmatrix"))
import padrec  # noqa: E402

DATA = pathlib.Path(__file__).resolve().parent / "data"
SAMPLE = DATA / "padrec_sample_170464.jsonl"
TLOG = DATA / "training_sample_170464.log"
fails = []
n_checks = [0]


def check(c, msg):
    n_checks[0] += 1
    if not c:
        fails.append(msg)
    return c


tmp = pathlib.Path(tempfile.mkdtemp(prefix="padrecgame_"))

# 1. sample
head, ev = padrec.load(str(SAMPLE))
check(len(ev) == 8, "sample: 8 pad events, got %d" % len(ev))
check(len(head["game"]) == 4, "sample: 4 game lines, got %d" % len(head["game"]))
tl = padrec.game_timeline(head)
check(tl[-1][1]["hp"] == [700, 1200] and tl[0][1]["mission"] == 7356, "timeline values %r" % tl[-1:])
import contextlib  # noqa: E402
import io  # noqa: E402

buf = io.StringIO()
with contextlib.redirect_stdout(buf):
    rc = padrec.main(["info", str(SAMPLE)])
out = buf.getvalue()
check(rc == 0 and "missions 0x1CBC" in out and "HP drops 2" in out and "lowest HP 700" in out, "info: %s" % out)

# 2. state parsing
new = ("ok frame=10 active=1 loading=0 paused=0 player=1 pos=1.0,2.0,3.0 field=1 hp=980/1200 ki=128.0/150.0 mission=0x1CBC "
       "menu_pause=0 fg=0 armed=1")
g = padrec.game_from_state(new)
check(g == {"mission": 0x1CBC, "hp": [980, 1200], "ki": [128.0, 150.0]}, "parse new: %r" % g)
check(padrec.state_tag(new) == "field", "tag still parsed with the new fields")
g = padrec.game_from_state("ok frame=10 active=1 loading=1 paused=0 player=0 pos=0,0,0 field=0 hp=- ki=- mission=- menu_pause=0")
check(g == {"mission": None, "hp": None, "ki": None}, "parse dashes: %r" % g)
check(padrec.game_from_state("ok frame=10 active=1 loading=0 paused=0 player=1 pos=0,0,0 field=1 menu_pause=0") is None,
      "older EngineFix -> None")
check(padrec.game_from_state("err nope") is None and padrec.game_from_state("") is None, "err / empty -> None")

# 3. gate
gt = padrec.GameGate()
a = {"mission": 1, "hp": [100, 100], "ki": [50.0, 100.0]}
check(gt.changed(a, 0), "gate: first")
check(not gt.changed(dict(a), 50), "gate: same")
check(not gt.changed(dict(a, ki=[50.4, 100.0]), 400), "gate: Ki < 1 point")
check(not gt.changed(dict(a, ki=[52.0, 100.0]), 100), "gate: Ki-only within 250 ms")
check(gt.changed(dict(a, ki=[52.0, 100.0]), 300), "gate: Ki-only after 250 ms")
check(gt.changed(dict(a, ki=[52.0, 100.0], hp=[90, 100]), 310), "gate: HP drop at once")
check(gt.changed(dict(a, ki=[52.0, 100.0], hp=[90, 100], boss=[{"slot": "A", "chr": 5, "name": ""}]), 320), "gate: boss at once")
check(not gt.changed(None, 900), "gate: None")

# 4. BossLog
lp = tmp / "Nioh3Training.log"
lp.write_text("[10:00:00.000] NATIVE SLOT A: handle 01 chr 111 actor 00 (borrowed, defaults off)\n", encoding="utf-8")
bl = padrec.BossLog(str(lp))  # from the end: the old line is not seen
check(not bl.poll() and bl.bosses() == [], "bosslog from end")
with open(lp, "a", encoding="utf-8") as f:
    f.write("[10:00:01.000] NATIVE SLOT B: handle 02 chr 222 actor 00 (borrowed, defaults off)\n[10:00:01.100] FRAME METER: following Boss B - Oni (chr 222)\n[10:00:02")
check(bl.poll() and bl.bosses() == [{"slot": "B", "chr": 222, "name": "Oni"}], "bosslog append: %r" % bl.bosses())
os.replace(lp, tmp / "renamed.log")  # not held open between polls: rotation by rename works
check((tmp / "renamed.log").exists(), "rename after poll")
lp.write_text("[10:05:00.000] NATIVE SLOT B: actor 00 released (loading)\n", encoding="utf-8")  # rotated, shorter
check(bl.poll() and bl.bosses() == [], "bosslog rotated file read from 0: %r" % bl.bosses())
check(not bl.poll(), "nothing new")
bl2 = padrec.BossLog(str(tmp / "missing.log"))
check(not bl2.poll(), "missing log: no change, no error")

# 5. annotate
ann = tmp / "ann.jsonl"
n = padrec.annotate(str(SAMPLE), str(TLOG), str(ann))
h2, ev2 = padrec.load(str(ann))
check(ev2 == ev, "annotate keeps pad events")
boss_lines = [(t, gm["boss"]) for t, gm in h2["game"] if "boss" in gm]
want = [(0.0, [{"slot": "A", "chr": 16102, "name": "Yamagata Masakage"}]),
        (1300.0, [{"slot": "A", "chr": 307259, "name": ""}]),
        (1900.0, [])]
check(boss_lines == want, "annotate boss lines: %r" % boss_lines)
check(n == 4, "annotate counts 4 incl. the one after the end (dropped from the file): %d" % n)
padrec.annotate(str(ann), str(TLOG))
h3, _ = padrec.load(str(ann))
check(len([1 for _, gm in h3["game"] if "boss" in gm]) == 3, "second annotate replaces")
tl = padrec.game_timeline(h2)
check(tl[-1][1].get("hp") == [700, 1200] and tl[-1][1].get("boss") == [], "carry forward: %r" % tl[-1][1])
buf = io.StringIO()
with contextlib.redirect_stdout(buf):
    padrec.main(["info", str(ann)])
check("Yamagata Masakage (chr 16102)" in buf.getvalue(), "info names the boss: %s" % buf.getvalue())

# 6. record
rl = tmp / "rec_training.log"
rl.write_text("", encoding="utf-8")
pads = [(0, 0, 0, 0, 0, 0, 0), (0x1000, 0, 0, 0, 0, 0, 0), (0, 0, 0, 0, 32767, 0, 0)]
t_start = time.perf_counter()


def read():
    el = time.perf_counter() - t_start
    return pads[min(2, int(el / 0.25))]


def game():
    el = time.perf_counter() - t_start
    return {"mission": 7356, "hp": [1000, 1000] if el < 0.4 else [800, 1000], "ki": [100.0, 100.0]}


def append_later():
    time.sleep(0.5)
    with open(rl, "a", encoding="utf-8") as f:
        f.write("[12:00:00.000] NATIVE SLOT A: handle 05 chr 42450 actor 00 (borrowed, defaults off)\n")


th = threading.Thread(target=append_later)
th.start()
recf = tmp / "rec.jsonl"
nev = padrec.record(str(recf), sec=1.0, poll_ms=2.0, state_ms=50, read=read, state_source=lambda: "field", quiet=True,
                    training_log=str(rl), game_source=game)
th.join()
h4, ev4 = padrec.load(str(recf))
check(nev == 3 and [e[1] for e in ev4] == pads, "record pad events: %d %r" % (nev, [e[1] for e in ev4]))
hps = [gm["hp"][0] for _, gm in h4["game"]]
check(hps[0] == 1000 and 800 in hps, "record HP drop: %r" % hps)
check(any(gm.get("boss") == [{"slot": "A", "chr": 42450, "name": ""}] for _, gm in h4["game"]), "record boss: %r" % h4["game"])
check(len(h4["game"]) <= 4, "record: no line per poll (%d game lines)" % len(h4["game"]))

# 7. replay into a fake VirtualPad pipe
k32 = ctypes.WinDLL("kernel32", use_last_error=True)
k32.CreateNamedPipeW.restype = ctypes.c_void_p
k32.CreateNamedPipeW.argtypes = [ctypes.c_wchar_p] + [ctypes.c_uint32] * 6 + [ctypes.c_void_p]
k32.ConnectNamedPipe.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
k32.ReadFile.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint32, ctypes.POINTER(ctypes.c_uint32), ctypes.c_void_p]
k32.WriteFile.argtypes = k32.ReadFile.argtypes
k32.CloseHandle.argtypes = [ctypes.c_void_p]
pipe = r"\\.\pipe\padrecgame_%d" % os.getpid()
got = []


def serve():
    h = k32.CreateNamedPipeW(pipe, 3, 0, 1, 4096, 4096, 0, None)
    k32.ConnectNamedPipe(h, None)
    b = b""
    tb = ctypes.create_string_buffer(4096)
    nr = ctypes.c_uint32()
    while k32.ReadFile(h, tb, 4096, ctypes.byref(nr), None) and nr.value:
        b += tb.raw[:nr.value]
        while b"\n" in b:
            ln, b = b.split(b"\n", 1)
            got.append(ln.decode().strip())
            o = b"ok\n"
            w = ctypes.c_uint32()
            k32.WriteFile(h, o, len(o), ctypes.byref(w), None)
    k32.CloseHandle(h)


srv = threading.Thread(target=serve, daemon=True)
srv.start()
time.sleep(0.2)
rc, info = padrec.replay(str(ann), pipe=pipe, speed=4.0, quiet=True)
time.sleep(0.2)
want_cmds = ["pad 0000 0 0 0 0 0 0"] + [padrec.pad_cmd(p) for _, p, _ in ev] + ["pad 0000 0 0 0 0 0 0"]
check(rc == 0 and got == want_cmds, "replay commands: rc %s\n  got  %r\n  want %r" % (rc, got, want_cmds))

shutil.rmtree(tmp, ignore_errors=True)
if fails:
    print("FAILED (%d of %d checks):\n  %s" % (len(fails), n_checks[0], "\n  ".join(fails)))
    sys.exit(1)
print("PADREC GAME LINES: ALL PASSED (%d checks)" % n_checks[0])
