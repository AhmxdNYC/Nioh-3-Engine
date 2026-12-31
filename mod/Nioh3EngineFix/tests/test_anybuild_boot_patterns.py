r"""test_anybuild_boot_patterns.py - #anybuild (anyb/ui): the patches.json sites / deps and boot-time code patterns that the
dllmain gates now use on any DLC2 build (not only 3.00.02) find their code on both DLC2 dumps:

  * boot sites written from the decrypt-wait loop by their own pattern scan (dllmain BootSiteFind): P12, WCa, WCb, AS0 -
    unique pattern, the EXACT original bytes at the site (the boot path compares them with memcmp), WCb 6 bytes after WCa
    (the distance dllmain requires);
  * the any-build groups resolved by patcher::Resolve / DepsOk: W6, W6W, M2S (M2e + M2S0) - every site pattern unique and
    its non-wildcard original bytes equal, every dep pattern unique (code deps: exact bytes at the hit);
  * W6's FF 15 slot is the KERNEL32 Sleep import on both builds (the cave replaces a `Sleep(0)` call);
  * the rvas.json addresses the dllmain gates read next to them resolve uniquely: AS0's async slot table 45C0460;
  * PTS: the 39-byte thread-proc context of ../loading/ptstart.cpp (only the rip slot wildcarded) is unique;
  * every ?? in all of those patterns lies inside a displacement field (rip disp32 / rel8 / rel32 branch target), by
    disassembly (capstone) on both dumps.

    py -I tests/test_anybuild_boot_patterns.py [DUMP_30002] [DUMP_30001]

Raw offset == RVA in the dumps. Skips (exit 0) without the dumps; the disassembly part skips without capstone.
"""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
PATCHES = json.loads((MOD / "patches.json").read_text(encoding="utf-8"))
RVAS = {int(e["rva"], 16): e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
PTS_SRC = (MOD.parent / "loading" / "ptstart.cpp").read_text(encoding="utf-8")
a = sys.argv[1:]
DUMPS = {
    "3.00.02": pathlib.Path(a[0] if len(a) > 0 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(a[1] if len(a) > 1 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = NEWEST
BOOT_SITES = ["P12", "WCa", "WCb", "AS0"]  # exact original bytes (dllmain tryP12 / tryWC / tryAS0 memcmp)
GROUPS = ["W6", "W6W", "M2S"]              # patcher::Resolve + DepsOk on another build
EXTRA_SITES = ["M2e"]                       # M2S also writes M2e (group M2)
GRVAS = [0x45C0460]

bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def map_dump(path):
    """the dump mapped read-only (paged in on demand, not copied into memory); close it when done"""
    f = open(path, "rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    f.close()
    return m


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


def find_all(img, secs, toks, limit=3):
    rx = to_re(toks)
    hits = []
    for lo, hi in secs:
        for m in rx.finditer(img, lo, hi):
            hits.append(m.start())
            if len(hits) >= limit:
                return hits
    return hits


def iat_name(img, slot):
    """'DLL!func' of the import whose IAT entry is at RVA slot, or None"""
    e = struct.unpack_from("<I", img, 0x3C)[0]
    imp = struct.unpack_from("<I", img, e + 24 + 120)[0]
    d = imp
    while True:
        oft, _, _, name, ft = struct.unpack_from("<IIIII", img, d)
        if not name:
            return None
        ilt = oft or ft
        k = 0
        while True:
            v = struct.unpack_from("<Q", img, ilt + 8 * k)[0]
            if not v:
                break
            if ft + 8 * k == slot:
                dll = bytes(img[name:name + 64]).split(b"\0")[0].decode()
                if v >> 63:
                    return "%s!#%d" % (dll, v & 0xFFFF)
                fn = bytes(img[(v & 0xFFFFFFFF) + 2:(v & 0xFFFFFFFF) + 66]).split(b"\0")[0].decode()
                return "%s!%s" % (dll, fn)
            k += 1
        d += 20


def resolve_rva(img, secs, rva):
    e = RVAS.get(rva)
    if not e or e["kind"] not in ("code", "global"):
        return None, 0
    h = find_all(img, secs, e["pattern"].split(), 2)
    if len(h) != 1:
        return None, len(h)
    site = h[0] + int(e.get("offset", 0))
    if e["kind"] == "code":
        return site, 1
    disp = struct.unpack_from("<i", img, site + int(e["disp_off"]))[0]
    return site + int(e["insn_len"]) + disp + int(e.get("addend", 0)), 1


try:
    import capstone
    from capstone import x86 as cx86
except ImportError:
    capstone = None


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


def disp_bytes(img, start, length):
    """pattern-relative byte offsets of every rip disp32 / branch target field when [start, start+length) decodes cleanly
    from its first byte to its last; None when it does not"""
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    out, end = set(), start
    for ins in md.disasm(bytes(img[start:start + length + 15]), start):
        if ins.address >= start + length:
            break
        for op in ins.operands:
            if op.type == cx86.X86_OP_MEM and op.mem.base == cx86.X86_REG_RIP:
                out.update(range(ins.address - start + ins.disp_offset, ins.address - start + ins.disp_offset + ins.disp_size))
        if (ins.group(capstone.CS_GRP_CALL) or ins.group(capstone.CS_GRP_JUMP) or ins.group(capstone.CS_GRP_BRANCH_RELATIVE)) \
                and ins.imm_size and ins.operands and ins.operands[0].type == cx86.X86_OP_IMM:
            out.update(range(ins.address - start + ins.imm_offset, ins.address - start + ins.imm_offset + ins.imm_size))
        end = ins.address + ins.size
    return out if end >= start + length else None


def wild_ok(img, hit, toks, boundary):
    """every ?? of the pattern at hit inside a displacement field. The pattern may start mid-instruction (dep patterns that
    open with a tail byte): the first start offset k <= 15 that decodes through the end and through `boundary` (an
    instruction start: the site / dep offset) is used; ?? before k must not exist."""
    wild = {i for i, t in enumerate(toks) if t == "??"}
    if not wild:
        return True, "no wildcards"
    for k in range(0, min(16, len(toks))):
        if k > boundary or any(w < k for w in wild):
            break
        fields = disp_bytes(img, hit + k, len(toks) - k)
        if fields is None:
            continue
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        starts = {i.address - hit for i in md.disasm(bytes(img[hit + k:hit + len(toks) + 15]), hit + k)}
        if boundary not in starts:
            continue
        fields = {f + k for f in fields}
        return wild <= fields, "wildcards outside a displacement field at pattern bytes %s" % sorted(wild - fields)
    return False, "pattern does not decode on an instruction boundary"


def sites_by_id():
    return {s["id"]: s for s in PATCHES["sites"]}


def pts_ctx():
    m = re.search(r"const uint8_t kCtx\[\]\s*=\s*\{([^}]*)\}", PTS_SRC)
    w = re.search(r"const bool kWild\[sizeof\(kCtx\)\]\s*=\s*\{([^}]*)\}", PTS_SRC)
    ctx = [int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1))]
    wild = [x.strip() == "true" for x in w.group(1).split(",") if x.strip()]
    wild += [False] * (len(ctx) - len(wild))
    return ["??" if wild[i] else "%02X" % b for i, b in enumerate(ctx)]


def main():
    if not all(p.exists() for p in DUMPS.values()):
        print("test_anybuild_boot_patterns: SKIP (dumps not found)")
        return 0
    S = sites_by_id()
    ids = list(BOOT_SITES) + list(EXTRA_SITES) + [s["id"] for s in PATCHES["sites"] if s["group"] in GROUPS]
    deps = [d for d in PATCHES["deps"] if d.get("group") in GROUPS]
    check(all(i in S for i in BOOT_SITES + EXTRA_SITES), "boot sites missing from patches.json")
    check(all(any(S[i]["group"] == g for i in S) for g in GROUPS), "W6 / M2S sites missing from patches.json")
    ctx = pts_ctx()
    check(len(ctx) == 39 and ctx.count("??") == 4, "ptstart.cpp kCtx / kWild: %d bytes, %d wildcards" % (len(ctx), ctx.count("??")))
    for build, path in DUMPS.items():
        img = map_dump(path)
        try:
            secs = exec_sections(img)
            at = {}
            for sid in ids:
                s = S[sid]
                toks = s["pattern"].split()
                off = int(s.get("offset", 0))
                hits = find_all(img, secs, toks)
                if not check(len(hits) == 1, "%s site %s: %d pattern matches (want 1)" % (build, sid, len(hits))):
                    continue
                site = hits[0] + off
                at[sid] = site
                orig = bytes(int(x, 16) for x in s["orig"].split())
                cur = bytes(img[site:site + len(orig)])
                if sid in BOOT_SITES:
                    check(cur == orig, "%s boot site %s at +%X: bytes %s != original %s" % (build, sid, site, cur.hex(" "), orig.hex(" ")))
                else:
                    same = all(cur[k] == orig[k] or toks[off + k] == "??" for k in range(len(orig)) if off + k < len(toks))
                    check(same, "%s site %s at +%X: non-wildcard original bytes differ" % (build, sid, site))
                if capstone:
                    ok, why = wild_ok(img, hits[0], toks, off)
                    check(ok, "%s site %s: %s" % (build, sid, why))
                print("%s site %-5s at +%X (v2.02-table RVA %s)%s" % (build, sid, site, s["rva"],
                                                                       "" if build != "3.00.02" or site == int(s["rva"], 16) else " MOVED"))
            if "WCa" in at and "WCb" in at:
                check(at["WCb"] - at["WCa"] == int(S["WCb"]["rva"], 16) - int(S["WCa"]["rva"], 16),
                      "%s WCa/WCb distance %X" % (build, at["WCb"] - at["WCa"]))
            if "W6" in at:
                w6 = at["W6"] + 2  # FF 15 disp32 (iat_disp_at 4 in orig = 2 bytes into the call)
                slot = w6 + 6 + struct.unpack_from("<i", img, w6 + 2)[0]
                name = iat_name(img, slot)
                check(img[w6] == 0xFF and img[w6 + 1] == 0x15 and name and name.upper() == "KERNEL32.DLL!SLEEP",
                      "%s W6: FF 15 slot +%X is %s, not KERNEL32!Sleep" % (build, slot, name))
            for d in deps:
                toks = d["pattern"].split()
                hits = find_all(img, secs, toks)
                tag = "%s dep %s %s" % (build, d["group"], d["rva"])
                if not check(len(hits) == 1, "%s: %d pattern matches (want 1)" % (tag, len(hits))):
                    continue
                p = hits[0] + int(d.get("poff", 0))
                if d.get("bytes"):
                    want = bytes(int(x, 16) for x in d["bytes"].split())
                    cur = bytes(img[p:p + len(want)])
                    rel = [i for i in range(len(want)) if int(d.get("poff", 0)) + i < len(toks) and toks[int(d.get("poff", 0)) + i] == "??"]
                    check(all(cur[i] == want[i] for i in range(len(want)) if i not in rel), "%s: bytes at the hit differ" % tag)
                if capstone:
                    ok, why = wild_ok(img, hits[0], toks, int(d.get("poff", 0)))
                    check(ok, "%s: %s" % (tag, why))
            for rva in GRVAS:
                r, n = resolve_rva(img, secs, rva)
                check(r is not None, "%s rvas.json 0x%X: %d matches (want 1)" % (build, rva, n))
                if r is not None:
                    print("%s Grva(0x%X) = +%X" % (build, rva, r))
            hits = find_all(img, secs, ctx)
            check(len(hits) == 1, "%s PTS thread-proc context: %d matches (want 1)" % (build, len(hits)))
            if hits:
                site = hits[0] + 9
                check(bytes(img[site:site + 7]) == bytes([0x48, 0x8B, 0x89, 0x20, 0x77, 0x00, 0x00]), "%s PTS site bytes" % build)
                if capstone:
                    ok, why = wild_ok(img, hits[0], ctx, 0)
                    check(ok, "%s PTS context: %s" % (build, why))
                print("%s PTS context at +%X" % (build, hits[0]))
        finally:
            img.close()
    if not capstone:
        print("(capstone not installed: wildcards not disassembly-checked)")
    print("test_anybuild_boot_patterns: %s" % ("%d FAILED" % bad if bad else "ALL OK"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
