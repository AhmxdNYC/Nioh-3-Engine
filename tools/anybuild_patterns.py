r"""anybuild_patterns.py - #anybuild pattern proof for a mod that resolves game addresses through its own rvas.json (Grva) and,
optionally, a BossRematch-style site table (sites_gen.h, Site("name")).

    py -I tools/anybuild_patterns.py --name BossRematch --rvas mod/bossrush/rvas.json --sites mod/bossrush/one/common/sites_gen.h
    py -I tools/anybuild_patterns.py --name CamKiProbe --rvas mod/Nioh3CamKiProbe/rvas.json

For every rvas.json entry and every compiled site row (all #if blocks, the release build defines them all):
  1. the pattern matches EXACTLY ONCE in the executable sections of 3.00.02 and 3.00.01 (the same scan the mod runs on any
     build that is not v2.02); globals: the anchor's disp32 lands inside the image;
  2. every ?? is a displacement (memory operand disp8/disp32, rip-relative or not) or a relative branch target of the code it
     matches - checked by disassembly (capstone) on both dumps, the match must start on an instruction boundary;
  3. native sites (kNative): the script native table of the dump maps the name to a function whose head bytes are the row's;
  4. imports (kind iat): the import table has the name exactly once, so its slot is found by name as the mod does it;
  5. the v2.02 dump, when present, is report-only (every entry must resolve there at its own RVA - a stale row is reported).
There is no way to list an entry as missing: code that looks gone was compiled differently (give the row that build's pattern as well,
sites.json "older") or the feature must go. The one exemption there was hid a function that every version has.
Helpers (map_dump / exec_sections / scan / wildcard_fields) follow mod/Nioh3EngineFix/tests/test_anybuild_sites.py.
Skips (exit 0) when the dumps are absent; the disassembly part skips without capstone. Ends with "<name> anybuild patterns: ALL OK".
"""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DUMPS = {
    "3.00.02": pathlib.Path(r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = NEWEST
V202 = pathlib.Path(r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe")

bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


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
    e = struct.unpack_from("<I", img, 0x3C)[0]
    return struct.unpack_from("<I", img, e + 24 + 56)[0]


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


def _fields(ins, base):
    from capstone import CS_OP_MEM
    out = set()
    o = ins.address - base
    if ins.disp_size and any(op.type == CS_OP_MEM for op in ins.operands):
        out.update(range(o + ins.disp_offset, o + ins.disp_offset + ins.disp_size))
    if ins.imm_size and (ins.group(1) or ins.group(2) or ins.group(7)):  # jump / call / relative branch
        out.update(range(o + ins.imm_offset, o + ins.imm_offset + ins.imm_size))
    return out


def wildcard_fields(img, start, toks, cs):
    """None if every ?? byte lies in a displacement / relative-branch field of the code the pattern matches (decoded from the
    pattern start, or from up to 15 bytes earlier when the pattern starts inside an instruction), else the first bad offset"""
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


def address_of(img, secs, row, pat=None):
    """(address, match start) by the row's own pattern, or by `pat` (an entry of its "older"); (None, number of matches) if it is not there exactly once"""
    p = dict(row, **(pat or {}))
    h = scan(img, secs, p["pattern"])
    if len(h) != 1:
        return None, len(h)
    at = h[0] + p.get("offset", 0)
    if row["kind"] == "global":
        at += p["insn_len"] + struct.unpack_from("<i", img, at + p["disp_off"])[0] + p.get("addend", 0)
    return at, h[0]


def find_row(img, secs, row):
    """the address as the mod finds it: the own pattern, and only if that is nowhere the ones of older versions"""
    at, n = address_of(img, secs, row)
    if at is None and n == 0:
        for o in row.get("older", []):
            at = at or address_of(img, secs, row, o)[0]
    return at


def check_older(rows, cs=None):
    """Every "older" pattern: on its own version the row's own pattern is nowhere and this one is at the row's v2.02 address
    (the entry's own "rva" where the row is named after a newer version's address), once, with every ?? in a
    field; on the newer versions it is nowhere, or where the own pattern is. So a newer version can never get another address from it."""
    rows = [e for e in rows if e.get("older")]
    for ver, path in [("2.02", V202)] + list(DUMPS.items()):
        if not rows or not path.exists():
            continue
        img = map_dump(path)
        secs = exec_sections(img)
        for e in rows:
            own, n = address_of(img, secs, e)
            for o in e["older"]:
                at, m = address_of(img, secs, e, o)
                what = "%s: %s, pattern of %s" % (ver, e["rva"], o["build"])
                if o["build"] == ver:
                    check(own is None and n == 0, "%s: not needed, the own pattern matches" % what)
                    if check(at == int(o.get("rva", e["rva"]), 16), "%s: found at %s" % (what, "%X" % at if at else "%d places" % m)) and cs:
                        w = wildcard_fields(img, m, o["pattern"].split(), cs)
                        check(w is None, "%s: byte +%s is a wildcard outside a field" % (what, w))
                else:
                    check(own is not None and (at == own or at is None and m == 0), "%s: also matches here (%s)" % (what, "%X" % at if at else "%d places" % m))
        print("  %s: %d older patterns checked" % (ver, sum(len(e["older"]) for e in rows)))
        img.close()


def native_table(img):
    """script native table {char* name, fn*}: name -> fn rva (the walk sites.cpp LoadNatives does at run time)"""
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    ib = struct.unpack_from("<Q", img, pe + 24 + 24)[0]
    n = len(img)
    i = img.find(b"\0Mission::BossBattleMode\0")
    if i < 0:
        return {}
    p = img.find(struct.pack("<Q", ib + i + 1))
    if p < 0:
        return {}

    def name_at(q):
        if not (ib < q < ib + n):
            return None
        s = img[q - ib:q - ib + 128].split(b"\0")[0]
        if len(s) <= 2 or b"::" not in s or any(c < 0x20 or c > 0x7E for c in s):
            return None
        return s.decode("latin1")

    while name_at(struct.unpack_from("<Q", img, p - 16)[0]) and ib < struct.unpack_from("<Q", img, p - 8)[0] < ib + n:
        p -= 16
    out = {}
    while True:
        a, f = struct.unpack_from("<QQ", img, p)
        nm = name_at(a)
        if not nm or not (ib < f < ib + n):
            break
        out.setdefault(nm, f - ib)
        p += 16
    return out


# ---- entry tables ----

def rvas_entries(path):
    doc = json.loads(pathlib.Path(path).read_text(encoding="utf-8"))
    out = []
    for e in doc["rvas"]:
        r = int(e["rva"], 16)
        d = {"id": "rvas %X" % r, "rva": r, "kind": e["kind"], "pattern": e.get("pattern", ""), "offset": e.get("offset", 0), "iat": e.get("iat", "")}
        if e["kind"] == "global":
            d.update(disp_off=e["disp_off"], insn_len=e["insn_len"], addend=e.get("addend", 0), anchor=int(e["anchor"], 16))
        out.append(d)
    return out


RX_ROW = re.compile(r'\{\s*"([^"]+)",\s*"([^"]+)",\s*k(\w+),\s*(0x[0-9A-Fa-f]+),\s*(\d+),\s*"([^"]*)",\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),'
                    r'\s*(0x[0-9A-Fa-f]+),\s*(nullptr|"[^"]*")\s*\}')


def site_entries(path):
    """every row of sites_gen.h kDefs (all #if blocks: the release build compiles them all)"""
    out = []
    for m in RX_ROW.finditer(pathlib.Path(path).read_text(encoding="utf-8")):
        name, group, kind, rva, head, pat, off, doff, ilen, add, anchor, native = m.groups()
        kind = {"Hook": "code", "Fn": "code", "Call": "code", "Check": "code", "Global": "global", "Native": "native"}[kind]
        d = {"id": "site %s" % name, "rva": int(rva, 16), "kind": kind, "pattern": pat, "offset": int(off), "head": int(head)}
        if kind == "global":
            d.update(disp_off=int(doff), insn_len=int(ilen), addend=int(add), anchor=int(anchor, 16))
        if kind == "native":
            d["native"] = native.strip('"')
        out.append(d)
    return out


def import_slots(img, want):
    """the slots of one import, want = "dll!name" or "dll!#ordinal" """
    e = struct.unpack_from("<I", img, 0x3C)[0]
    d = struct.unpack_from("<I", img, e + 24 + 120)[0]
    text = lambda at: img[at:img.find(b"\0", at)].decode("latin1")
    out = []
    while True:
        lookup, _, _, name, slots = struct.unpack_from("<IIIII", img, d)
        if not name:
            return out
        for k in range(1 << 16):
            v = struct.unpack_from("<Q", img, (lookup or slots) + 8 * k)[0]
            if not v:
                break
            fn = "#%d" % (v & 0xFFFF) if v >> 63 else text((v & 0x7FFFFFFF) + 2)
            if ("%s!%s" % (text(name), fn)).lower() == want.lower():
                out.append(slots + 8 * k)
        d += 20


def resolve(img, secs, nat, e):
    """(address, match start, why)"""
    if e["kind"] == "native":
        f = nat.get(e["native"])
        if f is None:
            return None, None, "native %s not in the script native table" % e["native"]
        toks = e["pattern"].split()
        for i, t in enumerate(toks):
            if not t.startswith("?") and img[f + i] != int(t, 16):
                return None, None, "native %s head bytes differ at +%d" % (e["native"], i)
        return f, None, "ok"
    if e["kind"] == "iat":
        s = import_slots(img, e["iat"])
        return (s[0], None, "ok") if len(s) == 1 else (None, None, "%d imports named %s" % (len(s), e["iat"]))
    if e["kind"] not in ("code", "global") or not e["pattern"]:
        return None, None, "no pattern (kind %s)" % e["kind"]
    h = scan(img, secs, e["pattern"])
    if len(h) != 1:
        return None, None, "pattern hits %d" % len(h)
    at = h[0] + e["offset"]
    if e["kind"] == "code":
        return at, h[0], "ok"
    disp = struct.unpack_from("<i", img, at + e["disp_off"])[0]
    r = at + e["insn_len"] + disp + e["addend"]
    if not (0 < r < size_of_image(img)):
        return None, None, "global outside the image"
    return r, h[0], "ok"


def main():
    a = sys.argv[1:]
    opt = {k: a[a.index(k) + 1] for k in ("--name", "--rvas", "--sites") if k in a}
    if "--absent" in a:
        sys.exit("FAILED: --absent is gone: every entry must be found on every game version")
    name = opt.get("--name", "mod")
    ents = rvas_entries(ROOT / opt["--rvas"]) if "--rvas" in opt else []
    if "--sites" in opt:
        ents += site_entries(ROOT / opt["--sites"])
    print("%s: %d pattern entries (%d native)" % (name, len(ents), sum(e["kind"] == "native" for e in ents)))
    if not all(p.exists() for p in DUMPS.values()):
        print("%s anybuild patterns: dumps not found - skipped" % name)
        return
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("%s anybuild patterns: capstone not installed - wildcard disassembly part skipped" % name)
    for ver, p in DUMPS.items():
        img = map_dump(p)
        try:
            secs = exec_sections(img)
            nat = native_table(img) if any(e["kind"] == "native" for e in ents) else {}
            found = 0
            for e in ents:
                at, start, why = resolve(img, secs, nat, e)
                if not check(at is not None, "%s: %s (v2.02 %X) not found: %s" % (ver, e["id"], e["rva"], why)):
                    continue
                found += 1
                if cs is not None and start is not None:
                    w = wildcard_fields(img, start, e["pattern"].split(), cs)
                    check(w is None, "%s: %s pattern byte +%d is a wildcard outside a displacement / branch target (or the pattern "
                                     "does not start on an instruction)" % (ver, e["id"], w if w is not None else -1))
            print("  %s: %d/%d found by unique pattern%s" % (ver, found, len(ents), (" (native table %d names)" % len(nat)) if nat else ""))
        finally:
            img.close()
    if V202.exists():
        img = map_dump(V202)
        try:
            secs = exec_sections(img)
            nat = native_table(img) if any(e["kind"] == "native" for e in ents) else {}
            miss = [e["id"] for e in ents if resolve(img, secs, nat, e)[0] != e["rva"]]
            print("  v2.02 (report only): %d/%d at their v2.02 RVA%s" % (len(ents) - len(miss), len(ents),
                  (", not: " + ", ".join(miss[:8]) + (" ..." if len(miss) > 8 else "")) if miss else ""))
        finally:
            img.close()


if __name__ == "__main__":  # tests import the helpers (scan, wildcard_fields, ...)
    main()
    print("%s anybuild patterns: %s" % (sys.argv[sys.argv.index("--name") + 1] if "--name" in sys.argv else "mod",
                                        "ALL OK" if not bad else "%d FAILURE(S)" % bad))
    sys.exit(1 if bad else 0)
