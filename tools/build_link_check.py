r"""build_link_check.py - a mod with a link nobody declared, or a link to another mod that the owner has not approved, does not build.

    py -I tools\build_link_check.py mod\weather

Every build.bat calls it through mod/shared/link_check.bat before it compiles (tools/gen_build_calls.py puts that line in and reports a
build.bat without it). The verdict and the words are those of the commit check: the engine of tools/arch reads the whole tree, because a
link has two ends. The build stops only for what is wrong with this mod or in code all mods share. There is no switch to leave it out,
and whatever keeps it from checking stops the build too. Exit: 0 no such link, 1 refused, 70 nothing was checked.

Two things are kept in build/link_check, both only as long as the code of the check is the same:
  verdict.json  the answer for exactly these files (every path, time and size under mod/): the second mod of a run asks nothing again,
                and builds that start together wait for the first one's answer
  read.pickle   what was read out of each single text, so after an edit only the changed files are read again
"""
import functools
import gc
import hashlib
import io
import json
import os
import pickle
import sys
import time
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KEEP = ROOT / "build" / "link_check"
CODE = ("tools/build_link_check.py", "tools/arch/arch.py", "tools/fastrel/fastrel.py", "tools/fastrel/tests/test_links.py",
        "tools/fastrel/tests/test_isolation.py", "mod/shared/clinc.py")
sys.path.insert(0, str(ROOT / "tools" / "arch"))


def code_id():
    """changes with the check itself"""
    h = hashlib.sha256(sys.version.encode())
    for p in [ROOT / f for f in CODE] + sorted((ROOT / "tools/arch/archlib").glob("*.py")):
        h.update(p.read_bytes())
    return h.hexdigest()


def state(code):
    """changes with any file the engine reads"""
    from archlib.tree import Repo
    return hashlib.sha256(json.dumps([code, sorted(Repo(ROOT).look().items())]).encode()).hexdigest()


def put(name, data):
    KEEP.mkdir(parents=True, exist_ok=True)
    t = KEEP / f"{name}.{os.getpid()}"
    t.write_bytes(data)
    try:
        os.replace(t, KEEP / name)
    except OSError:  # another build reads it right now: that one's answer stands
        t.unlink()


def known(key):
    try:
        v = json.loads((KEEP / "verdict.json").read_text(encoding="utf-8"))
        return v["verdict"] if v["state"] == key else None
    except (OSError, ValueError, KeyError, TypeError):
        return None


class OneScan:
    """builds that start together: one reads the tree, the others wait for it. Windows lets go of the lock when a process ends."""

    def __enter__(self):
        KEEP.mkdir(parents=True, exist_ok=True)
        self.f = open(KEEP / "lock", "a+b")
        end = time.time() + 60
        while os.name == "nt" and time.time() < end:  # after that it reads the tree itself: slower, never skipped
            import msvcrt
            try:
                self.f.seek(0)
                msvcrt.locking(self.f.fileno(), msvcrt.LK_NBLCK, 1)
                return self
            except OSError:
                time.sleep(0.05)
        return self

    def __exit__(self, *_):
        self.f.close()


def scan(code):
    """what is wrong in the whole tree, by the engine of the commit check"""
    from archlib import modlinks, report
    from archlib.engine import Engine
    from archlib.tree import GitError
    eng, texts, used = Engine(ROOT), {}, {}
    # the guard's own functions of one text (its lru_cache marks them) and the engine's Unit are the same for the same text, always.
    # Not kept: whatever looks at two files
    pure = [n for n, f in vars(eng.tl).items() if hasattr(f, "cache_info")]
    try:
        with open(KEEP / "read.pickle", "rb") as f:
            u = pickle.Unpickler(f)
            u.persistent_load = lambda _: eng.tl
            got = u.load() if u.load() == code else None
        if got:
            eng.units, eng.repo._disk, texts = got
    except Exception:  # none, or half of one: everything is read again
        pass

    def remembered(n):
        fn, memo, now = getattr(eng.tl, n), texts.get(n, {}), used.setdefault(n, {})

        @functools.wraps(fn)
        def ask(text):
            if text not in now:
                now[text] = memo[text] if text in memo else fn(text)
            return now[text]
        return ask
    for n in pure:
        setattr(eng.tl, n, remembered(n))
    before = len(eng.units) or -1000
    try:
        cur = eng.worktree()
    except GitError:  # a source folder without git
        cur = eng.worktree(sorted(eng.repo.look()))
    if len(eng.units) - before > 40:  # writing it takes longer than reading a few files again next time
        now = {c[2] for c in eng.repo._disk.values()}
        eng.units = {t: x for t, x in eng.units.items() if t in now}
        b = io.BytesIO()
        p = pickle.Pickler(b, 5)
        p.persistent_id = lambda o: "guard" if isinstance(o, types.ModuleType) else None
        p.dump(code)
        p.dump((eng.units, eng.repo._disk, used))
        put("read.pickle", b.getvalue())
    folders = {k: m["folder"] for k, m in cur.modules.items()}
    out = []
    for x in cur.problems():
        if x.get("gone"):  # an entry whose link is gone: the commit check asks for its removal, building meanwhile is fine
            continue
        by_file = next((d for d in sorted(folders.values(), key=len, reverse=True) if x["file"].startswith(d + "/")), "")
        out.append(dict(folder=folders.get(x["from"]) or by_file, text=report.message(x), ask=report.stop([x], cur)))
    return dict(folders=sorted(folders.values()), problems=out, mods=modlinks.summary(cur))


def verdict():
    code = code_id()
    key = state(code)
    v = known(key)
    if v:
        return v
    with OneScan():
        key = state(code)
        v = known(key)
        if v is None:
            v = scan(code)
            if state(code) == key:  # a file saved meanwhile: this answer is for no known state
                put("verdict.json", json.dumps(dict(state=key, verdict=v)).encode())
    return v


def main(argv):
    if len(argv) != 1:
        print(__doc__)
        return 70
    t0 = time.time()
    folder = Path(argv[0]).resolve().relative_to(ROOT).as_posix()
    v = verdict()
    if folder not in v["folders"]:
        print(f"link check: {folder} is no module of this repo (a module is mod/<name>/build.bat or mod/tools/<name>/build.bat)")
        return 70
    bad = [x for x in v["problems"] if x["folder"] in (folder, "")]
    if not bad:
        print(f"link check: {folder} has no undeclared or blocked link ({time.time() - t0:.1f} s)")
        print("link check: " + v["mods"])
        return 0
    lines = list(dict.fromkeys(ln for x in bad for ln in x["ask"]))
    last = [ln for ln in lines if ln.startswith("  Taking")]
    print("\n".join([ln for ln in lines if ln not in last] + last + ["  " + x["text"] for x in bad] + [v["mods"]]))
    print(f"ERROR: {folder} has a link that breaks a rule, build refused. The Fix: part of each line says what to do.")
    return 1


if __name__ == "__main__":
    gc.disable()  # a short program with many small objects: a third of its time
    try:
        code = main(sys.argv[1:])
    except Exception:
        import traceback
        traceback.print_exc()
        print("ERROR: the link check crashed, so nothing was checked. Build refused. Repair what the error above names.")
        code = 70
    sys.stdout.flush()
    os._exit(code)  # the texts of the whole repo need no tidying up
