"""rw/tr-nativerostertick-160763 proof: NativeRosterTick (training_native_entry.h) split into 5 helpers.

Glue undone by the rebuild (nothing else):
- NativeRosterScan(now, &alive, dormantAt): the per-member `for` loop, verbatim, except `alive |=` is `*alive |=` (alive is passed by
  pointer; dormantAt is the array decayed to a pointer of the same name). The rebuild turns `*alive` back into `alive`.
- NativeRosterBarAsk(now, i, a, hp): the bar-request if / else-if block inside that loop, verbatim (nested call, same-name params).
- NativeRosterDrop(now, alive, dormantAt): the `if (g_np.active && ...)` "kill with nothing live" block, verbatim (alive by value).
- NativeRosterWake(now, next, dormantAt): the wakeDue computation and wake block; its `return;` became `return 1;` plus a trailing
  `return 0;`, called as `if (NativeRosterWake(...)) return;`.
- NativeRosterAttach(now, next): the tail from `if (!g_tr.active)` to the final Log, verbatim.
NativeRosterTick has no statics. Each call must pass exactly the helper's parameter names in order (checked; `alive` as `&alive` for Scan).
The rebuilt NativeRosterTick must equal base token for token, and the rest of the file must be unchanged.
Usage: python3 tests/split_proof_nativerostertick.py [base-rev, default BASE 0a6e72809]   (runs its own tamper checks)
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, functions, tokens  # noqa: E402
BASE = "0a6e72809"

REL = "mod/Nioh3Training/src/training/training_native_entry.h"
HELPERS = ["NativeRosterBarAsk", "NativeRosterScan", "NativeRosterDrop", "NativeRosterWake", "NativeRosterAttach"]


def expand(src, lines):
    out = []
    for l in lines:
        m = re.match(r"\s*(?:if \()?(NativeRoster\w+)\([^()]*\)(?:\)( return;)|;)$", l)
        if not (m and m.group(1) in HELPERS):
            out.append(l)
            continue
        name = m.group(1)
        b = func_text(src, name).split("\n")[1:-1]
        if name == "NativeRosterWake":
            assert m.group(2) and b[-1].strip() == "return 0;"
            b = [re.sub(r"\breturn 1;", "return;", x) for x in b[:-1]]
        else:
            assert not m.group(2), l
        if name == "NativeRosterScan":
            b = [x.replace("*alive", "alive") for x in b]
        out += expand(src, b)
    return out


def rebuild(src):
    return "\n".join(expand(src, func_text(src, "NativeRosterTick").split("\n")))


def rest(src):
    lines = src.split("\n")
    drop = set()
    for nm, a, b in functions(src):
        if nm in HELPERS or nm == "NativeRosterTick":
            drop.update(range(a - 1, b))
    return "\n".join(l for i, l in enumerate(lines) if i not in drop)


def binds(src):
    r = 0
    allfn = "\n".join(func_text(src, n) for n in HELPERS + ["NativeRosterTick"])
    for nm in HELPERS:
        sig = func_text(src, nm).split("\n")[0]
        params = [p.split()[-1].lstrip("*") for p in sig[sig.index("(") + 1:sig.rindex(")")].split(",")]
        want = ["&alive" if (nm == "NativeRosterScan" and p == "alive") else p for p in params]
        calls = re.findall(r"(?<!static void )(?<!static int )\b" + nm + r"\(([^;{]*?)\)\)? ?(?:;| return;)", allfn)
        calls = [c for c in calls if not re.search(r"\b(DWORD|unsigned|int|uint64_t)\b", c)]
        got = [[a.strip() for a in c.split(",")] for c in calls]
        if got != [want]:
            print(f"  {nm} call args {got} != params {want}")
            r = 1
    return r


def check(new_src, base_src, label):
    r = binds(new_src)
    r |= compare(f"{label} NativeRosterTick rebuilt vs base", func_text(base_src, "NativeRosterTick"), rebuild(new_src))
    r |= compare(f"{label} rest of file", rest(base_src), rest(new_src))
    return r


def main():
    rev = sys.argv[1] if len(sys.argv) > 1 else BASE
    base_src = base_text(rev, REL)
    new_src = (TRAINING / "src/training/training_native_entry.h").read_text(encoding="utf-8")
    names = [nm for nm, _, _ in functions(new_src)]
    assert all(names.count(h) == 1 for h in HELPERS + ["NativeRosterTick"]), "helper missing or duplicated"
    fail = check(new_src, base_src, "split")
    print("tokens in NativeRosterTick:", len(tokens(func_text(base_src, "NativeRosterTick"))))
    tampers = [("NativeRosterScan", "now - g_fb.zeroAt[i] >= 4500", "now - g_fb.zeroAt[i] >= 4501"),
               ("NativeRosterBarAsk", "g_fb.barTries[i] < 5", "g_fb.barTries[i] < 6"),
               ("NativeRosterBarAsk", ">= 1500", ">= 1501"),
               ("NativeRosterDrop", "now + 8000", "now + 8001"),
               ("NativeRosterWake", "(!g_fb.nextAt ||", "(g_fb.nextAt ||"),
               ("NativeRosterAttach", "now + 1;", "now + 2;"),
               ("NativeRosterTick", "NativeRosterWake(now, next, dormantAt)", "NativeRosterWake(now, next + 1, dormantAt)"),
               ("NativeRosterTick", "NativeRosterDrop(now, alive, dormantAt)", "NativeRosterDrop(now, alive, dormantAt + 1)"),
               ("NativeRosterTick", "NativeRosterScan(now, &alive, dormantAt)", "NativeRosterScan(now, &alive, dormantAt);alive=0")]
    caught = 0
    for name, old, new in tampers:
        f = func_text(new_src, name)
        assert old in f, (name, old)
        print(f"tamper {name} {old!r}: ", end="")
        if check(new_src.replace(f, f.replace(old, new, 1)), base_src, "tamper") == 0:
            print("NOT DETECTED")
            fail = 1
        else:
            caught += 1
    print(f"tamper: {caught} of {len(tampers)} reported DIFFER")
    print("PASS" if not fail else "FAIL")
    return fail


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), next((a for a in sys.argv[1:] if not a.startswith("-")), BASE), ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
