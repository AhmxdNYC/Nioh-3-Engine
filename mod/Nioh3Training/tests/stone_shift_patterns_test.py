r"""stone_shift_patterns_test.py - human 2026-12-25: the Stone of Penance anchor (rvas.json 0x4EB40D0 global + 0x241E167 code) must be
unique on each game image we have a dump of, and its kind / +value displacements must give the block shift SopShiftFromDisp expects
(3.0.2 -> 0, build 0x6B2D0427 -> 0x10; the old exact pattern missed on 0x6B2D0427 and the menu row showed "?"). Skips absent dumps."""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
J = json.load(open(os.path.join(HERE, "..", "rvas.json"), encoding="utf-8"))
L = J if isinstance(J, list) else next(v for v in J.values() if isinstance(v, list))
def pat(rva):
    e = next(e for e in L if e.get("rva") == rva)
    return e["pattern"]
g, c = pat("0x4EB40D0"), pat("0x241E167")
assert g == c, "global and code anchor must share one pattern"
rx = re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in g.split()), re.S)
DD = os.environ.get("NIOH3_DUMP_DIR", "")  # folder with your own memory images (never in the repo)
DUMPS = {os.path.join(DD, "Nioh3.v302.mem.bin"): 0, os.path.join(DD, "Nioh3.6B2D0427.mem.bin"): 0x10}
seen = 0
for path, want in DUMPS.items():
    if not os.path.exists(path): print("skip (no dump):", path); continue
    d = open(path, "rb").read()
    hits = [m.start() for m in rx.finditer(d)]
    assert len(hits) == 1, (path, len(hits))
    o = hits[0]
    kd = int.from_bytes(d[o + 12:o + 16], "little", signed=True); vd = int.from_bytes(d[o + 19:o + 23], "little", signed=True)
    sh = kd - 0x7389 if vd == kd + 3 else -1
    assert sh == want, (path, hex(kd), hex(vd), sh)
    seen += 1
print("stone_shift_patterns_test: all passed (%d dumps)" % seen)
