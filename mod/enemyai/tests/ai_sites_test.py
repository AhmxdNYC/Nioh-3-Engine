"""The addresses and struct offsets of the AI overhaul against decrypted game images (mod/Nioh3EngineFix/tests/_gamedump.py finds them;
none here = skipped, the C tests still count).

Offsets (ai/ai_sites.h): each is read from two instructions in two different functions, and both must name the same one.
Addresses: every Grva / GrFn / GrB number in ai/*.h and in the Bosses tool's enemies_game.h must be found by its rvas.json pattern.
On the newest version everything must be there. On an older one a missing site is only printed (that feature is off there, by design),
but two sites that disagree always fail.

    py -I tests/ai_sites_test.py [dump ...]
"""
import json
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent
sys.path.insert(0, str(MOD.parent / "Nioh3EngineFix" / "tests"))
import _gamedump  # noqa: E402
from _gamedump import VERSIONS, dumps  # noqa: E402

# the zig mods' own address list (mod/common/rvas_gen.h is made from it)
RVAS = {int(e["rva"], 16): e for e in json.loads((MOD.parent / "Nioh3Training" / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
_gamedump.RVAS = RVAS

NEWEST = next(iter(VERSIONS.values()))


def sites():
    t = (MOD / "ai" / "ai_sites.h").read_text(encoding="utf-8")
    return [(n, int(at), p) for n, at, p in re.findall(r'\{(AO_\w+), (\d+), "([^"]+)"\}', t)]


def addresses():
    out = set()
    files = [f for f in (MOD / "ai").glob("*.h") if not f.name.endswith("_gen.h")] + [MOD.parent / "tools" / "bosses" / "enemies_game.h"]
    for f in files:
        code = "\n".join(ln.split("//", 1)[0] for ln in f.read_text(encoding="utf-8").splitlines())
        out |= {int(x, 16) for x in re.findall(r"\bGr(?:va|Fn|B)\((?:\([^()]*\), *)?0x([0-9A-Fa-f]+)", code)}
    return sorted(out)


def main():
    bad = 0
    S, A = sites(), addresses()
    names = sorted({n for n, _, _ in S})
    twice = all(len([1 for n, _, _ in S if n == k]) == 2 for k in names)
    known = [a for a in A if a not in RVAS]
    print("%-4s %d offsets with two sites each, %d addresses, all in rvas.json%s" % ("ok" if twice and not known and A else "FAIL", len(names), len(A),
          "" if not known else ": missing " + ", ".join("%X" % a for a in known)))
    bad += not twice or bool(known) or not A
    for img in dumps(sys.argv[1:]):
        must, off = img.version == NEWEST, {}
        for n, at, p in S:
            h = img.find(p)
            v = struct.unpack_from("<I", img.data, h[0] + at)[0] if len(h) == 1 else 0
            off.setdefault(n, []).append(v)
        for n, (a, b) in off.items():
            if a and b and a != b:
                bad += 1
                print("FAIL %s %s: the two sites say +%X and +%X" % (img.version, n, a, b))
            elif not (a and b):
                bad += must
                print("%-4s %s %s: found %d of 2" % ("FAIL" if must else "note", img.version, n, bool(a) + bool(b)))
        lost = []
        for a in A:
            try:
                img.grva(a)
            except LookupError:
                lost.append(a)
        bad += must and bool(lost)
        print("%-4s %s: %s | %d of %d addresses%s" % ("FAIL" if must and lost else "ok", img.version, ", ".join("%s +%X" % (n[3:], v[0]) for n, v in sorted(off.items())),
              len(A) - len(lost), len(A), "" if not lost else ", not found: " + ", ".join("%X" % a for a in lost)))
    print("ai_sites_test: %s" % ("FAILED" if bad else "all ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
