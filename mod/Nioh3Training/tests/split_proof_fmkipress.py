"""rw/tr-fmkipress-160502 proof: FmKiPressTick (frame_meter_game.h) split into 5 helpers.

Glue undone by the rebuild (nothing else):
- FmKpInstallAll(): the 8 install lines, called where they stood.
- FmKpPressLog(t74, pool, stored, ki, end80, &lines, &told): the `if (ok) { ... }` body. It owns the statics
  `run` and `seen` (only that block used them; same names, one instance each) and the locals `seq, from, open`
  (only that block used them), so FmKiPressTick's first lines lost those declarations.
- FmKpBuffLog / FmKpFlagLog / FmKpXLog: the three braced `{ static uint32_t xseen; ... }` blocks.
- lines/told stay FmKiPressTick statics; each log helper opens with `int lines = *linesIO, told = *toldIO;` and ends
  with `*linesIO = lines; *toldIO = told;` (no return inside any helper, so the copy-back always runs).
The rebuilt FmKiPressTick must equal base token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_fmkipress.py [base-rev, default BASE c03ea13ef = rewrite/untangle c03ea13e]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, cached_text, compare, func_text, functions  # noqa: E402
# Pinned (#161198): BASE is the fixed pre-split revision. Later splits in the same file change the rest of it, so
# the rest-of-file check compares the file at this split's own commit SPLIT; the function check also runs on SPLIT (#164400: re-cut at the tip).
BASE = "c03ea13ef"
SPLIT = "13f7e2d9"

REL = "mod/Nioh3Training/src/frame_meter/frame_meter_game.h"
HELPERS = ["FmKpInstallAll", "FmKpPressLog", "FmKpBuffLog", "FmKpFlagLog", "FmKpXLog"]
IO_IN, IO_OUT = "int lines = *linesIO, told = *toldIO;", "*linesIO = lines; *toldIO = told;"
NOTE = "/* FmKiPressTick phases (#160502 split; same statements, same order). lines/told: FmKiPressTick's statics, copied in and back. */"


def rebuild(new_src):
    def body(name):
        b = func_text(new_src, name).split("\n")[1:-1]
        return [l for l in b if l.strip() not in (IO_IN, IO_OUT)]

    out = []
    for l in func_text(new_src, "FmKiPressTick").split("\n"):
        s = l.strip()
        if s == "static int lines, told;":
            out.append("    static KpRun run; static int lines, told; static uint32_t seen;")
        elif s == "uint64_t st = 0;":
            out.append("    uint64_t st = 0; uint32_t seq, from; int open;")
        elif s == "FmKpInstallAll();":
            out += body("FmKpInstallAll")
        elif s.startswith("if (ok) FmKpPressLog("):
            b = body("FmKpPressLog")
            assert b[0].strip() == "static KpRun run; static uint32_t seen;" and b[1].strip() == "uint32_t seq, from; int open;"
            out += ["    if (ok) {"] + b[2:] + ["    }"]
        elif s.startswith(("FmKpBuffLog(", "FmKpFlagLog(", "FmKpXLog(")):
            out += ["    {"] + body(s.split("(")[0]) + ["    }"]
        else:
            out.append(l)
    return "\n".join(out)


def rest(src, drop):
    lines = src.split("\n")
    keep = [True] * len(lines)
    for nm, a, b in functions(src):
        if nm in drop:
            for i in range(a - 1, b):
                keep[i] = False
    return "\n".join(l for l, k in zip(lines, keep) if k and l != NOTE)


def check(new_src, base_src):
    r = compare("FmKiPressTick rebuilt vs base", func_text(base_src, "FmKiPressTick"), rebuild(new_src))
    r |= compare("rest of frame_meter_game.h", rest(base_src, ["FmKiPressTick"]), rest(cached_text(SPLIT, REL), HELPERS + ["FmKiPressTick"]))
    return r


if __name__ == "__main__":
    rev = sys.argv[1] if len(sys.argv) > 1 else BASE
    base_src = base_text(rev, REL)
    new_src = cached_text(SPLIT, REL)  # re-pinned (#164400): the tip carries the #164251 re-cut; this proof judges its own split commit
    bad = check(new_src, base_src)
    print("-- tamper checks (must DIFFER):")
    t1 = check(new_src.replace('Log("KIPRESS cap 160"); } break; }\n        lines++;\n        if (ev', 'Log("KIPRESS cap 160"); } break; }\n        lines += 2;\n        if (ev', 1), base_src)
    t2 = check(new_src.replace("if (bseq - bfrom > 8) bfrom = bseq - 8;", "if (bseq - bfrom > 9) bfrom = bseq - 8;", 1), base_src)
    ok = not (bad or not t1 or not t2)
    print("PASS" if ok else "FAIL")
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(0 if ok else 1, rev, ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
