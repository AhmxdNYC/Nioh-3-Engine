r"""run_fault_test.py - a full disk, a crash at every step of a save operation, and read-only files. Not a game test.

    py -I mod/saves/tests/run_fault_test.py

Works only on a made-up save under mod/saves/build/fault. Rules checked after every failure:
  * every file the save folder held is still there with the same bytes, and nothing half-written is among the game's saves;
  * every saved copy of the library still verifies; a new library or copy is there complete or not at all;
  * after a full disk nothing stays locked: the same operation works once there is room again.
  * after a crash the next start works, then a backup and an import do; a half-made copy is in the library's unfinished folder, whole;
  * a crash in the middle of that clean-up is no different; and an operation of a living process keeps its lock and its copy;
  * a file held open for a moment (virus scanner) at any rename changes nothing; held to the end, the operation gives up after about two
    seconds with a sentence for the player; the title screen left, or the target made by someone else meanwhile, stops it;
  * the same for the lock file when it is removed: only our own goes, and one that cannot go is freed by the next start.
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

# thousands of small flushed writes: on a busy hard disk one run alone takes minutes. SAVES_FAULT_DIR names an empty folder on a faster disk.
OUT = pathlib.Path(os.environ["SAVES_FAULT_DIR"]) / "fault" if os.environ.get("SAVES_FAULT_DIR") else HERE.parent / "build" / "fault"
EXE = OUT / "fault_harness.exe"
bad = []
LOGS = {}  # folder of a case -> what the save code logged in it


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
    LOGS[d.name] = LOGS.get(d.name, []) + [f"{op}: {ln[4:]}" for ln in r.stdout.splitlines() if ln.startswith("log ")]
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
    if out:
        out.append(f"log: {LOGS.get(d.name)}")
    return [f"{op}, {mode} at step {n}: {x}" for x in out]


def seen(d):
    """(renames, milliseconds, the last result is a sentence for the player, ms from the first failure to the last try, to the one before) of the last run in d"""
    w = [ln for ln in LOGS[d.name] if ": renames " in ln][-1].split()
    return int(w[2]), int(w[4]), w[6] == "1", int(w[8].rstrip(",")), int(w[-1])


def held(job):
    """Something has a file open inside what the n-th rename of an operation moves."""
    op, mode, n, before = job
    d = fresh(f"{op}-{mode}-{n}", op)
    ok, _, last = run(op, d, mode, n)
    _, ms, plain, waited, before_last = seen(d)
    out, now = saves_ok(d, before), tree(d / "NIOH3")
    if any("NOTHING HELD" in ln for ln in LOGS[d.name]):
        out.append("nothing was held: nothing was tested")
    if mode == "short":
        if not ok:
            out.append(f"a file held for a moment stops it: {last}")
        if ms < 600:
            out.append(f"it did not wait ({ms} ms)")
    if mode == "long":
        added = op in ("import", "switch") and now != before
        if ok:
            out.append("it says it worked")
        if not plain or not 40 < len(last) <= 110 or ("Your saves are unchanged" in last) == added or added != ("was added" in last):
            out.append(f"not what the player should read (save added: {added}): {last}")
        if waited < 1900 or before_last > 2100:  # it stops at the first try after two seconds, however slow the disk is
            out.append(f"it gave up {waited} ms after the first failure, the try before was at {before_last} ms")
        if op == "bootstrap" and (d / "lib").exists():
            out.append("half a library")
    if (d / "lib" / "operation.lock").exists():
        out.append("the library stays locked")
    if (d / "lib").exists() and not run("verify", d)[0]:
        out.append("a saved copy does not verify")
    if not ok:  # let go: the same works again
        for r in (d / "lib").glob("request-*"):
            shutil.rmtree(r)
        again = run(op, d)
        if not again[0]:
            out.append(f"does not work once the file is free: {again[2]}")
    if out:
        out.append(f"log: {LOGS[d.name]}")
    shutil.rmtree(d, ignore_errors=True)
    return [f"{op}, {mode} hold at rename {n}: {x}" for x in out]


def publishing(op):
    """the number of the rename that publishes: held to the end it is the one the log names"""
    d = fresh(f"which-{op}", op)
    run(op, d)
    for n in range(1, seen(d)[0] + 1):
        d = fresh(f"which-{op}", op)
        run(op, d, "long", n)
        if any("publication" in ln for ln in LOGS[d.name]):
            shutil.rmtree(d)
            return n
        LOGS[d.name] = []
    sys.exit(f"{op}: no publishing rename found")


def held_and_changed(before):
    """While the publishing rename waits, the title screen is left or the target appears: it must not go through afterwards."""
    for op in ("backup", "import", "bootstrap"):
        n = publishing(op)
        for mode, want in (("gate", "Title/save state changed"), ("appear", "")):
            if op == "bootstrap" and mode == "gate":
                continue  # the first library is made in the background, without a title check
            d = fresh(f"{op}-{mode}", op)
            ok, _, last = run(op, d, mode, n)
            now = tree(d / "NIOH3")
            what = f"{op}, {mode} while the publishing rename waits"
            if ok or want not in last or seen(d)[2]:
                bad.append(f"{what}: {ok} {last} {LOGS[d.name]}")
            if now != before:
                bad.append(f"{what}: the save folder changed")
            made = {"backup": d / "lib/slots/New backup", "bootstrap": d / "lib"}.get(op)
            if mode == "gate" and made and made.exists():
                bad.append(f"{what}: published")
            if mode == "appear" and made and (not made.exists() or list(made.iterdir())):
                bad.append(f"{what}: what someone else made was replaced")
            print(f"  {what}: {last}")


def lock_held(before):
    """The lock file is being read when the operation removes it, or is no longer ours."""
    for op in ("backup", "import"):
        for mode in ("lockshort", "locklong", "lockother"):
            d = fresh(f"{op}-{mode}", op)
            ok, _, last = run(op, d, mode)
            log, lock, what = LOGS[d.name], d / "lib" / "operation.lock", f"{op}, {mode}"
            after = next((ln.split("stuck ")[1] for ln in log if ": stuck " in ln), "")
            lines = sum("lock could not be removed" in ln for ln in log)
            if not ok or any("NOTHING HELD" in ln for ln in log):
                bad.append(f"{what}: {ok} {last} {log}")
            bad.extend(f"{what}: {x}" for x in saves_ok(d, before))
            if mode == "lockshort" and (lock.exists() or lines or not after.startswith("0 next 1 ")):
                bad.append(f"{what}: the lock did not go after a moment: {log}")
            if mode == "locklong":
                if not lock.exists() or lines != 1 or not after.startswith("1 next 0 plain 1 ") or "Restart the game to free it" not in after:
                    bad.append(f"{what}: log or text is wrong: {log}")
                if len(after) - len("1 next 0 plain 1 ") > 110:
                    bad.append(f"{what}: the text is too long for the page")
                for r in (d / "lib").glob("request-*"):
                    shutil.rmtree(r)
                bad.extend(f"{what}: {x}" for x in next_start(d))
            if mode == "lockother" and (not lock.exists() or lock.read_bytes() != b"4 1" or not any("left alone" in ln for ln in log)):
                bad.append(f"{what}: someone else's lock was removed")


def clean_up_held():
    """The start of the game while something reads the unfinished copy a crash left: moved after a moment, or left for the next start."""
    for mode in ("short", "long"):
        d = fresh(f"clean-{mode}", "backup")
        steps = run("backup", d)[1]
        d = fresh(f"clean-{mode}", "backup")
        run("backup", d, "kill", steps - 3)
        half = half_made(d)
        ok, _, last = run("bootstrap", d, mode, 2)  # 1 = the lock, 2 = the copy
        moved = {p.name: tree(p) for p in (d / "lib" / "unfinished").iterdir()}
        if not half or not ok or (moved, half_made(d)) != ((half, {}) if mode == "short" else ({}, half)):
            bad.append(f"clean-up, {mode} hold: {ok} {last} {LOGS[d.name]}")
        bad.extend(f"clean-up, {mode} hold: {x}" for x in (next_start(d) if mode == "long" else []))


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
    jobs, holds = [], []
    for op in ("bootstrap", "backup", "import", "switch"):
        d = fresh("count", op)
        ok, steps, last = run(op, d)
        if not ok:
            sys.exit(f"{op}: {last}")
        print(f"  {op}: {steps} steps")
        jobs += [(op, mode, n, before) for mode in ("full", "kill") for n in range(1, steps + 1)]
        holds += [(op, mode, n, before) for mode in ("short", "long") for n in range(1, seen(d)[0] + 1)]
    with concurrent.futures.ThreadPoolExecutor(6) as ex:
        for r in ex.map(one, jobs):
            bad.extend(r)
        for r in ex.map(held, holds):
            bad.extend(r)
    clean_up_dies()
    clean_up_held()
    lock_held(before)
    held_and_changed(before)
    other_process(before)
    read_only(before)
    shutil.rmtree(OUT, ignore_errors=True)
    for b in bad[:40]:
        print("FAIL:", b)
    print(f"FAULT TEST: {len(bad)} FAILED" if bad else f"FAULT TEST: ALL OK ({len(jobs)} full disks and crashes, {len(holds)} held files)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
