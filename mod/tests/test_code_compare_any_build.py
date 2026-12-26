r"""test_code_compare_any_build.py - no mod may look at game code in a way that only fits one game version. Not a game test.

    py -I mod/tests/test_code_compare_any_build.py [dump ...]

The mistake this stops: a feature finds its place by pattern and then compares fixed bytes (or a hash of them) that contain a call or
jump distance or an address. Those move with every game build, so the feature stays off on the next one and its log blames another mod.
  1. A byte list in a source that occurs in the code of one 3.00 version but not of the other fails.
  2. A byte list that occurs in the newest version and covers a distance to another function fails too, although it still fits today.
     Write 00 for such a distance, compare the bytes around it and check separately where it leads, if that matters.
  3. Every codehash::Region (mod/shared/codehash_calc.h) fits each 3.00 version, and `moves` names exactly the distances of the code.
Needs both 3.00 dumps, else it says what it skipped. patches_gen.h is left out: its patterns and their wildcards are test_patterns.py's job.
"""
import ast
import pathlib
import re
import sys

MOD = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(MOD / "Nioh3EngineFix" / "tests"))
from _codehash import code_hash, regions  # noqa: E402
from _gamedump import dumps  # noqa: E402

try:
    import capstone
except ImportError:
    capstone = None

NUM = r"(?:\(uint8_t\)\s*)?(?:0[xX][0-9a-fA-F]{1,2}|\d{1,3})"
BRACES = re.compile(r"\{\s*(" + NUM + r"(?:\s*,\s*" + NUM + r"){4,})\s*,?\s*\}")
STRINGS = re.compile(r'(?:"(?:[^"\\\n]|\\.)*"\s*)+')
STRING = re.compile(r'"(?:[^"\\\n]|\\.)*"')
MIN = 5  # shorter lists say nothing about where they come from
fails = []


def fail(text):
    fails.append(text)
    print("FAIL " + text)


def sources():
    for f in sorted(MOD.rglob("*")):
        rel = f.relative_to(MOD).as_posix()
        if f.suffix in (".c", ".cpp", ".h", ".hpp", ".inc") and not re.search(r"(^|/)(tests?|build|bin|out|third_party)/|patches_gen\.h$", rel):
            text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m[0]), f.read_text("utf-8", "replace"), flags=re.S)
            yield rel, re.sub(r"//[^\n]*", "", text)


def byte_lists(text):
    for m in BRACES.finditer(text):
        v = [int(x.split(")")[-1].strip(), 0) if not re.fullmatch(r"\s*0\d+\s*", x) else int(x) for x in m[1].split(",")]
        if max(v) < 256:
            yield m.start(), bytes(v)
    for m in STRINGS.finditer(text):
        if m[0].count("\\x") >= 4:
            try:
                v = b"".join(ast.literal_eval("b" + s) for s in STRING.findall(m[0]))
            except (ValueError, SyntaxError):
                continue
            if len(v) >= MIN:
                yield m.start(), v


NEAR = 0x1000  # a byte list may hold a jump that stays in its own function: it changes only with that code


def distances(img, at, n, near=0):
    """offsets in img[at:at+n] of the 4-byte distances that lead out of it, further than `near` (the last instruction may end behind it)"""
    out = []
    for x in MD.disasm(bytes(img.data[at:at + n + 16]), at):
        if x.address >= at + n:
            break
        for o in x.operands:
            if o.type == capstone.x86.X86_OP_MEM and o.mem.base == capstone.x86.X86_REG_RIP:
                to, off = x.address + x.size + o.mem.disp, x.encoding.disp_offset
            elif o.type == capstone.x86.X86_OP_IMM and x.encoding.imm_size == 4 and (x.group(capstone.CS_GRP_JUMP) or x.group(capstone.CS_GRP_CALL)):
                to, off = o.imm, x.encoding.imm_offset
            else:
                continue
            off += x.address - at
            if not at - near <= to < at + n + near and off < n:
                out.append(off)
    return sorted(out)


def find(img, want):
    for lo, hi in img.code:
        i = img.data.find(want, lo, hi)
        if i >= 0:
            return i
    return None


new = [i for i in dumps(sys.argv[1:]) if i.version.startswith("3.")]
if len(new) < 2:
    print("SKIPPED: needs two 3.x dumps (found %d)" % len(new))
    sys.exit(0)
if capstone:
    MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    MD.detail = True
else:
    print("SKIPPED: the distance checks (no capstone)")
lists = pieces = 0
for rel, text in sources():
    for pos, v in byte_lists(text):
        lists += 1
        where = "%s:%d (%s ..)" % (rel, text.count("\n", 0, pos) + 1, v[:8].hex(" "))
        at = [find(i, v) for i in new]
        gone = [i.version for i, a in zip(new, at) if a is None]
        if gone and len(gone) < len(new):
            fail("%s: only in %s, not in %s" % (where, ", ".join(i.version for i, a in zip(new, at) if a is not None), ", ".join(gone)))
        elif not gone and capstone:
            far = [o for o in distances(new[0], at[0], len(v), NEAR) if any(v[o:o + 4])]
            if far:
                fail("%s: byte %s is a distance that moves with every game build" % (where, ", ".join(map(str, far))))
    known = {}
    for name, rva, n, want, moves in regions(text):
        pieces += 1
        known.setdefault((rva, new[0].grva(rva)), []).append((name, n, want, moves))
    for (rva, _), rs in known.items():
        for img in new:
            a = img.grva(rva)
            fits = [r for r in rs if a and code_hash(img.data[a:a + r[1]], r[3]) == r[2]]
            if not fits:
                fail("%s: %s does not fit %s" % (rel, " / ".join(r[0] for r in rs), img.version))
            for name, n, _, moves in fits:
                if capstone and moves != distances(img, a, n):
                    fail("%s: %s names %s, the distances are %s" % (rel, name, [hex(m) for m in moves], [hex(m) for m in distances(img, a, n)]))
print("%d byte lists, %d hashed pieces of code, %s" % (lists, pieces, " and ".join(i.version for i in new)))
if pieces < 9:
    fail("only %d codehash::Region found: did their form change?" % pieces)
print("FAILED: %d" % len(fails) if fails else "ALL OK")
sys.exit(1 if fails else 0)
