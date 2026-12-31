r"""grva_known_test.py - #anybuild for the Combat tool's own sources: every Grva(0x..) / GrFn(0x..) / HookChainIf(.., 0x..)
literal in tools/combat/*.c|*.h is an rvas.json entry (so Grva() finds it by byte pattern on any game build), and no game
function is called through B + Grva(..) (a miss would call B + 0). The patterns themselves (unique on 3.00.02 + 3.00.01) are
checked by Training's tests/test_anybuild_patterns.py, which lists this tool among its roots, and here by rushki_patterns_test.py.

    py -I tests/grva_known_test.py
"""
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL = HERE.parent
RVAS = {int(e["rva"], 16) for e in json.loads((TOOL.parents[1] / "Nioh3Training" / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
USE = re.compile(r"\b(?:Grva|GrFn|HookChainIf\s*\(\s*[^,]+,)\s*\(?\s*(0x[0-9A-Fa-f]+)")
BAD = re.compile(r"\(\s*B\s*\+\s*Grva\(0x[0-9A-Fa-f]+\)\s*\)\s*\)\s*\(|\(\w*Fn\)\s*\(\s*B\s*\+\s*Grva\(")


def strip(t):
    t = re.sub(r"/\*.*?\*/", " ", t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


def main():
    fails, n = [], 0
    for f in sorted(list(TOOL.glob("*.c")) + list(TOOL.glob("*.h"))):
        for i, line in enumerate(strip(f.read_text(encoding="utf-8", errors="replace")).splitlines(), 1):
            for m in USE.finditer(line):
                n += 1
                if int(m.group(1), 16) not in RVAS:
                    fails.append("%s:%d: %s is not in rvas.json" % (f.name, i, m.group(1)))
            if BAD.search(line):
                fails.append("%s:%d: game function called through B + Grva(..): use GrFn(..)" % (f.name, i))
    for x in fails:
        print("FAIL " + x)
    print("grva_known_test: %d game addresses, %d failures" % (n, len(fails)))
    return 1 if fails or n == 0 else 0


if __name__ == "__main__":
    sys.exit(main())
