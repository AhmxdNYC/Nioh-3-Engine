r"""test_assetlog_patterns.py - ASSETS (assetlog_core.h): every signature the DLL scans for is unique in the executable code
of 3.01.01, 3.00.02 and 3.00.01, sits where the hooks expect it, decodes to the hand-found functions, and each hooked function has the
expected number of E8 callers (what assetlog.cpp retargets). Also checks the ErrLog callers' format strings.

    py -I tests/test_assetlog_patterns.py [NEW_DUMP] [OLD_DUMP]

Signatures and offsets are read from assetlog_core.h. Raw offset == RVA in the dumps. Skips (exit 0) without the dumps.
"""
import os
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
CORE = (MOD / "assetlog_core.h").read_text(encoding="utf-8")
NEW = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe")
OLD = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")
V30101 = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")

# build -> create, hashOf, lookup, slot (2nd call at the lookup site), errlog
EXPECT = {
    "3.01.01": (0x3422C, 0x1081CA0, 0x723F20, 0x87053C, 0xB87070),
    "3.00.02": (0x3422C, 0x1081510, 0x723480, 0x86E85C, 0xB86E90),
    "3.00.01": (0x3422C, 0x1080E30, 0x723480, None, 0xB86E90),
}


def const_str(name):
    m = re.search(r"%s\s*=\s*((?:\s*\"[^\"]*\")+)\s*;" % name, CORE)
    if not m:
        raise SystemExit("FAIL: %s not found in assetlog_core.h" % name)
    return "".join(re.findall(r"\"([^\"]*)\"", m.group(1)))


def const_int(name):
    m = re.search(r"\b%s\s*=\s*(0x[0-9A-Fa-f]+|\d+)" % name, CORE)
    if not m:
        raise SystemExit("FAIL: %s not found in assetlog_core.h" % name)
    return int(m.group(1), 0)


def sig(name):
    toks = const_str(name).split()
    if not toks or toks[0] == "??":
        raise SystemExit("FAIL: %s starts with a wildcard" % name)
    for t in toks:
        if t != "??" and not re.fullmatch(r"[0-9A-F]{2}", t):
            raise SystemExit("FAIL: bad token %r in %s" % (t, name))
    # wildcards only as whole rel32 / disp32 (4 in a row) or a disp8 after a ModRM byte
    runs = [len(m.group(0).split()) for m in re.finditer(r"(?:\?\? ?)+", " ".join(toks) + " ")]
    if any(r not in (1, 4) for r in runs):
        raise SystemExit("FAIL: %s has a wildcard run that is not a disp8 / rel32: %s" % (name, runs))
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in toks), re.S)


def exec_ranges(d):
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = struct.unpack_from("<H", d, pe + 20)[0]
    sec = pe + 24 + opt
    out = []
    for i in range(nsec):
        vs, va = struct.unpack_from("<II", d, sec + i * 40 + 8)
        ch = struct.unpack_from("<I", d, sec + i * 40 + 36)[0]
        if ch & 0x20000000:
            out.append((va, min(va + vs, len(d))))
    return out


def hits(d, rx, ranges):
    return [m.start() for a, b in ranges for m in rx.finditer(d, a, b)]


def rel(d, at):
    return at + 5 + struct.unpack_from("<i", d, at + 1)[0]


def callers(d, target, ranges):
    out = []
    for a, b in ranges:
        i = d.find(b"\xE8", a, b - 4)
        while i != -1:
            if rel(d, i) == target:
                out.append(i)
            i = d.find(b"\xE8", i + 1, b - 4)
    return out


def fmt_before(d, call):
    """the lea rcx,[rip+X] format string loaded in the 40 bytes before an ErrLog call"""
    for q in range(call - 40, call):
        if d[q] in (0x48, 0x4C) and d[q + 1] == 0x8D and d[q + 2] == 0x0D:
            t = q + 7 + struct.unpack_from("<i", d, q + 3)[0]
            e = d.find(b"\0", t, t + 300)
            if e > t:
                s = d[t:e]
    return locals().get("s", b"")


def main():
    if not NEW.exists() or not OLD.exists():
        print("SKIP: dumps not found (%s, %s)" % (NEW, OLD))
        return 0
    names = ["kCreateSig", "kCreateTypeSig", "kCreateResultSig", "kHashOfSig", "kLookupSiteSig", "kErrLogSig"]
    rx = {n: sig(n) for n in names}
    offs = {n: const_int(n) for n in ("kCreateTypeOff", "kCreateResultOff", "kHashOfOff", "kHashOfCall", "kLookupCall")}
    want = {n: const_int(n) for n in ("kWantCreateCallers", "kWantLookupCallers", "kWantErrCallers")}
    bad = 0

    def fail(msg):
        nonlocal bad
        print("FAIL " + msg)
        bad += 1

    for build, path in (("3.01.01", V30101), ("3.00.02", NEW), ("3.00.01", OLD)):
        if not path.exists():
            print("%s: dump not found - SKIP" % build)
            continue
        d = path.read_bytes()
        ranges = exec_ranges(d)
        h = {n: hits(d, rx[n], ranges) for n in names}
        for n in names:
            if len(h[n]) != 1:
                fail("%s %s: %d hits %s (need exactly 1)" % (build, n, len(h[n]), [hex(x) for x in h[n][:4]]))
        if any(len(h[n]) != 1 for n in names):
            continue
        cr, ty, rs, ho, ls, el = (h[n][0] for n in names)
        exp = EXPECT[build]
        if cr != exp[0]:
            fail("%s create at %X, expected %X" % (build, cr, exp[0]))
        for n, at, off in (("type", ty, "kCreateTypeOff"), ("result", rs, "kCreateResultOff"), ("hashOf", ho, "kHashOfOff")):
            if at != cr + offs[off]:
                fail("%s %s site at %X, expected create+%X = %X" % (build, n, at, offs[off], cr + offs[off]))
        hash_of = rel(d, ho + offs["kHashOfCall"])
        if hash_of != exp[1]:
            fail("%s HashOf decodes to %X, expected %X" % (build, hash_of, exp[1]))
        lookup = rel(d, ls + offs["kLookupCall"])
        slot = rel(d, ls + offs["kLookupCall"] + 10)
        if lookup != exp[2]:
            fail("%s Lookup decodes to %X, expected %X" % (build, lookup, exp[2]))
        if exp[3] is not None and slot != exp[3]:
            fail("%s Slot decodes to %X, expected %X" % (build, slot, exp[3]))
        if el != exp[4]:
            fail("%s ErrLog at %X, expected %X" % (build, el, exp[4]))
        # Lookup's miss value is -1 (or eax,-1 at both not-found exits) and it never touches xmm (the thunk keeps xmm0-5 only on the
        # miss path; on the hot path it relies on that)
        body = d[lookup:lookup + 0x110]
        if body.count(b"\x83\xC8\xFF") + body.count(b"\x83\xC9\xFF") < 2:
            fail("%s Lookup: the -1 exits are not where expected" % build)
        if re.search(rb"\x0F[\x10\x11\x28\x29\x57\x58-\x5F]|\x66\x0F", body[:0x10F]):
            fail("%s Lookup body uses SSE: the hot-path thunk must then save xmm" % build)
        # HashOf returns the hash array value: mov eax,[rcx+rax*4]
        if b"\x8B\x04\x81" not in d[hash_of:hash_of + 0x140]:
            fail("%s HashOf does not end with mov eax,[rcx+rax*4]" % build)
        for n, t, w in (("create", cr, "kWantCreateCallers"), ("lookup", lookup, "kWantLookupCallers"), ("errlog", el, "kWantErrCallers")):
            c = callers(d, t, ranges)
            if len(c) != want[w]:
                fail("%s %s: %d E8 callers, expected %d" % (build, n, len(c), want[w]))
        fmts = [fmt_before(d, c) for c in callers(d, el, ranges)]
        need = {b"can't create resource Name[%s] Hash[0x%08x]\n": 3, b"Error at CInflateTask::Execute InflateFunc , %d / %d \n": 4}
        for f, k in need.items():
            if fmts.count(f) != k:
                fail("%s ErrLog: %r loaded before %d calls, expected %d" % (build, f, fmts.count(f), k))
        many = [f for f in fmts if f.count(b"%") - 2 * f.count(b"%%") > 3]
        if build == "3.00.02":
            print("  %s: create %X (5 callers), HashOf %X, Lookup %X, ErrLog %X; %d ErrLog formats, %d with > 3 args (stack varargs kept by the tail jump)"
                  % (build, cr, hash_of, lookup, el, len(fmts), len(many)))
    if bad:
        print("test_assetlog_patterns: %d FAILED" % bad)
        return 1
    print("test_assetlog_patterns: ALL PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
