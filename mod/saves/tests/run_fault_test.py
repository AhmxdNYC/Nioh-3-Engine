r"""run_fault_test.py - a full disk, a crash at every step of a save operation, and read-only files. Not a game test.

    py -I mod/saves/tests/run_fault_test.py

Works only on a made-up save under mod/saves/build/fault. Rules checked after every failure:
  * every file the save folder held is still there with the same bytes, and nothing half-written is among the game's saves;
  * every saved copy of the library still verifies; a new library or copy is there complete or not at all;
  * after a full disk nothing stays locked: the same operation works once there is room again.
  * after a crash the next start works, then a backup and an import do; a half-made copy is in the library's unfinished folder, whole;
  * a crash in the middle of that clean-up is no different; and an operation of a living process keeps its lock and its copy.
"""
import concurrent.futures
import hashlib
import os
import pathlib
import shutil
import stat
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import run_savelib_harness as made_up  # noqa: E402

OUT = HERE.parent / "build" / "fault"
EXE = OUT / "fault_harness.exe"
bad = []


def build():
    setup = made_up.REPO / "tools" / "msvc" / "setup_x64.bat"
    pre = f'call "{setup}" >nul && ' if setup.exists() else ""
    cmd = pre + (f'cl /nologo /O2 /MT /EHsc /std:c++17 /W3 /permissive- /DUNICODE /D_UNICODE "{HERE / "fault_harness.cpp"}" '
                 f'/Fo"{OUT}\\\\" /Fe"{EXE}" /link kernel32.lib bcrypt.lib shell32.lib')
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode:
        sys.exit("compile failed\n" + r.stdout[-4000:] + r.stderr[-1000:])


def tree(root):
    return {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(root.rglob("*")) if p.is_file()}


def run(op, d, mode="none", n=0):
    r = subprocess.run([str(EXE), op, str(d / "lib"), str(d / "NIOH3"), mode, str(n)], capture_output=True, text=True, errors="replace",
                       stdin=subprocess.DEVNULL, timeout=120)
    if r.returncode == 77:
        return None, 0, "killed"
    said = [ln for ln in r.stdout.splitlines() if not ln.startswith("log ")]
    if r.returncode or not said or not said[0].startswith("steps "):
        return False, 0, f"exit {r.returncode}: {r.stdout}{r.stderr}"
    _, steps, _, ok, *last = said[0].split(" ", 4)
    return ok == "1", int(steps), "".join(last).strip()


def fresh(name, op):
    d = OUT / name
    shutil.rmtree(d, ignore_errors=True)
    shutil.copytree(OUT / "start" / "NIOH3", d / "NIOH3")
    if op != "bootstrap":
        shutil.copytree(OUT / "start" / "lib", d / "lib")
    return d


def saves_ok(d, before):
    """The save folder: what was there is untouched; anything new is one complete profile."""
    now, out = tree(d / "NIOH3"), []
    if any(now.get(k) != v for k, v in before.items()):
        out.append("A FILE OF THE SAVE FOLDER CHANGED")
    new = sorted(set(now) - set(before))
    if new:
        folder = new[0].rsplit("/", 1)[0]
        if new != [folder + "/BACKUP.BIN", folder + "/SAVEDATA.BIN"] or now[new[0]] != now[new[1]] or \
           (d / "NIOH3" / new[0]).stat().st_size != made_up.HDR + made_up.BODY:
            out.append(f"half-written files in the save folder: {new}")
    return out


def half_made(d):
    """name without the dot -> its files, of every unfinished copy still among the saved ones"""
    slots = d / "lib" / "slots"
    return {p.name[1:]: tree(p) for p in (slots.iterdir() if slots.exists() else ()) if p.name.startswith(".")}


def next_start(d):
    """After a crash: the start of the game cleans up, and everything works again."""
    out, half, before = [], half_made(d), tree(d / "NIOH3")
    ok, _, last = run("bootstrap", d)
    if not ok:
        return [f"the next start fails: {last}"]
    if (d / "lib" / "operation.lock").exists():
        out.append("the dead lock is still there after the next start")
    if half_made(d):
        out.append("the unfinished copy is still among the saves")
    for name, files in half.items():
        if tree(d / "lib" / "unfinished" / name) != files:
            out.append("the unfinished copy did not arrive whole in the unfinished folder")
    if tree(d / "NIOH3") != before:
        out.append("THE CLEAN-UP CHANGED THE SAVE FOLDER")
    shutil.rmtree(d / "lib" / "slots" / "New backup", ignore_errors=True)
    for r in (d / "lib").glob("request-*"):
        shutil.rmtree(r)  # the harness uses the same request name again; the game never does
    for op in ("backup", "import"):
        ok, _, last = run(op, d)
        if not ok:
            out.append(f"{op} does not work after the next start: {last}")
    if not run("verify", d)[0]:
        out.append("a saved copy does not verify after the next start")
    return out


def one(job):
    op, mode, n, before = job
    d = fresh(f"{op}-{mode}-{n}", op)
    ok, _, last = run(op, d, mode, n)
    out = saves_ok(d, before)
    if mode == "kill" and ok is not None:
        out.append(f"the process did not die: {last}")
    if mode == "full" and ok is False and last.startswith("exit"):
        out.append(last)
    if (d / "lib").exists():
        if not run("verify", d)[0]:
            out.append("a saved copy does not verify")
        if op == "bootstrap" and not (d / "lib" / "bootstrap.json").exists():
            out.append("half a library")
    if mode == "kill":
        out += next_start(d)
    if mode == "full":
        if (d / "lib" / "operation.lock").exists():
            out.append("still locked after a full disk")
        if op == "backup" and not ok or op == "bootstrap" and not (d / "lib").exists():
            again = run(op, d)
            if not again[0]:
                out.append(f"does not work once there is room again: {again[2]}")
    shutil.rmtree(d, ignore_errors=True)
    return [f"{op}, {mode} at step {n}: {x}" for x in out]


def clean_up_dies():
    """The clean-up itself is killed at each of its steps: the start after that finishes it."""
    d = OUT / "broken"
    shutil.copytree(fresh("dying", "backup"), d)
    steps = run("backup", OUT / "dying")[1]
    run("backup", d, "kill", steps - 3)  # a half-made copy and a lock
    if not half_made(d) or not (d / "lib" / "operation.lock").exists():
        bad.append("no half-made copy and lock to clean up")
        return
    n = 0
    while True:
        n += 1
        e = OUT / f"dying-{n}"
        shutil.copytree(d, e)
        before, half = tree(e / "NIOH3"), half_made(e)
        ok, _, last = run("bootstrap", e, "kill", n)
        if ok is not None:
            break  # past its last step
        bad.extend(f"clean-up killed at step {n}: {x}" for x in saves_ok(e, before) + next_start(e))
        found = [tree(p) for p in (e / "lib" / "unfinished").iterdir()]
        if list(half.values()) != found:
            bad.append(f"clean-up killed at step {n}: the unfinished copy is lost or changed")
        shutil.rmtree(e)
    if not ok or n < 5:
        bad.append(f"clean-up: {n - 1} steps, then: {last}")
    print(f"  clean-up: killed at each of its {n - 1} steps")


def other_process(before):
    """A living second process has the lock: nothing of it is touched. A lock is taken over only when its owner is certainly gone."""
    d = fresh("other", "backup")
    lock, stage = d / "lib" / "operation.lock", d / "lib" / "slots" / ".stage-live"
    p = subprocess.Popen([str(EXE), "hold", str(d / "lib"), str(d / "NIOH3"), "none", "0"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    p.stdout.readline()
    mine = lock.read_bytes()
    stage.mkdir()
    (stage / "part.bin").write_bytes(b"half")
    for op, want in (("bootstrap", True), ("backup", False), ("import", False)):
        ok, _, last = run(op, d)
        if ok != want or not want and "locked" not in last:
            bad.append(f"{op} while another process works: {ok} {last}")
        if lock.read_bytes() != mine or not (stage / "part.bin").exists():
            bad.append(f"{op} took the lock or the copy of a living process")
    if tree(d / "NIOH3") != before:
        bad.append("the save folder changed while another process worked")
    shutil.rmtree(d / "lib" / "request-t1")
    p.kill()
    p.wait()
    if not lock.exists():
        bad.append("the killed process left no lock: nothing was tested")
    bad.extend("after the other process died: " + x for x in next_start(d))
    # locks as written by hand: this test's own process lives, a finished one does not
    gone = subprocess.Popen(["cmd", "/c", "exit"])
    gone.wait()
    pid, _, start = mine.decode().partition(" ")
    if not (pid.isdigit() and start.isdigit()):
        bad.append(f"the lock does not say whose it is: {mine}")
    me = os.getpid()
    for text, taken, what in ((f"{me} 1", True, "its number now belongs to another process"), (f"{me}", False, "an old lock of a living process"),
                              (f"{gone.pid} {start}", True, "a finished process"), (f"{gone.pid}", True, "an old lock of a finished process"),
                              ("", False, "an empty lock"), ("nonsense", False, "an unreadable lock")):
        lock.write_text(text)
        shutil.rmtree(d / "lib" / "slots" / "New backup", ignore_errors=True)
        ok, _, last = run("backup", d)
        if ok != taken or lock.exists() == taken:
            bad.append(f"{what}: {'not taken over' if taken else 'taken over'}: {last}")
        lock.unlink(missing_ok=True)


def deny(path, on):
    who = os.environ["USERNAME"]
    r = subprocess.run(["icacls", str(path), *(["/deny", f"{who}:(OI)(CI)(WD,AD)"] if on else ["/remove:d", who])], capture_output=True, text=True, stdin=subprocess.DEVNULL)
    if r.returncode:
        bad.append(f"icacls failed: {r.stdout}{r.stderr}")


def read_only(before):
    d = fresh("readonly", "import")
    files = [p for p in (d / "NIOH3").rglob("*.BIN")]
    for p in files:
        p.chmod(stat.S_IREAD)
    for op in ("backup", "import"):
        ok, _, last = run(op, d)
        if not ok:
            bad.append(f"read-only save files: {op} refused: {last}")
    bad.extend("read-only save files: " + x for x in saves_ok(d, before))
    if any(p.stat().st_mode & stat.S_IWRITE for p in files):
        bad.append("a read-only save file became writable")
    if not run("verify", d)[0]:
        bad.append("read-only save files: a saved copy does not verify")
    for p in d.rglob("*"):
        p.chmod(stat.S_IWRITE)
    for where, op in (("NIOH3/Savedata", "import"), ("lib", "import"), ("lib", "backup")):
        d = fresh("denied", op)
        lib = tree(d / "lib")
        deny(d / where, True)
        ok, _, last = run(op, d)
        deny(d / where, False)
        if ok:
            bad.append(f"{op} says it worked with {where} read-only")
        if tree(d / "NIOH3") != before:
            bad.append(f"{op} with {where} read-only changed the save folder")
        if where == "lib" and tree(d / "lib") != lib:
            bad.append(f"{op} with the library read-only changed the library")
        if (d / "lib" / "operation.lock").exists():
            bad.append(f"{op} with {where} read-only leaves the library locked")
        print(f"  {op}, {where} read-only: {last[:90]}")


def main():
    shutil.rmtree(OUT, ignore_errors=True)
    OUT.mkdir(parents=True)
    build()
    start = OUT / "start"
    made_up.make_fixture(start / "NIOH3")
    before = tree(start / "NIOH3")
    ok, _, last = run("bootstrap", start)
    if not ok:
        sys.exit("bootstrap: " + last)
    ok, _, last = run("backup", start)  # the copy "switch" switches to
    if not ok:
        sys.exit("backup: " + last)
    (start / "lib" / "slots" / "New backup").rename(start / "lib" / "slots" / "Full backup")
    jobs = []
    for op in ("bootstrap", "backup", "import", "switch"):
        d = fresh("count", op)
        ok, steps, last = run(op, d)
        if not ok:
            sys.exit(f"{op}: {last}")
        print(f"  {op}: {steps} steps")
        jobs += [(op, mode, n, before) for mode in ("full", "kill") for n in range(1, steps + 1)]
    with concurrent.futures.ThreadPoolExecutor(6) as ex:
        for r in ex.map(one, jobs):
            bad.extend(r)
    clean_up_dies()
    other_process(before)
    read_only(before)
    shutil.rmtree(OUT, ignore_errors=True)
    for b in bad[:40]:
        print("FAIL:", b)
    print(f"FAULT TEST: {len(bad)} FAILED" if bad else f"FAULT TEST: ALL OK ({len(jobs)} full disks and crashes)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
