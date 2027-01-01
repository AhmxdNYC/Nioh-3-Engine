r"""test_forge_library.py - a named save made by Mod Forge works in the game's own Saves page. Offline, on a MADE-UP save in a temp folder.

    py -I tests/test_forge_library.py

Mod Forge (launcher/forge-core, C#) and the game's page (savelib.cpp) share one library. Here the real code of both takes turns on one:
Mod Forge keeps a save, without a library and in one the game made; the game's code then verifies it and imports it beside the live one."""
import hashlib
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
import run_savelib_harness as harness  # noqa: E402

KEPT = "Kept by Forge"


def run(*cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=600)
    print((r.stdout + r.stderr).rstrip())
    return r.returncode == 0


def files(root):
    return {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in root.rglob("*") if p.is_file()}


def main():
    shutil.rmtree(harness.OUT, ignore_errors=True)
    harness.OUT.mkdir(parents=True)
    harness.build()
    game = harness.OUT / "savelib_harness.exe"
    work = pathlib.Path(tempfile.mkdtemp(prefix="n3savesforge"))
    bad = []

    def check(ok, what):
        print(("PASS " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what)
    try:
        tool = work / "forge"
        if not run("dotnet", "build", REPO / "launcher" / "forge-core-tests", "-v", "quiet", "--nologo", "--disable-build-servers", "-o", tool):
            sys.exit("Mod Forge's core did not build")
        forge = ("dotnet", tool / "ForgeCoreTests.dll", "--named-save")
        for first in ("Mod Forge", "the game"):
            root, library = work / first / "NIOH3", work / first / "Manager" / "library"
            harness.make_fixture(root)
            live, account = files(root / "Savedata"), str(harness.ACCOUNT)
            if first == "the game":
                check(run(game, "--library", root, library, "My current save"), "the game makes the library")
            check(run(*forge, root, library, "-"), "Mod Forge keeps a save in the library of " + first)
            check(files(root / "Savedata") == live, "the live save is unchanged")
            check(run(game, "--library", root, library, KEPT, KEPT), "the game takes it: checked, and imported as a new character")
            now = files(root / "Savedata")
            check({k: now.get(k) for k in live} == live and account + "/SAVEDATA01/SAVEDATA.BIN" in now, "beside the one that was there")
            check(run(*forge, root, library, "Second run"), "Mod Forge starts a new save")
            check(list(files(root / "Savedata")) == [account + "/SYSTEMSAVEDATA00/SAVEDATA.BIN"], "only the settings are left")
            # the name the current save got: the newest slot that was not there
            kept = [p.name for p in (library / "slots").iterdir() if p.name not in (KEPT, "My current save") or first == "Mod Forge" and p.name != KEPT]
            check(len(kept) == 1 and run(game, "--library", root, library, kept[0]), "the old one is a named save the game can use")
            check(files(library / "slots" / kept[0] / "data" / "Savedata") == now, "with every file of it")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FORGE LIBRARY: " + ("FAILED" if bad else "ALL OK"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
