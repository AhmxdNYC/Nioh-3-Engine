"""rw/tr-fmfeed-160502 proof: FmFeed (frame_meter_game.h) split into 4 helpers.

Glue undone by the rebuild (nothing else):
- FmFeedPlayer(): the body of `if ((wantP || probe) && g_fp[FP_PL].valid) { ... }`; FmFeed keeps the if and calls it.
- FmFeedPlayerKi(): the braced Ki-window block inside it (`{ ... }` -> `FmFeedPlayerKi();`, same statics).
- FmFeedKiPulseLog(pkt, pki, pt74, open, landed): the braced KI PULSE log block inside that; the five locals it reads
  are passed by value as const parameters (const proves the block never wrote them).
- FmFeedBoss(): FmFeed's tail from `int valid[N3T_SLOTS]...` to the end; it is FmFeed's last statement, so its
  `return;` exits end FmFeed exactly as before.
The rebuilt FmFeed must equal base FmFeed token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_fmfeed.py [base-rev, default BASE 13f7e2d9d = the FmKiPressTick split under it on the same branch]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions, tokens  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check also runs on SPLIT (#164400: re-cut at the tip).
BASE = "13f7e2d9d"
SPLIT = "6385194b"

REL = "mod/Nioh3Training/src/frame_meter/frame_meter_game.h"
HELPERS = ["FmFeedKiPulseLog", "FmFeedPlayerKi", "FmFeedPlayer", "FmFeedBoss"]


def body(src, name):
    return func_text(src, name).split("\n")[1:-1]


def rebuild(src):
    def expand(lines):
        out = []
        for l in lines:
            s = l.strip()
            if s == "FmFeedPlayer();":
                out += expand(body(src, "FmFeedPlayer"))
            elif s == "FmFeedPlayerKi();":
                out += ["{"] + expand(body(src, "FmFeedPlayerKi")) + ["}"]
            elif s == "FmFeedKiPulseLog(pkt, pki, pt74, open, landed);":
                out += ["{"] + body(src, "FmFeedKiPulseLog") + ["}"]
            elif s == "FmFeedBoss();":
                out += expand(body(src, "FmFeedBoss"))
            else:
                out.append(l)
        return out
    return "\n".join(expand(func_text(src, "FmFeed").split("\n")))


def rest(src, feed):
    """the file with the helpers dropped and FmFeed replaced by `feed`"""
    lines = src.split("\n")
    spans = {nm: (a, b) for nm, a, b in functions(src)}
    drop = set()
    for nm in HELPERS:
        a, b = spans[nm]
        drop.update(range(a - 1, b))
    a, b = spans["FmFeed"]
    out = []
    for i, l in enumerate(lines):
        if i in drop or a - 1 < i < b:
            continue
        out.append(feed if i == a - 1 else l)
    return "\n".join(out)


def check(src, base_src, quiet=False):
    r = compare("FmFeed rebuilt vs base", func_text(base_src, "FmFeed"), rebuild(src))
    r |= compare("whole file (helpers folded back) vs base", base_src, rest(cached_text(SPLIT, REL), rebuild(cached_text(SPLIT, REL))))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = cached_text(SPLIT, REL)  # re-pinned (#164400): the tip carries the #164251 re-cut; this proof judges its own split commit
for nm in HELPERS:
    assert nm not in base_src, nm
fail = check(new_src, base_src)
# tamper checks: one constant in two different helpers must be caught
for old, new in (("sampleLogs < 400", "sampleLogs < 401"), ("FmCellOf(g_fm_clock), 45", "FmCellOf(g_fm_clock), 46")):
    assert new_src.count(old) == 1, old
    print(f"tamper '{old}' -> '{new}':")
    if check(new_src.replace(old, new), base_src) == 0:
        print("  tamper NOT caught")
        fail = 1
print("FAIL" if fail else "PASS")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(fail, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
