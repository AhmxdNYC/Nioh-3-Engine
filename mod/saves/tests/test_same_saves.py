r"""test_same_saves.py - our save code does to a save what Engine Fix's did. Offline, on a MADE-UP save in a temp folder.

    py -I tests/test_same_saves.py              compare with same_saves.json
    py -I tests/test_same_saves.py --record     write same_saves.json: only for a wanted change of what is written, say so in the commit

compare_driver.cpp runs the save code on a made-up save: first start, backup, import, switch, refusals, cancels, a damaged copy. Its
log and every file it leaves (names and content, with times, ids and addresses blanked) equal same_saves.json, which was recorded
with Engine Fix's own save code before that code was removed. The original profile must be unchanged, and no backup may be lost."""
import hashlib
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
OURS = HERE.parent
REPO = OURS.parent.parent
WANT = HERE / "same_saves.json"
sys.path.insert(0, str(HERE))
from run_savelib_harness import ACCOUNT, make_fixture  # noqa: E402

BLANK = [(re.compile(p), r) for p, r in (
    (r"[A-Za-z]:(?:[\\/]+[^\\/\"\n]+)*?[\\/]+(?=n3saves(?:cmp|test))", "TEMP/"),  # the PC's own temp folder never gets into same_saves.json
    (r"Backup-\d{8}-\d{6}-\d+", "Backup-TIME"), (r"\b(live|bk)-\d+(-\d+)+\b", r"\1-ID"), (r"\b(live|live-incoming)-[0-9a-f]{32}\b", r"\1-ID"), (r"n3saves(cmp|test)[\w-]*", "WORK"),
    (r"(top|\+30|\+38|\+40|\+58|holder|app|S)=[0-9A-Fa-f]{6,16}", r"\1=ADDR"), (r"\b1[789]\d{8}(\.\d+)?\b", "UNIXTIME"),
    # one refusal, two texts: the title was left before or during the worker's one-second look (which one depends on the PC's load)
    (r"Title/save state changed|Title changed during 1-second admission", "TITLE LEFT"),
    (r"\d{4}-\d\d-\d\d[T ]\d\d:\d\d:\d\d[.\dZ+:]*", "DATE"))]
# the log's timing lines: how often the title was looked at is not the same twice
NOISE = ("SaveFilesGate:", "LiveTitleWatch:", "SaveFilesAction:")


def blank(s):
    for p, r in BLANK:
        s = p.sub(r, s)
    return s


def build(src, exe):
    setup = REPO / "tools" / "msvc" / "setup_x64.bat"
    pre = 'call "%s" >nul && ' % setup if setup.exists() else ""
    obj = exe.parent / (exe.stem + "_obj")
    obj.mkdir()
    cmd = pre + ('cl /nologo /O2 /MT /EHsc /std:c++17 /W3 /DUNICODE /D_UNICODE "/DSAVES_CPP=\\"%s\\"" "%s" "%s" "%s" "%s" /Fo"%s\\\\" /Fe"%s" '
                 '/link kernel32.lib user32.lib shell32.lib bcrypt.lib') % (
        (src / "savefiles.cpp").as_posix(), HERE / "compare_driver.cpp", src / "savelib.cpp", src / "savecrypt.cpp", src / "savetree.cpp", obj, exe)
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode:
        sys.exit("compile failed (%s)\n%s" % (src.name, r.stdout[-4000:] + r.stderr[-2000:]))


def tree(work):
    out = {}
    for p in sorted(work.rglob("*")):
        if p.is_file():
            data = p.read_bytes()
            if p.suffix in (".json", ".txt") or p.name.startswith("cancel-"):
                data = blank(data.decode("utf-8", "replace")).encode()
            out.setdefault(blank(p.relative_to(work).as_posix()), []).append(hashlib.sha256(data).hexdigest())
    return {k: sorted(v) for k, v in out.items()}


def main():
    bad = []
    tmp = pathlib.Path(tempfile.mkdtemp(prefix="n3savestest-"))
    try:
        fixture = tmp / "fixture"
        make_fixture(fixture)
        before = tree(fixture)
        exe = tmp / "run.exe"
        build(OURS, exe)
        work = tmp / "n3savescmp"
        root = work / "KoeiTecmo" / "NIOH3"
        shutil.copytree(fixture, root)
        r = subprocess.run([str(exe), str(work)], capture_output=True, text=True, timeout=600)
        if r.returncode:
            sys.exit("run failed (%d)\n%s" % (r.returncode, r.stdout[-3000:]))
        log = [ln for ln in blank(r.stdout).splitlines() if not ln.startswith(NOISE)]
        files = tree(work)
        for f, h in before.items():  # the player's own files: as they were
            if files.get("KoeiTecmo/NIOH3/" + f) != h:
                bad.append("%s was changed" % f)
        slots = sorted(p.name for p in (work / "Nioh3SaveManager" / "library" / "slots").iterdir())
        if len(slots) != 3 or "Before the switch" not in slots or "My current save" not in slots:
            bad.append("the copies are %s" % slots)
        profiles = sorted(p.name for p in (root / "Savedata" / str(ACCOUNT)).glob("SAVEDATA*"))
        if profiles != ["SAVEDATA00", "SAVEDATA01", "SAVEDATA02"]:  # two imports, none from the four refused ones
            bad.append("the profiles are %s" % profiles)
        if "--record" in sys.argv and not bad:
            WANT.write_bytes((json.dumps({"log": log, "files": files}, indent=1) + "\n").encode())
        want = json.loads(WANT.read_text(encoding="utf-8"))
        for i in range(max(len(want["log"]), len(log))):
            a, b = (want["log"][i] if i < len(want["log"]) else "-"), (log[i] if i < len(log) else "-")
            if a != b:
                bad.append("log line %d\n   recorded: %s\n   now:      %s" % (i + 1, a, b))
        bad += ["file %s: recorded %s now %s" % (k, want["files"].get(k), files.get(k)) for k in sorted(set(want["files"]) | set(files)) if want["files"].get(k) != files.get(k)]
        if "-v" in sys.argv or bad:
            print("\n".join(log))
        print("%d files, %d log lines" % (sum(map(len, files.values())), len(log)))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for b in bad:
        print("FAIL", b)
    print("test_same_saves: " + ("FAILED" if bad else "PASS (the same as Engine Fix's code did)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
