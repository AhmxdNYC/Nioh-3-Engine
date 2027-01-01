r"""test_st_sites.py - Streaming finds its places in the game by itself, on both known game versions (offline).

    py -I tests/test_st_sites.py [DUMP_30002] [DUMP_30001]

  * every rvas.json address resolves by one unique pattern (or import name) on 3.00.02 and 3.00.01, and every ?? in a pattern
    is a displacement or a branch target (disassembly, needs capstone), so another build only changes masked bytes;
  * sites.json (the hook sites as found by hand on 3.00.02): original bytes, call target / import name, unique pattern, and
    each hooked site is one of the rvas.json addresses;
  * the places EngineFix writes (patches.json) and the places Streaming hooks do not hide each other: no pattern of one mod
    covers bytes the other one writes, except at the groups in SHARED: Streaming finds its addresses right after the code is
    unpacked and hooks them after EngineFix is done (start.stage, st_boot_calc.h).

Raw offset == RVA in the dumps. Skips (exit 0) without them."""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

ST = pathlib.Path(__file__).resolve().parent.parent
a = sys.argv[1:]
DUMPS = {
    "3.00.02": pathlib.Path(a[0] if a else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(a[1] if len(a) > 1 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = NEWEST
RVAS = json.loads((ST / "rvas.json").read_text(encoding="utf-8"))["rvas"]
SITES = json.loads((ST / "sites.json").read_text(encoding="utf-8"))
ENGINE = json.loads((ST.parent / "Nioh3EngineFix" / "patches.json").read_text(encoding="utf-8"))
# EngineFix groups that may write at or beside a call LoadStats counts: the loader managers' Sleep, a PSO create call.
# LC writes the same number as Streaming's PropPlaces, which then leaves it alone (propplaces.cpp, InCode)
SHARED = {"LW", "SPR", "LC"}
bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


class Img:
    def __init__(self, path):
        with open(path, "rb") as f:
            self.b = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        pe = self.u32(0x3C)
        n, opt = struct.unpack_from("<H", self.b, pe + 6)[0], struct.unpack_from("<H", self.b, pe + 20)[0]
        self.secs = []
        for i in range(n):
            sh = pe + 24 + opt + 40 * i
            size, va = struct.unpack_from("<II", self.b, sh + 8)
            if self.u32(sh + 36) & 0x20000000:
                self.secs.append((va, va + size))
        self.iat = {}
        imp = self.u32(pe + 24 + 112 + 8)
        while self.u32(imp + 12):
            ilt, dll, iat = self.u32(imp), self.str(self.u32(imp + 12)), self.u32(imp + 16)
            k = 0
            while True:
                e = struct.unpack_from("<Q", self.b, (ilt or iat) + 8 * k)[0]
                if not e:
                    break
                fn = "#%d" % (e & 0xFFFF) if e >> 63 else self.str((e & 0x7FFFFFFF) + 2)
                self.iat[("%s!%s" % (dll, fn)).lower()] = iat + 8 * k
                k += 1
            imp += 20

    def u32(self, at):
        return struct.unpack_from("<I", self.b, at)[0]

    def i32(self, at):
        return struct.unpack_from("<i", self.b, at)[0]

    def str(self, at):
        return self.b[at:self.b.find(b"\0", at)].decode("latin1")

    def find(self, pattern):
        rx = re.compile(b"".join(b"." if t[0] == "?" else re.escape(bytes([int(t, 16)])) for t in pattern.split()), re.S)
        return [m.start() for lo, hi in self.secs for m in rx.finditer(self.b, lo, hi)]

    def resolve(self, e):
        """(address, start of the pattern match)"""
        if e["kind"] == "iat":
            return self.iat.get(e["iat"].lower()), None
        h = self.find(e["pattern"])
        if len(h) != 1:
            return None, None
        at = h[0] + e.get("offset", 0)
        if e["kind"] == "code":
            return at, h[0]
        return at + e["insn_len"] + self.i32(at + e["disp_off"]) + e.get("addend", 0), h[0]


def fixed_bytes(start, pattern):
    return {start + i for i, t in enumerate(pattern.split()) if t[0] != "?"}


def wild_ok(img, start, pattern, cs):
    """every ?? is a displacement or a relative branch target (the pattern may start inside an instruction)"""
    from capstone import CS_OP_MEM
    toks = pattern.split()
    wild = {start + i for i, t in enumerate(toks) if t[0] == "?"}
    end = start + len(toks)
    for lo in range(start, start - 16, -1):
        fields, at, on = set(), lo, lo == start
        for ins in cs.disasm(bytes(img.b[lo:end + 16]), lo):
            at = ins.address + ins.size
            if ins.disp_size and any(o.type == CS_OP_MEM for o in ins.operands):
                fields |= set(range(ins.address + ins.disp_offset, ins.address + ins.disp_offset + ins.disp_size))
            if ins.imm_size and (ins.group(1) or ins.group(2) or ins.group(7)):
                fields |= set(range(ins.address + ins.imm_offset, ins.address + ins.imm_offset + ins.imm_size))
            if at >= end:
                break
        if at >= end and wild <= fields:
            return True
    return not wild


def main():
    if not all(p.exists() for p in DUMPS.values()):
        print("test_st_sites: SKIP - game dumps not found")
        return
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("capstone not installed - wildcard part skipped")
    imgs = {n: Img(p) for n, p in DUMPS.items()}
    found = {}
    for name, img in imgs.items():
        ok = 0
        for e in RVAS:
            at, start = img.resolve(e)
            if not check(at is not None, "%s: %s has no unique match" % (name, e["rva"])):
                continue
            ok += 1
            found[name, e["rva"]] = at, start
            if cs and start is not None:
                check(wild_ok(img, start, e["pattern"], cs), "%s: %s has a wildcard outside a displacement" % (name, e["rva"]))
        print("  %s: %d of %d addresses found" % (name, ok, len(RVAS)))

    img = imgs["3.00.02"]
    known = {at for (n, _), (at, _) in found.items() if n == "3.00.02"}
    for s in SITES["sites"]:
        rva, orig = int(s["rva"], 16), bytes.fromhex(s["orig"])
        check(img.b[rva:rva + len(orig)] == orig, "%s: bytes at %s differ" % (s["id"], s["rva"]))
        check(img.find(s["pattern"]) == [rva - s["offset"]], "%s: pattern is not unique there" % s["id"])
        if "callee" in s:
            check(rva + 5 + img.i32(rva + 1) == int(s["callee"], 16), "%s: calls something else" % s["id"])
        if "iat_name" in s:
            check(rva + 6 + img.i32(rva + 2) == img.iat.get(s["iat_name"].lower()), "%s: not %s" % (s["id"], s["iat_name"]))
        check(rva in known, "%s: %s is not among the rvas.json addresses" % (s["id"], s["rva"]))
    for d in SITES["deps"]:
        b = bytes.fromhex(d["bytes"])
        check(img.b[int(d["rva"], 16):int(d["rva"], 16) + len(b)] == b, "dep %s: bytes differ" % d["rva"])

    # what the two mods write, and the exact bytes each one's patterns need
    ef = {}
    for s in ENGINE["sites"]:
        if s["kind"] != "check":
            ef.update({int(s["rva"], 16) + i: s for i in range(s["len"])})
    codes = [e for e in RVAS if e["kind"] == "code" and (at := found.get(("3.00.02", e["rva"])))]
    hit = {}
    for e in RVAS:
        start = found.get(("3.00.02", e["rva"]), (0, None))[1]
        if start is not None:
            for g in {ef[b]["group"] for b in fixed_bytes(start, e["pattern"]) if b in ef}:
                hit.setdefault(g, []).append(e["rva"])
    for g, rs in sorted(hit.items()):
        check(g in SHARED, "EngineFix group %s writes inside the pattern of %s" % (g, ", ".join(rs)))
    # Streaming hooks a 5 or 6 byte call at its code addresses; the ones it only calls or checks are included too
    ours = {found["3.00.02", e["rva"]][0] + i: e["rva"] for e in codes for i in range(6 if img.b[found["3.00.02", e["rva"]][0]] == 0xFF else 5)}
    for s in ENGINE["sites"]:
        if s["kind"] == "vptr" or s["group"] in SHARED or not s.get("pattern"):
            continue
        need = fixed_bytes(int(s["rva"], 16) - s["offset"], s["pattern"])
        rs = sorted({ours[b] for b in need if b in ours})
        check(not rs, "EngineFix site %s needs bytes Streaming may write (%s)" % (s["id"], ", ".join(rs)))
    print("  %d hook sites checked, shared with EngineFix: %s" % (len(SITES["sites"]), {g: hit[g] for g in sorted(hit)} or "none"))



def late_switches():
    """PageMaps reads the count of mapping calls at +488h: every place that hands a call to the list of batches (+478h, +468h taken) counts it
    there, on every version. PropPlaces and NearFirst are off as shipped, and off, PropPlaces leaves before it changes anything."""
    for name, path in DUMPS.items():
        if not path.exists():
            continue
        b = Img(path).b
        at = [m.start() for m in re.finditer(re.escape(bytes.fromhex("48FF8388040000")), b)]
        check(at and all(bytes.fromhex("48FF8368040000") in b[x - 0x30:x] and bytes.fromhex("488B8378040000") in b[x - 0x30:x] for x in at),
              "%s: +488h is not the count of mapping calls" % name)
    ini = (ST / "Nioh3Streaming.ini").read_text(encoding="utf-8")
    for key in ("PropPlaces", "NearFirst"):
        check(re.search(r"(?m)^%s = 0\s*$" % key, ini), key + " is not off as shipped")
    start = (ST / "propplaces.cpp").read_text(encoding="utf-8").split("void Start(", 1)[1]
    off = start.index("    if (!g_want) return;")
    check(all(start.index(w) > off for w in ("AllocNear", "FrozenWriteBytes", "CreateThread", "VirtualProtect")), "PropPlaces = 0 installs something")


main()
late_switches()
print("test_st_sites: %s" % ("ALL OK" if not bad else "%d FAILURE(S)" % bad))
sys.exit(1 if bad else 0)
