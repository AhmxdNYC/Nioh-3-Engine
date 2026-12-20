"""EnemyAI correctness tests (audit M11), run by mod/enemyai/build.bat after the DLL is built.

1. boss_ai_cd_test / group_all_test / group_turn_test: the [BossAI] knobs (boss_ai_cd.h) on fake sites with the real game bytes.
(2.0.28: aggro_ini_test is gone with Training's boss aggro, which is Training's own code again.)
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(HERE)


def cc(src, out, *args):
    subprocess.run([sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-O1", "-Wall", "-Wno-unused-function",
                    "-fms-extensions", *args, os.path.join(HERE, src), "-o", out], check=True)


def c_tests(tmp):
    """the pure / fake-site tests of the [BossAI] knobs (boss_ai_cd.h): cooldown, attack timer, AI timers, group turns"""
    ok = True
    for t in ("boss_ai_cd_test", "group_all_test", "group_turn_test"):
        exe = os.path.join(tmp, t + ".exe")
        cc(t + ".c", exe, "-Xclang", "-fasync-exceptions")
        r = subprocess.run([exe], capture_output=True, text=True)
        good = r.returncode == 0
        print("%-4s %s" % ("ok" if good else "FAIL", t) + ("" if good else "\n" + r.stdout[-2000:]))
        ok &= good
    return ok


def main():
    tmp = tempfile.mkdtemp(prefix="n3ea_")
    try:
        a = c_tests(tmp)
        print("run_enemyai_tests: %s" % ("all ok" if a else "FAILED"))
        return 0 if a else 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
