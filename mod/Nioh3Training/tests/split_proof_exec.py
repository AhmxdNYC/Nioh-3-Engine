"""rw/tr-exec-160251 proof: Exec (training_commands.h) split into 8 command-group helpers.

Rebuild: each helper Exec*Cmd(line, op, a, n, pos) is the original else-if chain slice with `return;` -> `return 1;`
and a trailing `} else return 0; return 1;`. Undo exactly that and put the slices back in Exec's call chain;
the token stream must equal base Exec. Usage: python3 tests/split_proof_exec.py [base-rev, default BASE af520603c]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text  # noqa: E402
BASE = "af520603c"

REL = "mod/Nioh3Training/src/training/training_commands.h"
rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base = func_text(base_text(rev, REL), "Exec")
new_src = (TRAINING / "src/training/training_commands.h").read_text(encoding="utf-8")
new = func_text(new_src, "Exec")
names = re.findall(r"(Exec[A-Za-z]+Cmd)\(line, op, a, n, pos\)", new)
slices = []
for i, h in enumerate(names):
    body = func_text(new_src, h).split("\n")[1:]
    assert body[-3:] == ["    } else return 0;", "    return 1;", "}"], (h, body[-3:])
    txt = "\n".join(body[:-3]).replace("return 1;", "return;")
    assert "return 0;" not in txt and "return 1" not in txt, h
    if i:
        txt = re.sub(r"^\s*if", "} else if", txt, count=1)
    slices.append(txt)
pre, rest = new.split("        if (" + names[0], 1)
rebuilt = pre + "\n".join(slices) + "\n        " + rest[rest.index("} else if (g_plug)"):]
print(f"Exec: {len(names)} helpers")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(compare("Exec rebuilt vs " + rev, base, rebuilt), next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
