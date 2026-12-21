r"""gen_dep_patterns.py - make patches.json "deps" findable on other game builds (GH #330).

    py -I tools/gen_dep_patterns.py NEW_DUMP OLD_DUMP [--groups G1,G2] [--write]

NEW_DUMP = decrypted 3.00.02 image (the build patches.json was derived from), OLD_DUMP = another decrypted build
(3.00.01 day one, stamp 6B1FC343). On the known build the mod still checks every dep at its fixed RVA (unchanged). On any
other build a dep is found by its pattern instead:
  code dep  "pattern" + "poff": the dep bytes with rip-relative displacements and rel32 branch targets wildcarded (plus
            a few neighbouring instructions until it is unique); the dep starts poff bytes into the pattern.
  data dep  (outside the executable sections, e.g. an .rdata constant) "anchor": the RVA of the group's code dep whose
            rip-relative operand points at it, "disp_off"/"insn_len" of that instruction; the bytes stay exact.
A pattern is written only when it matches EXACTLY ONCE in both dumps and every wildcarded field means the same thing in
both: a call/jump target is the same function (its own unique pattern, or the same copy among identical twins) and a
rip-relative data operand is the same global (an independent reference outside the dep) or an .rdata constant with the
same 16 bytes. A dep that fails keeps no pattern: its group stays skipped on other builds, as before.
Without --write: report only. tests/test_dep_patterns.py re-checks the written patterns over both dumps.
"""
import importlib.util
import json
import pathlib
import struct
import sys

import capstone

MOD = pathlib.Path(__file__).resolve().parent.parent
ROOT = MOD.parent.parent
_spec = importlib.util.spec_from_file_location("derive_sites", ROOT / "mod/Nioh3BossRematch/tools/derive_sites.py")
ds = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ds)
md = ds.md
X86 = capstone.x86


class Img:
    def __init__(self, path):
        self.b = pathlib.Path(path).read_bytes()
        self.secs = ds.exec_sections(self.b)
        pe = struct.unpack_from("<I", self.b, 0x3C)[0]
        self.stamp = struct.unpack_from("<I", self.b, pe + 8)[0]
        n = struct.unpack_from("<H", self.b, pe + 6)[0]
        sh = pe + 24 + struct.unpack_from("<H", self.b, pe + 20)[0]
        self.named = []
        for i in range(n):
            o = sh + 40 * i
            vs, va = struct.unpack_from("<II", self.b, o + 8)
            self.named.append((self.b[o:o + 8].rstrip(b"\0").decode("latin1"), va, vs))

    def sec(self, a):
        return next((nm for nm, va, vs in self.named if va <= a < va + vs), None)

    def func_of(self, a):
        """(begin, end) of the .pdata RUNTIME_FUNCTION that contains a, or None"""
        if not hasattr(self, "_pdata"):
            pe = struct.unpack_from("<I", self.b, 0x3C)[0]
            va, size = struct.unpack_from("<II", self.b, pe + 24 + 112 + 3 * 8)  # IMAGE_DIRECTORY_ENTRY_EXCEPTION
            self._pdata = [struct.unpack_from("<II", self.b, va + 12 * i) for i in range(size // 12)]
        lo, hi = 0, len(self._pdata) - 1
        while lo <= hi:
            m = (lo + hi) // 2
            b, e = self._pdata[m]
            if a < b:
                hi = m - 1
            elif a >= e:
                lo = m + 1
            else:
                return b, e
        return None

    def insn_start(self, a):
        """#292: start of the instruction that contains a (linear decode from its function's .pdata start); a when unknown"""
        f = self.func_of(a)
        if not f:
            return a
        p = f[0]
        while p <= a:
            i = next(md.disasm(self.b[p:p + 15], p), None)
            if i is None:
                return a
            if p <= a < p + i.size:
                return p
            p += i.size
        return a

    def is_exec(self, a):
        return any(va <= a < va + vs for va, vs in self.secs)

    def count(self, pat, limit=3):
        return ds.count(self.b, self.secs, pat, limit)


def insns(img, a, end):
    out = []
    while a < end:
        i = next(md.disasm(img[a:a + 15], a), None)
        if i is None:
            return None
        out.append(i)
        a += i.size
    return out


def fields(img, a, end):
    """(insn, field_rva, kind, target) for every rip-relative disp32 / rel32 branch in [a, end)"""
    out = []
    for i in insns(img, a, end) or []:
        if i.disp_size and any(op.type == X86.X86_OP_MEM and op.mem.base == X86.X86_REG_RIP for op in i.operands):
            out.append((i, i.address + i.disp_offset, "data", i.address + i.size + struct.unpack_from("<i", img, i.address + i.disp_offset)[0]))
        if (i.group(capstone.CS_GRP_CALL) or i.group(capstone.CS_GRP_JUMP)) and i.imm_size == 4 and i.operands \
                and i.operands[0].type == X86.X86_OP_IMM:
            out.append((i, i.address + i.imm_offset, "code", i.operands[0].imm))
    return out


class Rel:
    def __init__(self, new, old):
        self.N, self.O = new, old
        self._code = {}

    def pattern(self, rva, n):
        """pattern covering [rva, rva+n) unique in both builds: (pat, poff, old_rva) or None"""
        for extra in range(0, 129, 8):
            for back in (0, 8, 16, 24, 32, 48, 64):
                s = rva
                if back:
                    s = next((c for c in range(rva - back, rva) if (lambda ins: ins is not None and sum(x.size for x in ins) == rva - c)(insns(self.N.b, c, rva))), None)
                    if s is None:
                        continue
                pat = ds.wild_mask(self.N.b, s, (rva - s) + n + extra)
                if not pat or len(pat) < (rva - s) + n or sum(b is not None for b in pat) < 8:
                    continue
                hn = self.N.count(pat)
                if len(hn) != 1 or hn[0] != s:
                    continue
                ho = self.O.count(pat)
                if len(ho) == 1:
                    return pat, rva - s, ho[0] + (rva - s)
        return None

    def code_peer(self, t):
        if t in self._code:
            return self._code[t]
        r = None
        for n in range(16, 161, 8):
            pat = ds.wild_mask(self.N.b, t, n)
            if not pat or sum(b is not None for b in pat) < 8 or len(self.N.count(pat)) != 1:
                continue
            ho = self.O.count(pat)
            r = ho[0] if len(ho) == 1 else None
            break
        if r is None:  # identical twin functions: same copy index among an equal number of copies
            pat = ds.wild_mask(self.N.b, t, 160)
            if pat:
                hn, ho = self.N.count(pat, 5), self.O.count(pat, 5)
                if 2 <= len(hn) == len(ho) <= 4 and t in hn:
                    r = ho[hn.index(t)]
        self._code[t] = r
        return r

    def data_peer(self, t, lo, hi):
        for p in ds.find_refs(self.N.b, self.N.secs, t)[:40]:
            if lo <= p < hi:
                continue
            i = ds.insn_at_disp(self.N.b, p)
            if not i:
                continue
            a = self.code_peer(i.address)
            if a is None:
                continue
            q = a + (p - i.address)
            return q + 4 + struct.unpack_from("<i", self.O.b, q)[0]
        return None

    def private_global(self, t, ot, rva, n, orva):
        """#292 (PD 426470): a writable global that only this code reads and writes has no outside reference to compare.
        Same meaning when, in BOTH builds, every rip-relative reference to it lies inside the dep's span, every data field of
        the dep that points at t (NEW) points at the one same address ot (OLD), and both sit in a writable section."""
        if self.N.sec(t) != ".data" or self.O.sec(ot) != ".data":
            return False
        if any(not rva <= p < rva + n for p in ds.find_refs(self.N.b, self.N.secs, t)):
            return False
        if any(not orva <= p < orva + n for p in ds.find_refs(self.O.b, self.O.secs, ot)):
            return False
        for ins, fo, kind, tt in fields(self.N.b, rva, rva + n):
            if kind == "data" and tt == t:
                q = orva + (fo - rva)
                if orva + (ins.address + ins.size - rva) + struct.unpack_from("<i", self.O.b, q)[0] != ot:
                    return False
        return True

    def same_meaning(self, rva, n, orva):
        bad = []
        for ins, fo, kind, t in fields(self.N.b, rva, rva + n):
            if kind == "code" and rva <= t < rva + n:
                continue
            q = orva + (fo - rva)
            ot = orva + (ins.address + ins.size - rva) + struct.unpack_from("<i", self.O.b, q)[0]
            if kind == "code":
                peer = self.code_peer(t)
            else:
                peer = self.data_peer(t, rva, rva + n)
                if peer is None and self.N.sec(t) == ".rdata" and self.O.sec(ot) == ".rdata" and self.N.b[t:t + 16] == self.O.b[ot:ot + 16]:
                    peer = ot
                if peer is None and self.private_global(t, ot, rva, n, orva):
                    peer = ot
            if peer != ot:
                bad.append("%s %X -> %X (expected %s)" % (kind, t, ot, "?" if peer is None else "%X" % peer))
        return bad


def dep_bytes(img, d):
    rva = int(d["rva"], 16)
    return bytes(int(x, 16) for x in d["bytes"].split()) if "bytes" in d else img.b[rva:rva + int(d["len"])]


def derive(rel, deps, d):
    """fields to add to dep d, or (None, why)"""
    rva = int(d["rva"], 16)
    b = dep_bytes(rel.N, d)
    if rel.N.b[rva:rva + len(b)] != b:
        return None, "3.00.02 dump bytes differ from patches.json"
    if not rel.N.is_exec(rva):  # data dep: reached through the group's own code dep
        for e in deps:
            if e["group"] != d["group"] or e is d or not rel.N.is_exec(int(e["rva"], 16)):
                continue
            er = int(e["rva"], 16)
            for ins, fo, kind, t in fields(rel.N.b, er, er + len(dep_bytes(rel.N, e))):
                if kind == "data" and t == rva:
                    return {"anchor": "0x%X" % ins.address, "disp_off": ins.disp_offset, "insn_len": ins.size}, None
        return None, "data dep without a code dep that references it"
    # #292 (RD E82CC): a dep may start inside an instruction (its first byte is the tail of the one before); decode, mask
    # and compare from that instruction's start so its operand fields are seen for what they are
    s = rel.N.insn_start(rva)
    lead = rva - s
    if insns(rel.N.b, s, rva + len(b)) is None:
        return None, "not decodable"
    got = rel.pattern(s, lead + len(b))
    if not got:
        return None, "no pattern unique in both builds"
    pat, poff, orva = got
    bad = rel.same_meaning(s, lead + len(b), orva)
    if bad:
        return None, "meaning differs on the other build: " + "; ".join(bad)
    return {"pattern": ds.to_str(pat), "poff": poff + lead}, None


def image_base(img):
    pe = struct.unpack_from("<I", img.b, 0x3C)[0]
    return struct.unpack_from("<Q", img.b, pe + 24 + 24)[0]


def aligned_ptrs(img, target):
    needle, out, pos = struct.pack("<Q", image_base(img) + target), [], 0
    while True:
        pos = img.b.find(needle, pos)
        if pos < 0:
            return out
        if pos % 8 == 0 and not img.is_exec(pos):
            out.append(pos)
        pos += 1


def derive_vptr(rel, s):
    """vptr site (an .rdata vtable slot): pattern of the function the slot points at; on another build the slot is
    the only aligned pointer to that function outside code. (fields, None) or (None, why)"""
    t = int(s["vtarget"], 16)
    for n in range(16, 161, 8):
        pat = ds.wild_mask(rel.N.b, t, n)
        if not pat or sum(b is not None for b in pat) < 8 or rel.N.count(pat) != [t]:
            continue
        ho = rel.O.count(pat)
        if len(ho) != 1:
            return None, "function pattern not unique on the other build"
        if aligned_ptrs(rel.N, t) != [int(s["rva"], 16)] or len(aligned_ptrs(rel.O, ho[0])) != 1:
            return None, "slot is not the only pointer to the function"
        return {"pattern": ds.to_str(pat), "offset": 0}, None
    return None, "no unique function pattern"


def site_hit(img, s):
    """match start of site s's pattern in img (unique) or None"""
    h = img.count(ds_pat(s["pattern"]))
    return h[0] if len(h) == 1 else None


def ds_pat(p):
    return [None if t.startswith("?") else int(t, 16) for t in p.split()]


def derive_callee(rel, deps, s):
    """#292: a call / jmp site whose cave checks the original callee ("callee") gets that function's own pattern when no
    pattern-backed dep of the group sits at it. Written only when the function pattern is unique in both builds AND the
    site's rel32 on the other build reaches exactly that match. (fields, None) / (None, why) / ({}, None) = not needed"""
    t = int(s["callee"], 16)
    if any(d["group"] == s["group"] and int(d["rva"], 16) == t and "pattern" in d for d in deps):
        return {}, None  # the mod finds it through the dep (patcher::ExpectedCallee)
    hn, ho = site_hit(rel.N, s), site_hit(rel.O, s)
    if hn is None or ho is None:
        return None, "site pattern not unique"
    at = int(s.get("call_at", 0)) + int(s["offset"])
    def tgt(img, h):
        a = h + at
        return a + 5 + struct.unpack_from("<i", img.b, a + 1)[0] if img.b[a] in (0xE8, 0xE9) else None
    if tgt(rel.N, hn) != t:
        return None, "site does not reach the callee on 3.00.02"
    ot = tgt(rel.O, ho)
    for n in range(16, 161, 8):
        pat = ds.wild_mask(rel.N.b, t, n)
        if not pat or sum(b is not None for b in pat) < 12 or rel.N.count(pat) != [t]:
            continue
        got = rel.O.count(pat)
        if got != [ot]:
            return None, "callee pattern does not match the other build's call target (%s vs %X)" % (got, ot or 0)
        return {"callee_pattern": ds.to_str(pat)}, None
    return None, "no unique callee pattern"


def main(argv):
    args = [a for a in argv if not a.startswith("--")]
    groups = next((a.split("=", 1)[1].split(",") for a in argv if a.startswith("--groups=")), None)
    rel = Rel(Img(args[0]), Img(args[1]))
    path = MOD / "patches.json"
    doc = json.loads(path.read_text(encoding="utf-8"))
    deps = doc["deps"]
    ok = 0
    report = []
    for d in deps:
        if groups and d["group"] not in groups:
            continue
        for k in ("pattern", "poff", "anchor", "disp_off", "insn_len"):
            d.pop(k, None)
        add, why = derive(rel, deps, d)
        if add:
            d.update(add)
            ok += 1
        report.append({"group": d["group"], "rva": d["rva"], "ok": bool(add), "why": why or ""})
        print("%-6s %9s %s" % (d["group"], d["rva"], "OK" if add else "SKIP " + why), flush=True)
    # anchors must point at a dep that itself got a pattern
    for d in deps:
        if "anchor" in d and not any(e["group"] == d["group"] and int(e["rva"], 16) == int(d["anchor"], 16) and "pattern" in e for e in deps):
            print("%-6s %9s SKIP anchor dep has no pattern" % (d["group"], d["rva"]))
            for k in ("anchor", "disp_off", "insn_len"):
                d.pop(k)
            ok -= 1
    print("%d deps relocatable" % ok)
    for st in doc["sites"]:
        if st["kind"] != "vptr" or (groups and st["group"] not in groups):
            continue
        st.pop("pattern", None)
        st.pop("offset", None)
        add, why = derive_vptr(rel, st)
        if add:
            st.update(add)
        print("vptr %-6s %9s %s" % (st["id"], st["rva"], "OK" if add else "SKIP " + why))
    for st in doc["sites"]:  # #292: expected callees by their own pattern on other builds
        if st["kind"] not in ("call", "jmp") or "callee" not in st or (groups and st["group"] not in groups):
            continue
        st.pop("callee_pattern", None)
        add, why = derive_callee(rel, deps, st)
        if add:
            st.update(add)
        print("callee %-6s %9s %s" % (st["id"], st["callee"], "OK" if add else "via dep" if add == {} else "SKIP " + why))
    if "--write" in argv:
        path.write_text(json.dumps(doc, indent=2, ensure_ascii=False), encoding="utf-8", newline="\n")
        print("patches.json updated")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
