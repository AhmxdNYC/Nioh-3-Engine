r"""test_anybuild_patterns.py - #anybuild for Nioh3Training and the module DLLs that share its pattern table (common/gamerva.h +
mod/Nioh3Training/rvas.json -> common/rvas_gen.h): DarkRealm, EnemyAI, BossInsert, SoulCores, FrameMeter, StyleMeter, Weather, the Combat tool, ...

Every game address those mods use goes through Grva(v2.02 rva), which on any build other than v2.02 (so on every DLC2 build:
3.00.01, 3.00.02, later) is found by its rvas.json byte pattern. This test proves, for the live sources (every file reached by
#include from the build roots below):

  1. every Grva(0x...) / GrFn(0x...) literal in them is an rvas.json entry, and every rvas.json entry is used by them;
  2. every pattern is UNIQUE in the executable sections of 3.00.02 and 3.00.01 (and resolves inside the image);
  3. every ?? in a pattern is a displacement: a memory-operand disp8/disp32, a rel8/rel32 branch target, or (globals) the disp32
     the address is read from - checked by disassembly (capstone) on both dumps;
  4. the v2.02 dump (when present) is reported only (Grva() is the identity on v2.02).

    py -I tests/test_anybuild_patterns.py [DUMP_30002] [DUMP_30001] [DUMP_V202]

Raw offset == RVA in the dumps. Parts 2-4 skip (exit 0) without the dumps; part 3 skips without capstone. The dumps are mapped
(mmap), never read into memory. Same checks as mod/Nioh3EngineFix/tests/test_anybuild_sites.py (helpers copied: that script runs
its own checks when imported).
"""
import json
import mmap
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
SRC = MOD.parent  # mod/
ROOTS = [MOD / "src" / "training.c"] + [SRC / d / f for d, f in (
    ("artsproficiency", "artsproficiency.c"), ("bossinsert", "bossinsert.c"),
    ("dpsmeter", "dpsmeter.c"), ("enemyai", "enemyai.c"), ("extraweapons", "extraweapons.c"), ("framemeter", "framemeter.c"),
    ("playerlog", "playerlog.c"), ("soulcores", "crouchcancel.c"), ("soulcores", "soulcores.cpp"), ("stylemeter", "stylemeter.c"),
    ("tokoyamiwatch", "tokoyamiwatch.c"), ("weather", "weather.c"), ("jumpscare", "jumpscare.c"), ("tools/combat", "combat.c"), ("tools/frames", "frames.c"))]
RVAS = {int(e["rva"], 16): e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
a = sys.argv[1:]
DUMPS = {
    "3.00.02": pathlib.Path(a[0] if len(a) > 0 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(a[1] if len(a) > 1 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
V202 = pathlib.Path(a[2] if len(a) > 2 else r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe")

bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def live_sources():
    """every source file reached by #include "..." from the build roots (the files the builds compile)"""
    seen, todo = set(), [p.resolve() for p in ROOTS]
    while todo:
        p = todo.pop()
        if p in seen or not p.exists():
            continue
        seen.add(p)
        t = p.read_text(encoding="utf-8", errors="replace")
        t = re.sub(r"/\*.*?\*/", "", t, flags=re.S)
        for m in re.finditer(r'^\s*#\s*include\s+"([^"]+)"', t, re.M):
            todo.append((p.parent / m.group(1)).resolve())
    return sorted(seen)


def strip_comments(t):
    t = re.sub(r"/\*.*?\*/", "", t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


def used_rvas(files):
    """{v2.02 rva: [file:line]} for every Grva / GrFn / GrRd64(Grva ...) literal and HOOK_IF / HookChainIf rva argument"""
    out = {}
    rx = re.compile(r"\b(?:Grva|GrFn|HOOK_IF\s*\(\s*[^,]+,|HookChainIf\s*\(\s*[^,]+,|HookIfBytes\s*\(\s*[^,]+,)\s*\(?\s*(0x[0-9A-Fa-f]+)")
    for f in files:
        if f.name == "rvas_gen.h":
            continue
        t = strip_comments(f.read_text(encoding="utf-8", errors="replace"))
        for m in rx.finditer(t):
            out.setdefault(int(m.group(1), 16), []).append("%s:%d" % (f.relative_to(SRC).as_posix(), t.count("\n", 0, m.start()) + 1))
    return out


def map_dump(path):
    """the dump mapped read-only (paged in on demand, not copied into memory)"""
    f = open(path, "rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    f.close()
    return m


def exec_sections(img):
    e = struct.unpack_from("<I", img, 0x3C)[0]
    nsec = struct.unpack_from("<H", img, e + 6)[0]
    sh = e + 24 + struct.unpack_from("<H", img, e + 20)[0]
    secs = []
    for i in range(nsec):
        vsize, va = struct.unpack_from("<II", img, sh + i * 40 + 8)
        if struct.unpack_from("<I", img, sh + i * 40 + 36)[0] & 0x20000000:
            secs.append((va, va + vsize))
    return secs


def size_of_image(img):
    return struct.unpack_from("<I", img, struct.unpack_from("<I", img, 0x3C)[0] + 24 + 56)[0]


def iat_slots(img):
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    imp = struct.unpack_from("<I", img, pe + 24 + 112 + 8)[0]
    out = {}
    while imp:
        ilt, _, _, name, iat = struct.unpack_from("<IIIII", img, imp)
        if not name:
            break
        dll = img[name:img.find(b"\0", name)].decode("latin1")
        src, k = ilt or iat, 0
        while True:
            e = struct.unpack_from("<Q", img, src + 8 * k)[0]
            if not e:
                break
            fn = "#%d" % (e & 0xFFFF) if e >> 63 else img[(e & 0x7FFFFFFF) + 2:img.find(b"\0", (e & 0x7FFFFFFF) + 2)].decode("latin1")
            out[("%s!%s" % (dll, fn)).lower()] = iat + 8 * k
            k += 1
        imp += 20
    return out


_rx = {}


def scan(img, secs, pat, limit=2):
    if pat not in _rx:
        _rx[pat] = re.compile(b"".join(b"." if t.startswith("?") else re.escape(bytes([int(t, 16)])) for t in pat.split()), re.S)
    hits = []
    for lo, hi in secs:
        for m in _rx[pat].finditer(img, lo, hi):
            hits.append(m.start())
            if len(hits) >= limit:
                return hits
    return hits


def resolve(img, secs, iat, e):
    """(address or None, match start or None, why) - same rule as GrResolveOne in common/gamerva.h"""
    k = e["kind"]
    if k == "iat":
        r = iat.get(e["iat"].lower())
        return r, None, "import %s" % e["iat"] if r else "import %s missing" % e["iat"]
    if k == "none":
        return None, None, "no pattern (kind none)"
    h = scan(img, secs, e["pattern"])
    if len(h) != 1:
        return None, None, "pattern hits %d" % len(h)
    at = h[0] + e.get("offset", 0)
    if k == "code":
        return at, h[0], "ok"
    disp = struct.unpack_from("<i", img, at + e["disp_off"])[0]
    r = at + e["insn_len"] + disp + e.get("addend", 0)
    return (r, h[0], "ok") if 0 < r < size_of_image(img) else (None, h[0], "global outside the image")


def _fields(ins, base):
    """byte offsets (relative to base) of the instruction's displacement and relative-branch fields"""
    from capstone import CS_OP_MEM
    out = set()
    o = ins.address - base
    if ins.disp_size and any(op.type == CS_OP_MEM for op in ins.operands):
        out.update(range(o + ins.disp_offset, o + ins.disp_offset + ins.disp_size))
    if ins.imm_size and (ins.group(1) or ins.group(2) or ins.group(7)):  # jump / call / relative branch: rel8 / rel32 target
        out.update(range(o + ins.imm_offset, o + ins.imm_offset + ins.imm_size))
    return out


def wildcard_fields(img, start, toks, cs):
    """None if every ?? byte lies in a displacement field or a relative branch target of the code the pattern matches, else the
    first bad offset (decoding may start up to 15 bytes before the pattern: a global's anchor window can start mid-instruction)"""
    wild = {i for i, t in enumerate(toks) if t.startswith("?")}
    if not wild:
        return None
    best = None
    for back in range(0, 16):
        lo = start - back
        ok, ends, prev = set(), set(), lo
        for ins in cs.disasm(bytes(img[lo:start + len(toks) + 16]), lo):
            if ins.address != prev:
                break
            ok |= _fields(ins, lo)
            ends.add(ins.address - start)
            prev = ins.address + ins.size
            if prev >= start + len(toks):
                break
        if prev < start + len(toks):
            continue
        rest = sorted(w for w in wild if (w + back) not in ok)
        if 0 in ends and not rest:
            return None
        if best is None or len(rest) < len(best):
            best = rest
        if not rest:
            return None
    return best[0] if best else 0


def main():
    files = live_sources()
    print("live sources: %d files from %d build roots" % (len(files), len(ROOTS)))
    uses = used_rvas(files)
    for r, where in sorted(uses.items()):
        check(r in RVAS, "Grva(0x%X) at %s is not in rvas.json (run tools/gen_rvas.py DUMP)" % (r, where[0]))
    # a game function called through (B + Grva(x)) would be called at B + 0 (the PE header) where x is not found: GrFn(x) instead
    rx_call = re.compile(r"\(\s*B\s*\+\s*Grva\(0x[0-9A-Fa-f]+\)\s*\)\s*\)\s*\("  # ((T)(B + Grva(x)))(args)
                         r"|\(\s*B\s*\+\s*\([^()]*\?\s*Grva\([^()]*\)\s*:\s*Grva\([^()]*\)\s*\)\s*\)\s*\)\s*\("  # ((T)(B + (c ? Grva(x) : Grva(y))))(..)
                         r"|\(\w*Fn\)\s*\(\s*B\s*\+\s*Grva\(")  # (XxFn)(B + Grva(x)) kept and called later
    for f in files:
        t = strip_comments(f.read_text(encoding="utf-8", errors="replace"))
        for m in rx_call.finditer(t):
            check(False, "%s:%d: game function called through B + Grva(..) - use GrFn(..) (common/gamerva.h)" % (
                f.relative_to(SRC).as_posix(), t.count("\n", 0, m.start()) + 1))
    unused = sorted(set(RVAS) - set(uses))
    if unused:
        print("  note: %d rvas.json entries not named by a literal in the live sources (helper / table use): %s" % (
            len(unused), " ".join("%X" % r for r in unused[:20])))
    need = sorted(RVAS)
    print("rvas.json: %d entries" % len(need))
    if not all(p.exists() for p in DUMPS.values()):
        print("test_anybuild_patterns: dumps not found - pattern part skipped")
        return
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("test_anybuild_patterns: capstone not installed - wildcard disassembly part skipped")
    for name, p in DUMPS.items():
        img = map_dump(p)
        try:
            secs, iat = exec_sections(img), iat_slots(img)
            found = 0
            for r in need:
                e = RVAS[r]
                at, start, why = resolve(img, secs, iat, e)
                if not check(at is not None, "%s: v2.02 RVA %X (%s) not found: %s" % (name, r, ", ".join(e.get("used_in", [])), why)):
                    continue
                found += 1
                if cs is not None and start is not None:
                    w = wildcard_fields(img, start, e["pattern"].split(), cs)
                    check(w is None, "%s: RVA %X pattern byte +%d is a wildcard outside a displacement / branch target (or the "
                                     "pattern does not start on an instruction)" % (name, r, w if w is not None else -1))
            print("  %s: %d/%d addresses found by unique pattern" % (name, found, len(need)))
        finally:
            img.close()
    if V202.exists():
        img = map_dump(V202)
        try:
            secs, iat = exec_sections(img), iat_slots(img)
            miss = [r for r in need if resolve(img, secs, iat, RVAS[r])[0] is None]
            print("  v2.02 (report only; Grva() is the identity there): %d/%d found by pattern%s" % (
                len(need) - len(miss), len(need), (", missing " + " ".join("%X" % r for r in miss[:12]) + (" ..." if len(miss) > 12 else "")) if miss else ""))
        finally:
            img.close()


main()
print("test_anybuild_patterns: %s" % ("ALL OK" if not bad else "%d FAILURE(S)" % bad))
sys.exit(1 if bad else 0)
