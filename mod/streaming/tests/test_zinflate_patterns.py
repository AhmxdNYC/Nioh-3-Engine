r"""test_zinflate_patterns.py - [Patches] Inflate on the DLC2 builds (../zinflate.cpp, #load-opt): the displacement-masked
wrapper bodies (Body::dlc2) are unique in the executable code of 3.00.02 and 3.00.01, sit exactly where Grva puts the v2.02
RVA (rvas.json pattern), wildcard only displacements (every ?? run is one rip-relative disp32 or one rel32 to outside the
function; checked by disassembly when capstone is installed), the _C checksum call at +B1h reaches the checksum leaf, and the
7 call sites (zinflate.h kSites) resolve uniquely and are E8 calls to their wrapper.

    py -I tests/test_zinflate_patterns.py [NEW_DUMP] [OLD_DUMP]

Raw offset == RVA in the dumps. Skips (exit 0) without the dumps.
"""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
SRC = (MOD / "zinflate.cpp").read_text(encoding="utf-8")
HDR = (MOD / "zinflate.h").read_text(encoding="utf-8")
RVAS = {int(e["rva"], 16): e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
DUMPS = {
    "3.00.02": pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = NEWEST

bad = 0


def map_dump(path):
    """the dump mapped read-only (paged in on demand, not copied into memory); close it when done"""
    f = open(path, "rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    f.close()
    return m


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def bodies():
    out = {}
    for m in re.finditer(r"constexpr Body (\w+)\s*=\s*\{(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+),[^,]+,[^,]+,(.*?)\};", SRC, re.S):
        body = re.sub(r"//[^\n]*", "", m.group(4))  # the trailing comment after the FNVs
        out[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16), "".join(re.findall(r"\"([^\"]*)\"", body)).split())
    return out


def exec_sections(img):
    e = struct.unpack_from("<I", img, 0x3C)[0]
    nsec = struct.unpack_from("<H", img, e + 6)[0]
    opt = struct.unpack_from("<H", img, e + 20)[0]
    sh = e + 24 + opt
    secs = []
    for i in range(nsec):
        vsize, va = struct.unpack_from("<II", img, sh + i * 40 + 8)
        ch = struct.unpack_from("<I", img, sh + i * 40 + 36)[0]
        if ch & 0x20000000:
            secs.append((va, va + vsize))
    return secs


def to_re(toks):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in toks), re.S)


def find_all(img, secs, toks, limit=4):
    rx = to_re(toks)
    hits = []
    for lo, hi in secs:
        for m in rx.finditer(img, lo, hi):
            hits.append(m.start())
            if len(hits) >= limit:
                return hits
    return hits


def resolve(img, secs, rva):
    e = RVAS.get(rva)
    if not e or e["kind"] != "code":
        return None
    h = find_all(img, secs, e["pattern"].split(), 2)
    return h[0] + int(e.get("offset", 0)) if len(h) == 1 else None


def wild_runs(toks):
    runs, i = [], 0
    while i < len(toks):
        if toks[i] == "??":
            j = i
            while j < len(toks) and toks[j] == "??":
                j += 1
            runs.append((i, j - i))
            i = j
        else:
            i += 1
    return runs


try:
    import capstone
    from capstone import x86 as cx86
except ImportError:
    capstone = None


def disp_fields(img, start, length):
    """(offset, 4) of every rip-relative disp32 and every rel32 that leaves [start, start+length)."""
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    out, end = set(), start
    for ins in md.disasm(img[start:start + length], start):
        if ins.address >= start + length:
            break
        for op in ins.operands:
            if op.type == cx86.X86_OP_MEM and op.mem.base == cx86.X86_REG_RIP:
                out.add((ins.address - start + ins.disp_offset, ins.disp_size))
        if (ins.group(capstone.CS_GRP_CALL) or ins.group(capstone.CS_GRP_JUMP)) and ins.imm_size == 4 and ins.operands and \
                ins.operands[0].type == cx86.X86_OP_IMM and not (start <= ins.operands[0].imm < start + length):
            out.add((ins.address - start + ins.imm_offset, 4))
        end = ins.address + ins.size
    return out, end == start + length


def main():
    if not all(p.exists() for p in DUMPS.values()):
        print("test_zinflate_patterns: SKIP (dumps not found)")
        return 0
    bs = bodies()
    check(set(bs) == {"kWrapA", "kWrapC", "kSumC"}, "Body table in zinflate.cpp: %s" % sorted(bs))
    m = re.search(r"kWrapCSumCall\s*=\s*(0x[0-9A-Fa-f]+)", SRC)
    sum_call = int(m.group(1), 16) if m else None
    check(sum_call is not None, "kWrapCSumCall not found")
    sites = [(int(a, 16), int(w)) for a, w in re.findall(r"\{(0x[0-9A-Fa-f]+),\s*(\d)\}", HDR.split("kSites[kNSites] =", 1)[1].split(";", 1)[0])]
    wraps = [int(x, 16) for x in re.search(r"kWrapRva\[3\]\s*=\s*\{([^}]*)\}", HDR).group(1).replace(" ", "").split(",")]
    check(len(sites) == 7 and len(wraps) == 3, "kSites / kWrapRva in zinflate.h")
    for name, (rva, ln, toks) in sorted(bs.items()):
        check(len(toks) == ln, "%s: pattern has %d bytes, body length 0x%X" % (name, len(toks), ln))
        check(toks[0] != "??" and all(t == "??" or re.fullmatch(r"[0-9A-F]{2}", t) for t in toks), "%s: bad token" % name)
        check(all(n == 4 for _, n in wild_runs(toks)), "%s: a wildcard run is not 4 bytes (disp32 / rel32)" % name)
    for build, path in DUMPS.items():
        img = map_dump(path)
        secs = exec_sections(img)
        at = {}
        for name, (rva, ln, toks) in sorted(bs.items()):
            hits = find_all(img, secs, toks)
            g = resolve(img, secs, rva)
            at[name] = g
            check(len(hits) == 1, "%s %s: %d matches in the executable code (want 1)" % (build, name, len(hits)))
            check(g is not None and hits[:1] == [g], "%s %s: match %s != Grva(0x%X) %s" % (build, name, [hex(h) for h in hits],
                                                                                        rva, hex(g) if g else None))
            if capstone and g is not None:
                fields, whole = disp_fields(img, g, ln)
                check(whole, "%s %s: disassembly does not end on the body length" % (build, name))
                runs = set(wild_runs(toks))
                check(runs == fields, "%s %s: wildcards %s != displacement fields %s" % (build, name, sorted(runs - fields),
                                                                                        sorted(fields - runs)))
            print("%s %-6s at +%X: unique, = Grva(0x%X), %d displacement bytes masked" % (build, name, g or 0, rva,
                                                                                         toks.count("??")))
        c, s = at.get("kWrapC"), at.get("kSumC")
        if c and s and sum_call is not None:
            e8 = c + sum_call
            tgt = e8 + 5 + struct.unpack_from("<i", img, e8 + 1)[0]
            check(img[e8] == 0xE8 and tgt == s, "%s: _C +0x%X is not an E8 to the checksum leaf (+%X -> +%X)" % (build, sum_call, s, tgt))
        wr = [at.get("kWrapA"), None, at.get("kWrapC")]
        n_ok = 0
        for rva, w in sites:
            p = resolve(img, secs, rva)
            want = wr[w] if wr[w] else resolve(img, secs, wraps[w])
            good = p is not None and want is not None and img[p] == 0xE8 and p + 5 + struct.unpack_from("<i", img, p + 1)[0] == want
            n_ok += good
            check(good, "%s: call site 0x%X (wrapper %d) is not a unique E8 to +%s" % (build, rva, w, hex(want) if want else None))
        print("%s call sites: %d/%d are E8 calls to their wrapper" % (build, n_ok, len(sites)))
    if not capstone:
        print("(capstone not installed: wildcard runs checked by length only)")
    print("test_zinflate_patterns: %s" % ("%d FAILED" % bad if bad else "ALL OK"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
