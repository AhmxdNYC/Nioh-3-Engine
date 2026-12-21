"""run_inrec_test.py - InputRecord ([Debug] InputRecord, #159294) offline tests: the in-mod pad recorder (../input/inrec_core.h,
../input/vpad.cpp) and its replay (tools/testmatrix/padrec.py). Not a game test.

    py -I tests/run_inrec_test.py

1. unit: tags, change-only recording, ring full (drops counted, nothing overwritten), JSONL line format (inrec_harness unit).
2. record, VirtualPad = 0: the real hook on a fake IAT slot + the real writer thread, a scripted real pad (taps, a 10 ms tap,
   a disconnect with stale bytes, stick sweep in 8 ms steps, triggers) read 5x per 60 Hz frame. The file (padrec.load = JSONL
   parse) must hold exactly the changes of what the game read, in order, with the read-to-read times within 1 ms.
3. record, VirtualPad = 2 (merge) with a virtual Y held 380..560 ms: no read carrying virtual input is in the file.
4. replay: the step-2 file through padrec.replay into the real VirtualPad code (tests/padrec_harness.cpp, fake 60 Hz game):
   every game frame reads the recorded state at its time or the one before it (within 1 frame); end-to-end timing drift and
   the 90th-percentile send lateness stay under 4 ms (one late send under machine load may reach 1.5 frames, 25 ms).
5. files: blank lines skipped, a cut last line dropped (header truncated), garbled / non-object / timeless lines rejected.
6. off by default: the real vpad::Start on the harness's own XInputGetState import - InputRecord = 0 writes no file (0 bytes)
   and logs nothing; InputRecord = 1 writes the header; VirtualPad = 1 refuses to record; InputRecord = 2 is off; ini default 0.
Must end ALL PASSED.
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
MAIN = pathlib.Path(r".")
sys.path.insert(0, str(REPO / "tools" / "testmatrix"))
import padrec  # noqa: E402

OUT = ROOT / "build" / "inrectest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []
counts = {"checks": 0}


def check(c, msg):
    counts["checks"] += 1
    if not c:
        fails.append(msg)
    return c


setup = REPO / "tools" / "msvc" / "setup_x64.bat"
if not setup.exists():
    setup = MAIN / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""


def build(name, srcs, libs):
    cmd = pre + ('cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE %s /Fo"%s\\\\" /Fe"%s\\%s.exe" /link %s' % (
        " ".join('"%s"' % s for s in srcs), OUT, OUT, name, libs))
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-4000:], r.stderr[-2000:])
        sys.exit("compile failed: " + name)
    check(not [ln for ln in r.stdout.splitlines() if "warning" in ln], "%s: compiler warnings %s" % (name, [ln for ln in r.stdout.splitlines() if "warning" in ln][:3]))
    return OUT / (name + ".exe")


T, S = ROOT / "tests", EfSrc(ROOT)
HX = build("inrec_harness", [T / "inrec_harness.cpp", S / "vpad.cpp"], "kernel32.lib user32.lib winmm.lib xinput.lib")
PX = build("padrec_harness", [T / "padrec_harness.cpp", S / "vpad.cpp"], "kernel32.lib user32.lib winmm.lib")
tmp = pathlib.Path(tempfile.mkdtemp(prefix="inrec_"))

# ---- 1. unit ----
r = subprocess.run([str(HX), "unit"], capture_output=True, text=True, timeout=60)
check(r.returncode == 0 and "UNIT PASSED" in r.stdout, "unit: %s" % r.stdout[-1500:])
print("unit: %s" % ("PASSED" if r.returncode == 0 else "FAILED"))


# ---- 2/3. record ----
def scripted(mode):
    f = tmp / ("rec%d.jsonl" % mode)
    r = subprocess.run([str(HX), "scripted", str(f), str(mode)], capture_output=True, text=True, timeout=60)
    reads = []
    for ln in r.stdout.splitlines():
        if ln.startswith("R "):
            x = ln.split()
            conn = x[3] == "1"
            pad = (int(x[4], 16),) + tuple(int(v) for v in x[5:11])
            reads.append((int(x[1]), x[2] == "1", conn, pad))
    check(r.returncode == 0 and "RECORDING 1" in r.stdout and "DONE" in r.stdout, "scripted %d: %s" % (mode, r.stdout[-800:]))
    return f, reads, r.stdout


def expected(reads):
    """the Recorder rule: a non-virtual read that differs (connected, pad) from the last recorded one"""
    out, last = [], None
    for us, virt, conn, pad in reads:
        if virt:
            continue
        key = (conn, pad if conn else padrec.NEUTRAL)
        if key != last:
            out.append((us, key))
            last = key
    return out


def compare(mode, f, reads):
    head, ev = padrec.load(str(f))
    raw = [json.loads(ln) for ln in f.read_text(encoding="utf-8").splitlines() if ln.strip()]
    check(head.get("source") == "enginefix" and head.get("clock") == "qpc", "header %s" % head)
    check(all("frame" in o for o in raw[1:]), "every event has a frame field")
    exp = expected(reads)
    got = [((o["pad"] is not None), tuple(o["pad"]) if o["pad"] is not None else padrec.NEUTRAL) for o in raw[1:]]
    check(got == [k for _, k in exp], "mode %d: recorded changes differ from the game's reads: got %d, want %d; first diff at %s" % (
        mode, len(got), len(exp), next((i for i, (a, b) in enumerate(zip(got, [k for _, k in exp])) if a != b), min(len(got), len(exp)))))
    worst = 0.0
    if len(got) == len(exp) and exp:
        for i in range(1, len(exp)):
            d_rec = ev[i][0] - ev[0][0]
            d_game = (exp[i][0] - exp[0][0]) / 1000.0
            worst = max(worst, abs(d_rec - d_game))
        check(worst <= 1.0, "mode %d: recorded times drift from the read times by %.3f ms" % (mode, worst))
    return head, ev, exp, worst


f0, reads0, _ = scripted(0)
head0, ev0, exp0, w0 = compare(0, f0, reads0)
check(any(not k[0] for _, k in exp0) and any(k[1][0] == 0x2000 for _, k in exp0), "the disconnect and the 40 ms B tap were read and recorded")
check(any(e[2] == "unknown" for e in ev0), "state tag unknown off-game")
check(all(not (p[0] & 0x8000) for _, p, _ in ev0), "stale bytes of a failed read recorded")
print("record (VirtualPad = 0): %d reads -> %d events = every change the game read, in order, times within %.3f ms" % (len(reads0), len(ev0), w0))

f2, reads2, out2 = scripted(2)
head2, ev2, exp2, w2 = compare(2, f2, reads2)
nvirt = sum(1 for r_ in reads2 if r_[1])
check(nvirt >= 5 and "CTL hold Y" in out2, "merge: virtual reads %d" % nvirt)
check(all(not (p[0] & 0x8000) for _, p, _ in ev2), "merge: a read carrying the virtual Y was recorded")
print("record (VirtualPad = 2, virtual Y held): %d reads, %d carried virtual input and were skipped, %d events, times within %.3f ms" % (
    len(reads2), nvirt, len(ev2), w2))

# ---- 4. replay ----
pipe = r"\\.\pipe\nioh3vpad_inrec_%d" % os.getpid()
h = subprocess.Popen([str(PX), pipe, "60"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
check(h.stdout.readline().strip() == "READY", "padrec harness not ready")
rc, info = padrec.replay(str(f0), pipe=pipe, quiet=True)
check(rc == 0 and info["sent"] == len(ev0), "replay rc %d sent %d/%d" % (rc, info["sent"], len(ev0)))
time.sleep(0.1)
out, _ = h.communicate("", timeout=30)
frames = [(int(x[1]) / 1e6, (int(x[3], 16),) + tuple(map(int, x[4:]))) for x in (ln.split() for ln in out.splitlines() if ln.startswith("F "))]
t0 = info["t0"]
sched = [(t0 + e[0] / 1000.0, e[1]) for e in ev0]


def at(ts):
    k = -1
    for i, (s, _) in enumerate(sched):
        if s > ts:
            break
        k = i
    return k


win = [fr for fr in frames if t0 <= fr[0] <= info["t_end"]]
bad = []
for k, (ts, got) in enumerate(win):
    i = at(ts)
    j = at(win[k - 1][0]) if k else i
    allowed = {sched[c][1] if c >= 0 else padrec.NEUTRAL for c in range(min(i, j), i + 1)}
    if got not in allowed:
        bad.append((round((ts - t0) * 1000, 1), got))
check(len(win) >= int(ev0[-1][0] / 50) and not bad, "replay: %d frames, %d read a state that is not the recorded one within 1 frame: %s" % (len(win), len(bad), bad[:3]))
drift = abs((info["t_end"] - t0) * 1000.0 - ev0[-1][0])
lates = sorted(info["late_ms"])
p90 = lates[int(0.9 * (len(lates) - 1))] if lates else 0.0
check(drift <= 4.0 and p90 <= 4.0 and info["max_late_ms"] <= 25.0, "replay timing: end drift %.2f ms, p90 late %.2f ms, max late %.2f ms" % (
    drift, p90, info["max_late_ms"]))
check(frames and frames[-1][1] == padrec.NEUTRAL, "pad neutral after the replay")
print("replay: %d events, %d game frames all within 1 frame of the recording, end-to-end drift %.2f ms, p90 late %.2f ms, max late %.2f ms" % (
    info["sent"], len(win), drift, p90, info["max_late_ms"]))

# ---- 5. files ----
H = '{"type": "header", "format": "nioh3-padrec", "version": 1, "source": "enginefix"}'
E = '{"t": %s, "frame": 1, "pad": [0, 0, 0, 0, 0, 0, 0], "state": "field"}'


def load_text(text):
    p = tmp / "f.jsonl"
    p.write_bytes(text.encode("utf-8"))
    return padrec.load(str(p))


def rejects(text):
    try:
        load_text(text)
        return False
    except ValueError:
        return True


hd, ev = load_text(H + "\n\n" + E % 0 + "\n   \n" + E % 5 + "\n")
check(len(ev) == 2 and not hd.get("truncated"), "blank lines skipped")
hd, ev = load_text(H + "\n" + E % 0 + "\n" + E % 5 + "\n" + '{"t": 9, "fra')
check(len(ev) == 2 and hd.get("truncated") is True, "cut last line dropped and flagged")
check(rejects(H + "\n" + '{"t": 9, "fra' + "\n" + E % 10 + "\n"), "garbled line mid-file accepted")
check(rejects(H + "\n" + E % 0 + "\n" + '{"t": 9, "fra' + "\n"), "garbled last line WITH newline accepted (only a cut write may be dropped)")
check(rejects('{"t": 9, "fra'), "a file with only a cut line accepted")
check(rejects(H + "\n[1, 2, 3]\n"), "non-object line accepted")
check(rejects(H + '\n{"frame": 1, "pad": [0, 0, 0, 0, 0, 0, 0]}\n'), "event without a time accepted")
check(rejects(H + '\n{"t": 0, "pad": "A"}\n'), "pad as a string accepted")
check(rejects(H + "\n" + E % 5 + "\n" + E % 4 + "\n"), "time going back accepted")
print("files: blank lines skipped, cut last line dropped, 6 bad files rejected")


# ---- 6. off by default / real Start ----
def start(ini_body):
    d = tmp / ("start_%d" % len(list(tmp.glob("start_*"))))
    d.mkdir()
    ini = d / "Nioh3EngineFix.ini"
    ini.write_text("[Debug]\n" + ini_body + "\n", encoding="utf-8")
    r = subprocess.run([str(HX), "start", str(ini)], capture_output=True, text=True, timeout=60)
    files = sorted(p for p in d.iterdir() if p.name != ini.name)
    return r, files


r, files = start("InputRecord = 0\nVirtualPad = 0")
check(r.returncode == 0 and "DONE" in r.stdout and not files and "InputRecord" not in r.stdout and "RECORDING 0" in r.stdout,
      "InputRecord = 0: files %s, log %s" % (files, r.stdout[-600:]))
r, files0 = start("VirtualPad = 0")
check(not files0 and "InputRecord" not in r.stdout, "key absent: off (files %s)" % files0)
off_bytes = sum(p.stat().st_size for p in files + files0)
r, files = start("InputRecord = 1")
ok = len(files) == 1 and files[0].name.startswith("Nioh3EngineFix-inputrec-") and files[0].suffix == ".jsonl"
check(ok and "InputRecord: recording" in r.stdout and "RECORDING 1" in r.stdout, "InputRecord = 1: files %s log %s" % (files, r.stdout[-600:]))
if ok:
    hd, ev = padrec.load(str(files[0]))
    check(hd.get("source") == "enginefix" and hd.get("mod") == "inrec-test" and len(ev) >= 1, "real Start file: %s %d events" % (hd, len(ev)))
r, files = start("InputRecord = 1\nVirtualPad = 1")
check(not files and "InputRecord: off - VirtualPad = 1" in r.stdout and "RECORDING 0" in r.stdout, "VirtualPad = 1 must not record: %s" % files)
r, files = start("InputRecord = 2")
check(not files and "is not 0 or 1" in r.stdout, "InputRecord = 2 must be off: %s" % files)
ini_txt = (ROOT / "Nioh3EngineFix.ini").read_text(encoding="utf-8")
check("\nInputRecord = 0" in ini_txt, "packaged ini default InputRecord = 0")
check('{"Debug", "InputRecord", "0"}' in (S / "menu_shipped_defaults.h").read_text(encoding="utf-8"), "shipped defaults header")
print("off by default: InputRecord = 0 / absent -> %d files, %d bytes, no log line; = 1 -> one JSONL with header; VirtualPad = 1 -> refused; = 2 -> off" % (
    0, off_bytes))

shutil.rmtree(tmp, ignore_errors=True)
if fails:
    print("FAILED (%d of %d checks):" % (len(fails), counts["checks"]))
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("INPUTREC: ALL PASSED (%d checks)" % counts["checks"])
