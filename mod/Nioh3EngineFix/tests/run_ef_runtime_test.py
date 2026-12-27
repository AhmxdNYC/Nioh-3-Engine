r"""run_ef_runtime_test.py - the log's -prev copy and the one-copy check (src/ef_runtime.cpp), and that dllmain uses both. No game.

    py -I tests/run_ef_runtime_test.py     must end ALL PASSED
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, build_and_run  # noqa: E402

rc = build_and_run("ef_runtime_test", "efrttest")
dm = (ROOT / "src" / "dllmain.cpp").read_text(encoding="utf-8")
# the check comes before anything is looked at or written in the game, and a second copy stops there
at = [dm.find(s) for s in ("    OpenLog(cfg.log != 0);", "if (cfg.enabled && !efrt::ClaimInstance()) return efboot::End::kSecondCopy;",
                           "::efctx::Thread", "effewcores::Apply(",
                           "efgame::Identify();", "bootwait::Run(")]
if -1 in at or at != sorted(at):
    print("FAIL: dllmain.cpp: log, then the one-copy check, then the game (%s)" % at)
    rc = 1
# the start stage: written only by the rules boot_copies_test.cpp runs through (ef_boot_calc.h)
for s in ("if (efboot::SayDone(end, efrt::AnyCopyRuns())) efctx::Stage(N3START_DONE);",
          "if (!said && efboot::SayStarting(efctx::ReadKey(N3CTX_START_STAGE, N3START_NONE))) efctx::Stage(N3START_STARTING);",
          "if (cfg.enabled) efctx::Stage(N3START_STARTING);"):
    if dm.count(s) != 1:
        print("FAIL: dllmain.cpp: a second copy may write the start stage, not found: " + s)
        rc = 1
if dm.count("efctx::Stage(") != 4:  # the three above and DONE after the load-related patches
    print("FAIL: dllmain.cpp: the start stage is written in a place this test does not know")
    rc = 1
# it is said before the next mod is loaded and never after the worker's DONE: the worker's first step and Nioh3Mod_Init, whoever comes first
for s in ("DWORD WINAPI WorkerMain(LPVOID) {\n    SayLoaded();\n    const efboot::End end = Worker();", "    if (g_worker) SayLoaded();\n"):
    if dm.count(s) != 1:
        print("FAIL: dllmain.cpp: that the patches are on their way is not said in time, not found: " + s)
        rc = 1
print("ALL PASSED" if rc == 0 else "FAILED")
sys.exit(rc)
