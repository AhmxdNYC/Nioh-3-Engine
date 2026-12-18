"""rw/tr-asscan-160709 proof: AsScan (arena_scan.h) split into 2 helpers.

Glue undone by the rebuild (nothing else):
- AsFindMissions: the body of AsScan's `if (!AsMissionsOk(md, mn, &E)) {...}` block (mission table by structure), verbatim
  except: AsScan's L and E come in as pointers of the same name (each `&L` reads `L`, each `L.` reads `L->`, each `&E` reads
  `E`; the rebuild maps them back, any other use would not match), and the locals it writes come in as <name>Io pointers:
  opens with `uint8_t* md=*mdIo; size_t mn=*mnIo, n=*nIo;`, ends writing all three back.
- AsEmitRows: the `#define AS_USABLE` .. `#undef AS_USABLE` slice (row passes 1 and 2), verbatim except that `have` comes in
  as a pointer of the same name (each `&have` reads `have`); opens with `int rows=*rowsIo;`, ends with `*rowsIo=rows;`.
Each call must pass exactly the expected arguments in order (checked: &L, &E, &n, &md, &mn / ms, nm, &have, cb, ctx, &rows).
The rebuilt AsScan must equal base AsScan token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_asscan.py [base-rev, default BASE 10cbcebf4 (the claim commit 10cbcebf)]
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions  # noqa: E402
BASE = "10cbcebf4"

REL = "mod/Nioh3Training/src/arena/arena_scan.h"
TOP = "AsScan"
HELPERS = ["AsFindMissions", "AsEmitRows"]
ARGS = {"AsFindMissions": ["&L", "&E", "&n", "&md", "&mn"], "AsEmitRows": ["ms", "nm", "&have", "cb", "ctx", "&rows"]}
PARAMS = {"AsFindMissions": ["L", "E", "nIo", "mdIo", "mnIo"], "AsEmitRows": ["ms", "nm", "have", "cb", "ctx", "rowsIo"]}
PRO = {"AsFindMissions": ["    uint8_t* md=*mdIo; size_t mn=*mnIo, n=*nIo;"], "AsEmitRows": ["    int rows=*rowsIo;"]}
EPI = {"AsFindMissions": ["    *mdIo=md; *mnIo=mn; *nIo=n;"], "AsEmitRows": ["    *rowsIo=rows;"]}


def body(src, name):
    lines = func_text(src, name).split("\n")
    sig, b = lines[0], lines[1:-1]
    got = [p.split()[-1].lstrip("*") for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]
    assert got == PARAMS[name], (name, got)
    p, e = PRO[name], EPI[name]
    assert b[:len(p)] == p and b[len(b) - len(e):] == e, name
    b = b[len(p):len(b) - len(e)]
    if name == "AsFindMissions":
        b = [re.sub(r"(?<![\w.&])E\b", "&E", re.sub(r"(?<![\w.&])L\b(?!\.)", "&L", re.sub(r"\bL->", "L.", l))) for l in b]
    else:
        b = [re.sub(r"(?<![\w.&])have\b", "&have", l) for l in b]
    return b


def binds(src, label):
    r = 0
    for nm in HELPERS:
        got = [[a.strip() for a in c.split(",")] for c in re.findall(r"\b" + nm + r"\(([^;]*)\);", func_text(src, TOP))]
        if got != [ARGS[nm]]:
            print(f"{label} {nm} call args {got} != {ARGS[nm]}"); r = 1
    return r


def rebuild(src):
    out = []
    for l in func_text(src, TOP).split("\n"):
        m = re.match(r"\s*(AsFindMissions|AsEmitRows)\(", l)
        out += body(src, m.group(1)) if m else [l]
    return "\n".join(out)


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS:
            drop.update(range(a - 1, b))
    return "\n".join(l for k, l in enumerate(lines) if k not in drop)


def check(src, base_src, label):
    r = binds(src, label)
    r |= compare(f"{label} {TOP}", func_text(base_src, TOP), rebuild(src))
    r |= compare(f"{label} rest of file", base_src.replace(func_text(base_src, TOP), ""),
                 rest(src).replace(func_text(src, TOP), ""))
    return r


rev = sys.argv[1] if len(sys.argv) > 1 else BASE
base_src = base_text(rev, REL)
new_src = (TRAINING / "src" / "arena_scan.h").read_text(encoding="utf-8")
bad = check(new_src, base_src, "split")
for old, new in [("AsFindMissions(&L, &E, &n, &md, &mn);", "AsFindMissions(&L, &E, &n, &md, &n);"),
                 ("AsEmitRows(ms, nm, &have, cb, ctx, &rows);", "AsEmitRows(ms, nm, &have, cb, 0, &rows);"),
                 ("uint8_t* md=*mdIo; size_t mn=*mnIo, n=*nIo;", "uint8_t* md=*mdIo; size_t mn=*nIo, n=*nIo;"),
                 ("*mdIo=md; *mnIo=mn; *nIo=n;", "*mdIo=md; *nIo=n;"),
                 ("uint8_t* h = AsGetEnt(L, &L->e[i], 16, &hn); int cand", "uint8_t* h = AsGetEnt(L, &L->e[i], 8, &hn); int cand"),
                 ("if (AsMissionsOk(c, n, E))", "if (AsMissionsOk(c, mn, E))"),
                 ("AsEmit(m, e, id, have, cb, ctx); ++rows;\n    }", "AsEmit(m, e, id, have, cb, ctx);\n    }"),
                 ("if (!AsIsBoss(e) || !(e->fl & 4) || AsChrHas(have, e->chr)) continue;", "if (!AsIsBoss(e) || AsChrHas(have, e->chr)) continue;"),
                 ("    *rowsIo=rows;", "    *rowsIo=rows+1;")]:
    assert new_src.count(old) == 1, old
    try:
        caught = check(new_src.replace(old, new), base_src, f"tamper {old[:40]!r}")
    except AssertionError as ex:   # the glue shape itself no longer matches
        print(f"tamper {old[:40]!r}: glue mismatch {ex}"); caught = 1
    if not caught:
        print(f"tamper {old!r} NOT detected"); bad = 1
print("PASS" if not bad else "FAIL")
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(1 if bad else 0, next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
