#!/usr/bin/env python3
"""test_dg_sites.py [dump 3.00.02] [dump 3.00.01] - the engine code the Diagnostics probes check or patch (dg_sites.cpp,
rvas.json), against decrypted game dumps. Skips when the dumps are not on this PC.
  * every marker check (GP), job check and job timer site (JT) pattern is there exactly once on both builds, and the bytes at
    the site are the ones dg_sites.cpp compares;
  * JTc returns to `mov rsi,rax` (the job's result); JTw / JTx call and JTn1 / JTn2 jump through the condition variable imports;
  * no branch of the code around a site lands inside the bytes it replaces (needs capstone);
  * the token table and its A5 / A6 handlers resolve from rvas.json and the table names those handlers."""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
SRC = (HERE.parent / "dg_sites.cpp").read_text(encoding="utf-8")
RVAS = {int(e["rva"], 16): e for e in json.loads((HERE.parent / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
a = sys.argv[1:]
DUMPS = {
    "3.00.02": pathlib.Path(a[0] if len(a) > 0 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(a[1] if len(a) > 1 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = NEWEST
IMPORTS = {"JTw": "SleepConditionVariableSRW", "JTx": "SleepConditionVariableSRW", "JTn1": "WakeConditionVariable",
           "JTn2": "WakeAllConditionVariable"}
bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def table(name):
    m = re.search(name + r"\[[^\]]*\] = \{\n(.*?)\n\};", SRC, re.S)
    return m.group(1)


def checks(name):
    out = []
    for e in re.finditer(r"\{((?:\s*\"[^\"]*\"\s*,?)+)\}", table(name)):
        parts = re.findall(r"\"([^\"]*)\"", e.group(1))
        out.append((parts[0], "".join(parts[1:]).split()))
    return out


def sites():
    rx = r"\{\"(JT\w+)\",\s*((?:\"[^\"]*\"\s*)+),\s*(\d+), (k\w+), (\d+), \{([^}]*)\}, (\d+), \w+\}"
    out = []
    for m in re.finditer(rx, table("kJobSites")):
        out.append((m.group(1), "".join(re.findall(r"\"([^\"]*)\"", m.group(2))).split(), int(m.group(3)), int(m.group(5)),
                    bytes(int(x, 16) for x in m.group(6).split(","))))
    return out


def sections(img):
    e = struct.unpack_from("<I", img, 0x3C)[0]
    n, opt = struct.unpack_from("<H", img, e + 6)[0], struct.unpack_from("<H", img, e + 20)[0]
    out = []
    for i in range(n):
        vs, va = struct.unpack_from("<II", img, e + 24 + opt + i * 40 + 8)
        if struct.unpack_from("<I", img, e + 24 + opt + i * 40 + 36)[0] & 0x20000000:
            out.append((va, va + vs))
    return out


def find(img, secs, toks):
    rx = re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in toks), re.S)
    return [m.start() for lo, hi in secs for m in rx.finditer(img, lo, hi)]


def imports(img):
    e = struct.unpack_from("<I", img, 0x3C)[0]
    d, out = struct.unpack_from("<I", img, e + 24 + 120)[0], {}
    while True:
        oft, _, _, name, ft = struct.unpack_from("<IIIII", img, d)
        if not name:
            return out
        k = 0
        while True:
            v = struct.unpack_from("<Q", img, (oft or ft) + 8 * k)[0]
            if not v:
                break
            if not v >> 63:
                at = (v & 0xFFFFFFFF) + 2
                out[ft + 8 * k] = bytes(img[at:at + 80]).split(b"\0")[0].decode("latin1")
            k += 1
        d += 20


def resolve(img, secs, rva):
    e = RVAS[rva]
    h = find(img, secs, e["pattern"].split())
    if len(h) != 1:
        return None
    at = h[0] + int(e.get("offset", 0))
    if e["kind"] == "code":
        return at
    return at + int(e["insn_len"]) + struct.unpack_from("<i", img, at + int(e["disp_off"]))[0] + int(e.get("addend", 0))


def fixed_calls(img, secs, toks):
    """Pattern offsets of a near call / jump whose four distance bytes are spelled out (they reach the start of a function)"""
    out = []
    at = find(img, secs, toks)[0]
    for i, t in enumerate(toks[:-4]):
        if t in ("E8", "E9") and "??" not in toks[i + 1:i + 5]:
            to = at + i + 5 + struct.unpack("<i", bytes(int(x, 16) for x in toks[i + 1:i + 5]))[0]
            if any(lo < to < hi for lo, hi in secs) and img[to - 1] in (0xCC, 0xC3, 0x90):
                out.append(i)
    return out


def branches_into(img, at, ln):
    """rel8 / rel32 branches of the surrounding 512 bytes whose target is inside (at, at + ln)"""
    try:
        import capstone
    except ImportError:
        return []
    start = at
    while start > at - 512 and img[start - 1] != 0xCC:  # function padding
        start -= 1
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    out = []
    for i in md.disasm(bytes(img[start:at + 512]), start):
        if i.mnemonic.startswith("j") and i.op_str.startswith("0x") and at < int(i.op_str, 16) < at + ln:
            out.append(hex(i.address))
    return out


def main():
    marker, jobs, st = checks("kMarkerCode"), checks("kJobCode"), sites()
    check((len(marker), len(jobs), len(st)) == (12, 4, 5), "dg_sites.cpp tables: %d %d %d" % (len(marker), len(jobs), len(st)))
    if not all(p.exists() for p in DUMPS.values()):
        print("test_dg_sites: SKIP (dumps not found)")
        return 1 if bad else 0
    for build, path in DUMPS.items():
        with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as img:
            secs, iat = sections(img), imports(img)
            for what, toks in marker + jobs:
                n = len(find(img, secs, toks))
                check(n == 1, "%s %s: %d matches (want 1)" % (build, what, n))
                fixed = fixed_calls(img, secs, toks) if n == 1 else []
                check(not fixed, "%s %s: the distance of a call is part of the pattern (byte %s): any game update moves it" % (build, what, fixed))
            for name, toks, off, ln, orig in st:
                h = find(img, secs, toks)
                if not check(len(h) == 1, "%s %s: %d matches (want 1)" % (build, name, len(h))):
                    continue
                at = h[0] + off
                check(bytes(img[at:at + len(orig)]) == orig, "%s %s: bytes differ" % (build, name))
                if name == "JTc":
                    check(bytes(img[at + 5:at + 8]) == b"\x48\x8B\xF0", "%s JTc: no mov rsi,rax after the call" % build)
                else:
                    slot = at + ln + struct.unpack_from("<i", img, at + ln - 4)[0]
                    check(iat.get(slot) == IMPORTS[name], "%s %s: import %s" % (build, name, iat.get(slot)))
                b = branches_into(img, at, ln)
                check(not b, "%s %s: branches into the site: %s" % (build, name, b))
            for rva, e in RVAS.items():
                if e["kind"] in ("code", "global"):
                    n = len(find(img, secs, e["pattern"].split()))
                    check(n == 1, "%s rvas.json 0x%X: %d matches (want 1)" % (build, rva, n))
            e = struct.unpack_from("<I", img, 0x3C)[0]
            ib = struct.unpack_from("<Q", img, e + 48)[0]
            tab = resolve(img, secs, 0x3C02220)
            for tok, rva in ((0xA5, 0x114024), (0xA6, 0x113FC8)):
                fn = resolve(img, secs, rva)
                if check(tab and fn, "%s token table / handler %X not found" % (build, tok)):
                    v = struct.unpack_from("<Q", img, tab + tok * 8)[0]
                    check(v == ib + fn, "%s token %X: table has 0x%X, handler is 0x%X" % (build, tok, v, ib + fn))
    print("test_dg_sites: %s" % ("%d FAILED" % bad if bad else "ALL OK (12 marker checks, 4 job checks, 5 sites, %d addresses)" % len(RVAS)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
