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
# ef.boot: written only by the rules boot_copies_test.cpp runs through (ef_boot_calc.h)
for s in ("if (efboot::SayDone(end, efrt::AnyCopyRuns())) efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_DONE);",
          "if (first) efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_STARTING);", "else if (first) efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_DONE);",
          "if (cfg.enabled) efctx::Set(N3CTX_EF_BOOT, N3EF_BOOT_STARTING);"):
    if dm.count(s) != 1:
        print("FAIL: dllmain.cpp: a second copy may write ef.boot, not found: " + s)
        rc = 1
if dm.count("efctx::Set(N3CTX_EF_BOOT") != 5:  # the four above and DONE after the load-related patches
    print("FAIL: dllmain.cpp: ef.boot is written in a place this test does not know")
    rc = 1
print("ALL PASSED" if rc == 0 else "FAILED")
sys.exit(rc)
