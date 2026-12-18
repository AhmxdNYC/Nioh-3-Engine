"""rw/tr-nftick-160251 proof: NfTick (training_nofinisher.h) split into 12 helpers.

Glue undone by the rebuild (nothing else):
- NfTickGrappleDiag() / NfCollectBosses(act, ids): the original braced blocks; NfCollectBosses adds `int n = 0;` /
  `return n;` and NfTick's `int n = 0;` became `int n = NfCollectBosses(act, ids);`.
- `static int nf_prev23[NF_N];` moved from NfTick to file scope (same zero-init, one instance).
- per-boss phases take `const NfSeen* v` (filled once by `const NfSeen v = {...};` after the reads) and open with
  `const T x = v->x, ...;` lines for the locals they read; no phase writes those locals (const proves it).
  NfHp0Window / NfKillRetry: `continue;` -> `return 1;`, trailing `return 0;`, called as `if (X(&v)) continue;`.
  NfGoldBar: `int gold = *goldOut; float fadeW = *fadeWOut;` ... `*goldOut = gold; *fadeWOut = fadeW;`.
The rebuilt NfTick must equal base NfTick token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_nftick.py [base-rev, default 1e208708a]
Default base 1e208708a = rewrite/untangle just before the nftick merge af997742a: pre-split NfTick with M8 907ac82a2
(ActorCtrl in NfTraceStart) already in, so the rest-of-file check holds at the tip (#160774).
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402

REL = "mod/Nioh3Training/src/training/training_nofinisher.h"
rev = sys.argv[1] if len(sys.argv) > 1 else "1e208708a"
base_src = base_text(rev, REL)
new_src = (TRAINING / "src/training/training_nofinisher.h").read_text(encoding="utf-8")
# later split in the same file (rw/tr-nfinstallhooks-160589): fold it back so the rest-of-file check compares like with like
from split_proof_nfinstallhooks import fold  # noqa: E402
new_src = fold(new_src)
PHASES = ["NfLearnGoodAct", "NfLearnAutoStagger", "NfActSwapFix", "NfSwapResult", "NfBrokenDiag", "NfBareFix",
          "NfHp0Start", "NfHp0Window", "NfKillRetry", "NfGoldBar"]
HELPERS = ["NfTickGrappleDiag", "NfCollectBosses"] + PHASES


def body(name):
    return func_text(new_src, name).split("\n")[1:-1]  # without signature and closing brace


def indent(lines):
    return ["    " + l if l.strip() else l for l in lines]


tick = func_text(new_src, "NfTick").split("\n")
out = []
for l in tick:
    s = l.strip()
    if s == "NfTickGrappleDiag();":
        out += ["    {"] + body("NfTickGrappleDiag") + ["    }"]
    elif s.endswith("int n = NfCollectBosses(act, ids);"):
        b = body("NfCollectBosses")
        assert b[0] == "    int n = 0;" and b[-1] == "    return n;"
        out += [l.replace("int n = NfCollectBosses(act, ids);", "int n = 0;"), "    {"] + b[1:-1] + ["    }",
                "    static int nf_prev23[NF_N];"]
    elif s.startswith("const NfSeen v = {"):
        continue
    elif re.match(r"(if \()?(Nf\w+)\(&v", s):
        name = re.match(r"(if \()?(Nf\w+)\(&v", s).group(2)
        b = body(name)
        while b and re.match(r"    const \w+ \w+ = v->", b[0]):
            b = b[1:]
        if name in ("NfHp0Window", "NfKillRetry"):
            assert s == f"if ({name}(&v)) continue;" and b[-1] == "    return 0;"
            b = [re.sub(r"\breturn 1;", "continue;", x) for x in b[:-1]]
        if name == "NfGoldBar":
            assert b[0] == "    int gold = *goldOut; float fadeW = *fadeWOut;" and b[-1] == "    *goldOut = gold; *fadeWOut = fadeW;"
            b = b[1:-1]
        assert not any("v->" in x or "return" in x for x in b), name
        out += indent(b)
    else:
        out.append(l)
rebuilt = "\n".join(out)
rc = compare("NfTick rebuilt vs " + rev, func_text(base_src, "NfTick"), rebuilt)


def without(src, names, extra=()):
    for n in names:
        src = src.replace(func_text(src, n), "")
    for e in extra:
        assert e in src, e
        src = src.replace(e, "", 1)
    return src


typedef = next(l for l in new_src.split("\n") if l.startswith("typedef struct {") and l.endswith("} NfSeen;"))
rest_new = without(new_src, HELPERS + ["NfTick"], ["static int nf_prev23[NF_N];", typedef])
rest_base = without(base_src, ["NfTick"])
same = tokens(rest_new) == tokens(rest_base)
print("rest of training_nofinisher.h:", "IDENTICAL" if same else "DIFFER")
print("helpers:", len([n for n, _, _ in functions(new_src) if n in HELPERS]), "of", len(HELPERS))
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(rc or (0 if same else 1), rev, ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
