r"""test_anybuild_sites.py - #anybuild: every feature that used to refuse an "unknown build" now runs on any exe with the DLC2
layout when its fixed addresses are found by byte pattern (gamerva::SitesOk in mod/shared/gamerva.h). This test checks, for
every source file named in a SitesOk(...) gate or a kAnyBuild...[] file list:

  1. the file exists (src/ or a feature folder) and rvas.json used_in lists exactly the fixed RVAs the file uses
     (tools/check_fixed_rvas.py scan + every rvas.json RVA the file or its local headers name), so the runtime per-file
     table (rvas_gen.h kUses) covers the whole feature;
  2. every one of those rvas.json patterns is UNIQUE in the executable sections of 3.00.02 and 3.00.01 (and resolves);
  3. every ?? in those patterns is a displacement: a rip-relative disp32, a rel8/rel32 branch target or (globals) the
     disp32 the address is read from - checked by disassembly (capstone) on both dumps;
  4. the v2.02 dump (when present) is reported, not failed: SitesOk refuses pre-DLC2 exes (the DLC2 field offsets).

    py -I tests/test_anybuild_sites.py [DUMP_30002] [DUMP_30001] [DUMP_V202]

Raw offset == RVA in the dumps. Parts 2-4 skip (exit 0) without the dumps; part 3 skips without capstone.
"""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
ROOT = MOD.parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns  # noqa: E402
import check_fixed_rvas  # noqa: E402

FEATURES = check_fixed_rvas.EF_FEATURES
RVAS = {int(e["rva"], 16): e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
a = sys.argv[1:]
DUMPS = {
    "3.00.02": pathlib.Path(a[0] if len(a) > 0 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(a[1] if len(a) > 1 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = NEWEST
V202 = pathlib.Path(a[2] if len(a) > 2 else r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe")

# The features that also run on game 2.02, by the source file that names their addresses: every one has to be found there, at its own place
# (a row's key), by its own pattern or by its "older" one.
ON_202 = ["padguard.cpp", "padguard_cave.h", "padguard_inline.h", "bannerguard.h", "devresetguard.h", "padmaplock_core.h",
          "cbvupload.cpp", "dxb_pack.cpp", "unfocused.cpp", "loadonly.cpp", "psojournal_prewarm.cpp", "psojournal_internal.h",
          "ef_present.cpp", "ef_fgstate.cpp", "kicklimit.cpp", "rebar.cpp", "vfxlatch.cpp", "gridfast.cpp", "uimirror.cpp",
          "bootnotice.cpp", "charhelp_sites.h", "poolopt.cpp"]

bad = 0


def map_dump(path):
    """the dump mapped read-only (paged in on demand, not copied into memory)"""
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


def sources():
    for d in [MOD / "src"] + [MOD.parent / f for f in FEATURES]:
        for p in d.rglob("*"):
            if p.suffix in (".cpp", ".h", ".c") and "tests" not in p.parts and "build" not in p.parts:
                if d.name == "src" and check_fixed_rvas.stale_ef_copy(p):
                    continue
                yield p


def gated_files():
    """{file name: [gate locations]} from SitesOk(known, "f.cpp", ...) and kAnyBuild*[] = {"a.cpp", "b.h", nullptr}"""
    out = {}
    for p in sources():
        t = p.read_text(encoding="utf-8", errors="replace")
        rel = p.relative_to(ROOT).as_posix()
        for m in re.finditer(r"\bSitesOk\s*\([^,()]*(?:\([^()]*\))?[^,()]*,\s*\"([^\"]+)\"", t):
            out.setdefault(m.group(1), []).append("%s:%d" % (rel, t.count("\n", 0, m.start()) + 1))
        for m in re.finditer(r"\bkAnyBuild\w*\s*\[\s*\]\s*=\s*\{([^}]*)\}", t):
            for f in re.findall(r"\"([^\"]+)\"", m.group(1)):
                out.setdefault(f, []).append("%s:%d" % (rel, t.count("\n", 0, m.start()) + 1))
    return out


def file_uses():
    """{file name: set of v2.02 RVAs} the live EngineFix sources use (the same scan gen_rvas.py turns into used_in)"""
    uses, _ = check_fixed_rvas.scan()
    out = {}
    for u in uses:
        where = u.get("used_at", "%s:%d" % (u["file"], u["line"]))
        if u["kind"] == "bound" or "replayprof_names.h" in u["file"] or check_fixed_rvas.owner(where) != "Nioh3EngineFix":
            continue
        out.setdefault(where.rsplit(":", 1)[0].rsplit("/", 1)[-1], set()).add(u["rva"])
    for f, rs in check_fixed_rvas.mentions("Nioh3EngineFix", set(RVAS)).items():  # Grva(kSite) in a variable, tables, ...
        if f != "replayprof_names.h":
            out.setdefault(f, set()).update(rs)
    return out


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
    """(address or None, match start or None, why)"""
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
    return at + e["insn_len"] + disp + e.get("addend", 0), h[0], "ok"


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
    """None if every ?? byte lies in a displacement field (memory operand disp8/disp32, rip-relative or not) or a relative
    branch target of the code the pattern matches, else the first bad offset. The pattern may start inside an instruction
    (a global's anchor window): decoding starts up to 15 bytes earlier, at the first offset that lands on the pattern
    start or runs through it on instruction boundaries."""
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
    global bad
    gates = gated_files()
    print("SitesOk gates name %d source files" % len(gates))
    uses = file_uses()
    real = {p.name for p in sources()}
    need = {}
    for f, where in sorted(gates.items()):
        if not check(f in real, "%s (gate at %s): no such EngineFix source file" % (f, where[0])):
            continue
        listed = {r for r, e in RVAS.items() if f in e.get("used_in", [])}
        used = uses.get(f, set())
        check(listed == used, "%s: rvas.json used_in %d RVAs, the source uses %d (run tools/gen_rvas.py): missing %s extra %s" % (
            f, len(listed), len(used), " ".join("%X" % r for r in sorted(used - listed)), " ".join("%X" % r for r in sorted(listed - used))))
        check(all(r in RVAS for r in used), "%s: a used RVA is not in rvas.json" % f)
        for r in used:
            need.setdefault(r, set()).add(f)
    print("gated files use %d distinct fixed RVAs" % len(need))
    if not all(p.exists() for p in DUMPS.values()):
        print("test_anybuild_sites: dumps not found - pattern part skipped")
        return
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("test_anybuild_sites: capstone not installed - wildcard disassembly part skipped")
    for name, p in DUMPS.items():
        img = map_dump(p)
        secs, iat = exec_sections(img), iat_slots(img)
        found = 0
        for r in sorted(need):
            e = RVAS[r]
            at, start, why = resolve(img, secs, iat, e)
            if not check(at is not None, "%s: v2.02 RVA %X (%s) not found: %s" % (name, r, ", ".join(sorted(need[r])), why)):
                continue
            found += 1
            if cs is not None and start is not None:
                w = wildcard_fields(img, start, e["pattern"].split(), cs)
                check(w is None, "%s: RVA %X pattern byte +%d is a wildcard outside a displacement / branch target (or the pattern "
                                 "does not start on an instruction)" % (name, r, w if w is not None else -1))
        print("  %s: %d/%d addresses of the gated features found by unique pattern" % (name, found, len(need)))
    if V202.exists():
        img = map_dump(V202)
        secs, iat = exec_sections(img), iat_slots(img)
        miss = sorted(r for r in need if resolve(img, secs, iat, RVAS[r])[0] is None)
        print("  v2.02 (report only): %d/%d found by the pattern of 3.00%s" % (
            len(need) - len(miss), len(need), (", others " + " ".join("%X" % r for r in miss[:12]) + (" ..." if len(miss) > 12 else "")) if miss else ""))
        on_202(img, secs, iat, uses)
        anybuild_patterns.DUMPS, anybuild_patterns.V202 = DUMPS, V202
        anybuild_patterns.check_older(RVAS.values(), cs)
        bad += anybuild_patterns.bad


def on_202(img, secs, iat, uses):
    n = 0
    for f in ON_202:
        check(uses.get(f), "%s: no address used there (ON_202)" % f)
        for r in sorted(uses.get(f, ())):
            e, at = RVAS[r], None
            for p in [e, *e.get("older", [])]:  # the second only when the first is nowhere, like the mod
                if e["kind"] == "iat" or at is None and (p is e or not scan(img, secs, e["pattern"])):
                    at = resolve(img, secs, iat, {**e, **p})[0]
            check(at is not None and at == r if e["kind"] != "iat" else at, "2.02: %s: %X is %s" % (f, r, "missing" if at is None else "found at %X" % at))
            n += 1
        t = next(p for p in sources() if p.name == f).read_text(encoding="utf-8")
        for m in re.finditer(r"FieldAt kFields\[\] = \{(.*?)\n?\};", t, re.S):  # shared/older_layout.h: the numbers in the game's own code
            for rva, at, size, want in re.findall(r"\{(0x[0-9A-F]+), (\d+), ([14]), (0x[0-9A-F]+)\}", m.group(1)):
                a = int(rva, 16) + int(at)
                got = int.from_bytes(img[a:a + int(size)], "little")
                check(got == int(want, 16), "2.02: %s: the field at %s is +%X, the feature uses +%s" % (f, rva, got, want))
                n += 1
    print("  2.02: %d addresses and fields of %d files right" % (n, len(ON_202)))


main()
print("test_anybuild_sites: %s" % ("ALL OK" if not bad else "%d FAILURE(S)" % bad))
sys.exit(1 if bad else 0)
