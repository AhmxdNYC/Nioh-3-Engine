"""EnemyAI correctness tests (audit M11), run by mod/enemyai/build.bat after the DLL is built.

1. boss_ai_cd_test / group_all_test / group_turn_test: the [BossAI] knobs (boss_ai_cd.h) on fake sites with the real game bytes.
2. tests/ai/*_test.c: the rules of the AI overhaul (ai/*.h), one test per part.
3. countdown_dump_test: the AI fields that [BossAI] reads and writes, on the game images.
4. ai_sites_test.py: its addresses and struct offsets against the decrypted game images, when there are any on this PC.
"""
import concurrent.futures
import glob
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(os.path.dirname(MOD), "common", "tests"))
import game_dumps  # noqa: E402


def cc(src, out, *args):
    subprocess.run([sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-O1", "-Wall", "-Wno-unused-function",
                    "-fms-extensions", *args, os.path.join(HERE, src), "-o", out], check=True)


def one(tmp, path):
    """build and run one C test; it runs in the mod's folder (some read ai/*.h). (good, output)"""
    exe = os.path.join(tmp, os.path.basename(path)[:-2] + ".exe")
    try:
        cc(path, exe, "-UNDEBUG", "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-unused-const-variable", "-Xclang", "-fasync-exceptions")
        r = subprocess.run([exe], capture_output=True, text=True, cwd=MOD, timeout=300)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as e:
        return False, str(e)
    return r.returncode == 0, r.stdout


def c_tests(tmp):
    """the pure / fake-site tests: the [BossAI] knobs (cooldown, attack timer, AI timers, group turns) and the AI overhaul"""
    names = ["boss_ai_cd_test.c", "group_all_test.c", "group_turn_test.c"]
    names += sorted(os.path.relpath(p, HERE) for p in glob.glob(os.path.join(HERE, "ai", "*_test.c")))
    ok = len(names) > 3
    with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 2) as pool:
        for t, (good, out) in zip(names, pool.map(lambda n: one(tmp, n), names)):
            print("%-4s %s" % ("ok" if good else "FAIL", os.path.basename(t)[:-2]) + ("" if good else "\n" + out[-2000:]))
            ok &= good
    return ok


def countdown(tmp):
    """where an enemy keeps his attack role, which "group turns together" writes: read out of every game version there is a dump of"""
    exe = os.path.join(tmp, "countdown_dump_test.exe")
    cc("countdown_dump_test.c", exe, "-Xclang", "-fasync-exceptions")
    return subprocess.run([exe, *map(str, game_dumps.ALL)], timeout=300).returncode == 0


def sites():
    r = subprocess.run([sys.executable, "-I", os.path.join(HERE, "ai_sites_test.py")])
    return r.returncode == 0


def off_means_idle():
    """Shift+U and the Mods page turn the mod on during the game, also when the game started with it off (user 2026-12-31): LiveToggle=1, so
    the loader loads it idle. Its hooks go in at the start as always (never later, in code the game is running) and pass through: the start
    asks the switch right after them. Never LoadWhenOff: that is a load to clean up."""
    with open(os.path.join(MOD, "manifest.ini"), encoding="utf-8") as f:
        keys = [ln.split("=", 1)[0].strip().lower() for ln in f if "=" in ln and ln[:1] not in ";#"]
    with open(os.path.join(MOD, "enemyai.c"), encoding="utf-8") as f:
        start = f.read().split("static DWORD WINAPI EaReadyThread", 1)[1]
    good = "livetoggle" in keys and "loadwhenoff" not in keys
    with open(os.path.join(MOD, "manifest.ini"), encoding="utf-8") as f:
        good &= "DefaultOn=0" in f.read().splitlines()  # off until the player turns it on (user 2027-01-02)
    good &= 0 < start.find("EaApplyOwnIni();") < start.find("if (!lg_on()) EaApplyLive();") < start.find("AiStart();")
    print("%-4s off = loaded and idle" % ("ok" if good else "FAIL"))
    return good


def shortcut_is_known():
    """A [Hotkey] block whose Help is over 200 characters is dropped whole (mod/shared/n3manifest.h), and then Shift+U does nothing: seen on
    2027-01-02, on the day the mod became off by default."""
    sec, n, good = "", 0, True
    with open(os.path.join(MOD, "manifest.ini"), encoding="utf-8") as f:
        for ln in f:
            ln = ln.strip()
            if ln.startswith("["):
                sec = ln.lower()
                n += sec == "[hotkey]"
            elif sec == "[hotkey]" and ln.lower().startswith("help=") and len(ln[5:].strip().encode("utf-8")) > 200:
                print("[Hotkey] Help has %d characters, 200 at most" % len(ln[5:].strip().encode("utf-8")))
                good = False
    good &= n > 0
    print("%-4s the shortcut is known" % ("ok" if good else "FAIL"))
    return good


def main():
    tmp = tempfile.mkdtemp(prefix="n3ea_")
    try:
        a = c_tests(tmp) & countdown(tmp) & sites() & off_means_idle() & shortcut_is_known()
        print("run_enemyai_tests: %s" % ("all ok" if a else "FAILED"))
        return 0 if a else 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
