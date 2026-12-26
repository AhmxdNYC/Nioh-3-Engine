r"""rushki_patterns_test.py - #anybuild for the boss Ki bar tint (tools/combat/combat_kibar.h (Training gold Ki bar uses it through the Combat service)), which the Boss Rush heat
([BossAI] RushKiBarColors, tools/combat/rush_kicolor_calc.h) and the gold Ki bar share. Every game address it uses goes through Grva(v2.02 rva),
found on every DLC2 build by its rvas.json byte pattern. For each of them this checks, on game 3.00.02 and 3.00.01:

  1. every Grva(0x...) literal in combat_kibar.h and combat_rush.h is one of SITES below (a new address there must be added here), and is in rvas.json;
  2. the pattern is UNIQUE in the executable sections and resolves inside the image;
  3. every ?? is a displacement (memory disp / rel branch target / the global's disp32), checked by disassembly (capstone);
  4. the resolved addresses agree with the byte checks the hooks make before patching: the Ki row call site is 'call KiBarStyle', and the
     UiQuadBuild site is 'mov rax, [rip + g_UiSettings]' (the same global the hook stub reloads);
  5. the inline RlFind("name", "pattern"[, why]) scans in combat_rush.h (Boss Rush own level: MissionLevel, LevelCurve, and the
     real-level re-level sequence StatusCtxCtor .. KiRegenRate) are UNIQUE in
     the executable sections of both builds, with displacement-only wildcards (read from the source, so a new one is covered).

    py -I tests/rushki_patterns_test.py [DUMP_30002] [DUMP_30001]

Raw offset == RVA in the dumps (mapped, never read into memory). Parts 2-4 skip (exit 0) without the dumps; part 3 needs capstone.
"""
import json
import mmap
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parents[3] / "Nioh3Training"  # rvas.json lives with Training
SRCS = [MOD.parent / "tools" / "combat" / f for f in ("combat_kibar.h", "combat_rush.h")]  # moved out of Training (batch A1)
SITES = {0x1D220C1: "Ki row call site (KiStyleHook)", 0x5D4434: "KiBarStyle", 0x1CD7CD: "UiQuadBuild tint site (GoldWalk)",
         0x4BD0AC0: "g_UiSettings", 0x1CEA08: "element widget getter", 0x45B9E30: "DataMgr root (mission records, real level)",
         0x1D050D: "UI group draw (the heat is drawn behind it)", 0x1590D8: "UI quad draw", 0x1D42D8: "indexed UI draw"}
REGS = {0x1D050D: 1, 0x1590D8: 1}  # the byte of the pattern that names registers: read by the hook, checked below
RVAS = {int(e["rva"], 16): e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
a = sys.argv[1:]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "common/tests"))
import game_dumps  # noqa: E402
DUMPS = {"3.00.02": pathlib.Path(a[0]) if len(a) > 0 else game_dumps.V30002,
         "3.00.01": pathlib.Path(a[1]) if len(a) > 1 else game_dumps.V30001}
bad = 0
INLINE = []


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


def scan(img, secs, pat):
    """match starts in the executable sections (stops at 2)"""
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
        while p != -1 and len(hits) < 2:
            st = p - ao
            if st >= lo and st + len(b) <= hi and all(not m[k] or img[st + k] == b[k] for k in range(len(b))):
                hits.append(st)
            p = img.find(anchor, p + 1, hi)
    return hits


def wild_ok(img, start, pat, cs, reg=None):
    """every wildcard byte lies in a displacement / immediate branch target of the instruction that covers it"""
    _, m = parse(pat)
    wild = {start + k for k, keep in enumerate(m) if not keep and k != reg}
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


def resolve(img, secs, rva):
    e = RVAS[rva]
    hits = scan(img, secs, e["pattern"])
    if len(hits) != 1:
        return None, hits
    site = hits[0] + e.get("offset", 0)
    if e["kind"] == "code":
        return site, hits
    disp = struct.unpack_from("<i", img, site + e["disp_off"])[0]
    return site + e["insn_len"] + disp + e.get("addend", 0), hits


def main():
    src = "".join(re.sub(r"//[^\n]*", "", re.sub(r"/\*.*?\*/", "", f.read_text(encoding="utf-8", errors="replace"), flags=re.S)) for f in SRCS)
    used = {int(x, 16) for x in re.findall(r"\bGrva\s*\(\s*(0x[0-9A-Fa-f]+)", src)}
    check(used and used <= set(SITES), "combat_kibar.h / combat_rush.h use Grva addresses not covered here: %s" % sorted(hex(x) for x in used - set(SITES)))
    for r in SITES:
        check(r in RVAS, "%s %X not in rvas.json" % (SITES[r], r))
    global INLINE
    INLINE = re.findall(r'RlFind\s*\(\s*"(\w+)"\s*,\s*"([0-9A-Fa-f? ]+)"\s*(?:,[^)]*)?\)', src)
    timer = re.findall(r'GrParse\s*\(\s*"([0-9A-Fa-f? ]+)"', src)  # RushTimerOff: the boss's attack countdown (the player's turn)
    check(len(timer) == 1, "combat_rush.h: expected one GrParse pattern (RushTimerOff), found %d" % len(timer))
    INLINE += [("RushTimerOff", p) for p in timer]
    check(len(INLINE) >= 2, "combat_rush.h: expected the RlFind MissionLevel / LevelCurve patterns, found %d" % len(INLINE))
    if bad:
        return
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("rushki_patterns_test: capstone missing, wildcard check skipped")
    for name, path in DUMPS.items():
        if not game_dumps.there(path):
            continue
        with open(path, "rb") as f:
            img = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            secs = exec_sections(img)
            size = struct.unpack_from("<I", img, struct.unpack_from("<I", img, 0x3C)[0] + 24 + 56)[0]
            got = {}
            for r, what in SITES.items():
                at, hits = resolve(img, secs, r)
                if not check(at is not None, "%s: %s %X pattern matches %d times (want 1)" % (name, what, r, len(hits))):
                    continue
                check(0 < at < size, "%s: %s %X resolves outside the image (%X)" % (name, what, r, at))
                if cs:
                    check(wild_ok(img, hits[0], RVAS[r]["pattern"], cs, REGS.get(r)), "%s: %s %X has a wildcard that is not a displacement" % (name, what, r))
                got[r] = at
            if 0x1D220C1 in got and 0x5D4434 in got:
                s = got[0x1D220C1]
                check(img[s] == 0xE8 and s + 5 + struct.unpack_from("<i", img, s + 1)[0] == got[0x5D4434],
                      "%s: Ki row call site %X is not 'call KiBarStyle %X'" % (name, s, got[0x5D4434]))
            if 0x1CD7CD in got and 0x4BD0AC0 in got:
                s = got[0x1CD7CD]
                check(img[s:s + 3] == b"\x48\x8B\x05" and s + 7 + struct.unpack_from("<i", img, s + 3)[0] == got[0x4BD0AC0],
                      "%s: UiQuadBuild site %X does not read g_UiSettings %X" % (name, s, got[0x4BD0AC0]))
            kept = (3, 5, 6, 7)  # rbx rbp rsi rdi: the same after a call; the hook takes the layer (and the count) from them
            if 0x1D050D in got:
                s = got[0x1D050D]
                reg = img[s - 5]
                check(img[s:s + 6] == b"\xFF\x92\xB8\0\0\0" and reg >> 6 == 1 and reg & 7 in kept and reg >> 3 & 7 in kept and img[s - 7] & 0xF0 != 0x40,
                      "%s: UI group draw %X: registers %02X" % (name, s, reg))
            if 0x1590D8 in got:
                s = got[0x1590D8]
                reg = img[s - 9]
                check(img[s:s + 6] == b"\xFF\x90\xB8\0\0\0" and reg >> 3 == 8 and reg & 7 in kept and img[s - 11] & 0xF0 != 0x40, "%s: UI quad draw %X: registers %02X" % (name, s, reg))
            if 0x1D220C1 in got:
                s = got[0x1D220C1]
                check(img[s + 15:s + 19] == b"\x48\x8D\x57\x28", "%s: behind the Ki row call %X there is no lea rdx, [rdi+28h] (the row is not rdi)" % (name, s))
            for fn, pat in INLINE:
                hits = scan(img, secs, pat)
                if not check(len(hits) == 1, "%s: RlFind %s pattern matches %d times (want 1)" % (name, fn, len(hits))):
                    continue
                if cs:
                    check(wild_ok(img, hits[0], pat, cs), "%s: RlFind %s has a wildcard that is not a displacement" % (name, fn))
                got[fn] = hits[0]
            print("rushki_patterns_test: %s %s" % (name, ", ".join(("%X->%X" % (r, got[r])) if isinstance(r, int) else ("%s->%X" % (r, got[r])) for r in sorted(got, key=str))))
        finally:
            img.close()


main()
print("rushki_patterns_test: %s" % ("OK" if not bad else "%d FAILED" % bad))
sys.exit(1 if bad else 0)
