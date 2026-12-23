r"""run_devresetguard_harness.py - DeviceResetGuard offline test (../crash_guards/devresetguard.cpp + .asm, GitHub #215). Not a game test.

    py -I tests/run_devresetguard_harness.py [dump ...]

Builds the harness and checks the guard installs only on the watcher / RenderFrameBegin bytes of a 3.00 game dump, then runs the
patched sites: a failed display reset re-arms the game's own retry, frames with a torn-down device take the frame's
own exits, a later successful reset logs the recovery, and the give-up restores the frame sites.
Must end ALL PASSED.
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _harness import ROOT, run_on_dumps  # noqa: E402

fails = []
# GH #224 (#190421): RfbSwapContext accepts WL's form at 4A5338 = `E8 rel32; 90`. WL must stay a 6-byte Kind::Call with
# callAt 0 (dllmain.cpp pads 1 byte with 90), or the guard is refused on every default install again.
_gen = (ROOT / "src" / "patches_gen.h").read_text(encoding="utf-8")
_wl = re.search(r'\{ "WL", "WL", 0x[0-9A-Fa-f]+, (\d+), orig_WL, "[^"]*", \d+, Kind::Call, nullptr, Target::caveWL, (\d+),', _gen)
if not _wl or _wl.group(1) != "6" or _wl.group(2) != "0":
    fails.append("WL site is no longer a 6-byte call at 4A5338 with callAt 0: update RfbSwapContext's WL form (GH #224)")
run_on_dumps("devresetguard_harness", ["crash_guards/devresetguard.asm", "crash_guards/devresetguard.cpp"], "devresetguardtest",
             skip={"2.02": "the guard is written for the 3.00 code"}, fails=fails)
