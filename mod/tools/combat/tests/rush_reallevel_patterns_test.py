r"""rush_reallevel_patterns_test.py - #anybuild for the Boss Rush real boss level (tools/combat/combat_rush.h RlInit / RlInitWrite).
Every game function the real level calls is found at run time by an RlFind("name", "pattern", ...) byte pattern. On game 3.00.02 and
3.00.01 this checks:

  1. every RlFind in combat_rush.h is one of FUNCS below (a new one must be added here);
  2. each pattern is UNIQUE in the executable sections, and on 3.00.02 it lands on the function the RE named (FUNCS rva);
  3. every ?? is a displacement or a rel32 branch target (capstone);
  4. the game's own re-level sequence ([st+0x34] = level, memset 0x88, StatusCtx ctor, StatusRecompute, ctx dtor, HP fill
     [st+0x38], Ki fill [st+0x98], Ki regen; 3.00.02 0xA9FFD4 and 0xAA0625, two re-level natives) exists, and every copy calls exactly
     the functions the patterns found, in that order: RlApply repeats that sequence.

    py -I tests/rush_reallevel_patterns_test.py [DUMP_30002] [DUMP_30001]

Raw offset == RVA in the dumps (mapped, never read into memory). Parts 2-4 skip (exit 0) without the dumps; part 3 needs capstone.
"""
import mmap
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parents[3] / "Nioh3Training"  # rvas.json lives with Training
SRC = MOD.parent / "tools" / "combat" / "combat_rush.h"  # moved out of Training (batch A1)
FUNCS = {"MissionLevel": 0x72CB08, "LevelCurve": 0x31428C, "StatusCtxCtor": 0x6F8930, "StatusRecompute": 0x258568,
         "StatusCtxDtor": 0x6F887C, "HpFillToMax": 0x6F85E0, "KiFillToMax": 0x6F81D0, "KiRegenRate": 0x2575EC}
# the re-level idiom (3.00.02 0xA9FFD4); the frame displacement of the context buffer is a ?? (rbp-0x60 there)
IDIOM = ("89 47 34 41 B8 88 00 00 00 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B D0 48 8B CF E8 ?? ?? ?? ?? "
         "48 8D 4D ?? E8 ?? ?? ?? ?? 48 8D 4F 38 E8 ?? ?? ?? ?? 48 8D 8F 98 00 00 00 E8 ?? ?? ?? ?? E8 ?? ?? ?? ??")
IDIOM_CALLS = [(22, "StatusCtxCtor"), (33, "StatusRecompute"), (42, "StatusCtxDtor"), (51, "HpFillToMax"), (63, "KiFillToMax"), (68, "KiRegenRate")]
a = sys.argv[1:]
DUMPS = {"3.00.02": pathlib.Path(a[0] if len(a) > 0 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
         "3.00.01": pathlib.Path(a[1] if len(a) > 1 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")}
bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def parse(pat):
    b, m = [], []
    for t in pat.split():
        b.append(0 if t == "??" else int(t, 16))
        m.append(t != "??")
    return bytes(b), m


def exec_sections(img):
    e = struct.unpack_from("<I", img, 0x3C)[0]
    nsec = struct.unpack_from("<H", img, e + 6)[0]
    sh = e + 24 + struct.unpack_from("<H", img, e + 20)[0]
    out = []
    for i in range(nsec):
        vsize, va = struct.unpack_from("<II", img, sh + i * 40 + 8)
        if struct.unpack_from("<I", img, sh + i * 40 + 36)[0] & 0x20000000:
            out.append((va, va + vsize))
    return out


def scan(img, secs, pat, limit=2):
    """match starts in the executable sections (stops at limit)"""
    b, m = parse(pat)
    runs, i = [], 0
    while i < len(m):  # longest literal run = anchor
        if m[i]:
            j = i
            while j < len(m) and m[j]:
                j += 1
            runs.append((j - i, i))
            i = j
        else:
            i += 1
    al, ao = max(runs)
    anchor = b[ao:ao + al]
    hits = []
    for lo, hi in secs:
        p = img.find(anchor, lo + ao, hi)
        while p != -1 and len(hits) < limit:
            st = p - ao
            if st >= lo and st + len(b) <= hi and all(not m[k] or img[st + k] == b[k] for k in range(len(b))):
                hits.append(st)
            p = img.find(anchor, p + 1, hi)
    return hits


def wild_ok(img, start, pat, cs):
    """every wildcard byte lies in a displacement / immediate branch target of the instruction that covers it"""
    _, m = parse(pat)
    wild = {start + k for k, keep in enumerate(m) if not keep}
    if not wild:
        return True
    covered = set()
    for ins in cs.disasm(bytes(img[start:start + len(m) + 16]), start):
        if ins.address >= start + len(m):
            break
        if ins.disp_size:
            covered.update(range(ins.address + ins.disp_offset, ins.address + ins.disp_offset + ins.disp_size))
        if ins.group(1) or ins.group(7) or ins.group(2):  # jump / relative branch / call: rel target
            if ins.imm_size and ins.imm_offset:
                covered.update(range(ins.address + ins.imm_offset, ins.address + ins.imm_offset + ins.imm_size))
    return wild <= covered


def main():
    src = re.sub(r"//[^\n]*", "", re.sub(r"/\*.*?\*/", "", SRC.read_text(encoding="utf-8", errors="replace"), flags=re.S))
    pats = dict(re.findall(r'\bRlFind\s*\(\s*"(\w+)"\s*,\s*"([0-9A-Fa-f? ]+)"', src))
    check(set(pats) == set(FUNCS), "RlFind names %s != FUNCS %s" % (sorted(pats), sorted(FUNCS)))
    if bad:
        return
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("rush_reallevel_patterns_test: capstone missing, wildcard check skipped")
    for name, path in DUMPS.items():
        if not path.exists():
            print("rush_reallevel_patterns_test: %s dump %s missing, skipped" % (name, path))
            continue
        with open(path, "rb") as f:
            img = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            secs = exec_sections(img)
            got = {}
            for fn, pat in sorted(pats.items()):
                hits = scan(img, secs, pat)
                if not check(len(hits) == 1, "%s: %s pattern matches %d times (want 1)" % (name, fn, len(hits))):
                    continue
                got[fn] = hits[0]
                if name == "3.00.02":
                    check(hits[0] == FUNCS[fn], "%s: %s found at %X, the RE named %X" % (name, fn, hits[0], FUNCS[fn]))
                if cs:
                    check(wild_ok(img, hits[0], pat, cs), "%s: %s has a wildcard that is not a displacement" % (name, fn))
            ih = scan(img, secs, IDIOM, 8)
            if check(1 <= len(ih) <= 4, "%s: the game's re-level sequence matches %d times (want 1 .. 4)" % (name, len(ih))) and len(got) == len(FUNCS):
                for s in ih:
                    if cs:
                        check(wild_ok(img, s, IDIOM, cs), "%s: re-level sequence at %X: a wildcard that is not a displacement" % (name, s))
                    for off, fn in IDIOM_CALLS:
                        at = s + off
                        tgt = at + 5 + struct.unpack_from("<i", img, at + 1)[0] if img[at] == 0xE8 else -1
                        check(tgt == got[fn], "%s: re-level sequence call +%d at %X goes to %X, not %s %X" % (name, off, at, tgt, fn, got[fn]))
                print("rush_reallevel_patterns_test: %s re-level sequence at %s" % (name, ", ".join("%X" % s for s in ih)))
            print("rush_reallevel_patterns_test: %s %s" % (name, ", ".join("%s %X" % (k, got[k]) for k in sorted(got))))
        finally:
            img.close()


main()
print("rush_reallevel_patterns_test: %s" % ("OK" if not bad else "%d FAILED" % bad))
sys.exit(1 if bad else 0)
