r"""dlc2check.py - offline "does every mod still find its game code?" check for a new Nioh3.exe (TASK #194914, DLC2 readiness).

    py -I tools/dlc2check/dlc2check.py --dump DUMP [--exe EXE] [--asi DIR] [--json OUT] [-v]

DUMP = decrypted image of the running game (file offset == RVA): the Steam exe keeps .text encrypted on disk, so a static
scan of Nioh3.exe finds nothing. Make one with the usual dumper while the new build runs (re/Nioh3.dump.exe is v2.02).
EXE  = the on-disk Nioh3.exe the dump should come from. Checked: same PE stamp, SizeOfImage and section table, and the
       .pdata/.rsrc bytes equal (those sections carry no absolute pointers, so the loader does not change them).
ASI  = folder with the four .asi files: each table pattern must be present in its .asi as a string, which ties the tables
       read here (from this source tree) to the binaries that will run.

For every table entry of every mod it does what the mod does at startup on a build it does not know (gamerva.cpp Resolve /
BossRematch sites.cpp / EngineFix patch resolver): scan the executable sections for the pattern, exactly-once rule,
overlapping matches counted.
  FOUND    unique match at the v2.02 place (and, for patches, the original bytes are there)
  MOVED    unique match at another place: the mod follows it (new RVA printed); for patches the orig bytes must be there too
           (distances aside, which the pattern leaves open) and a call must go to the function it is meant to go to
  MISSING  no match: the mod turns that feature off (and writes its "skipped, pattern not found" Report line)
  AMBIG    2+ matches: the mod refuses to guess and turns the feature off, like MISSING
  BYTES    EngineFix patch: pattern found but the bytes at the site are not `orig`, or the call goes somewhere else;
           EngineFix dep: found, but not the exact code; BossRematch native: head bytes differ
           -> the patch / hook is skipped
  NOPAT    rvas.json kind "none": no pattern exists, the address works on v2.02 only (0 on every other build)
  FIXED    raw base+RVA use from tools/check_fixed_rvas.py (no pattern at all): listed, cannot be followed
  (EngineFix deps are found like patcher.cpp LocateDep does: by their own pattern, or through the instruction that reads them.)
--simulate-patch shifts .text by 16 bytes as a self-test; BossRematch natives then show BYTES because the simulated shift does
not relocate the native table's pointers or the calls across the cut (a real game patch does), so read natives from a real new dump only.
Tables: mod/<mod>/rvas.json (every mod that has one), EngineFix patches.json sites + deps, BossRematch sites.json.

Exit 0 = PASS: on the dump every entry is FOUND (a v2.02 dump must give that); on a new build exit 1 lists what moved or is
missing, which is the to-do list (rerun gen_rvas.py / derive_sites.py / derive_patterns on the new dump for MOVED-with-
different-bytes and MISSING entries). --allow-moved makes MOVED count as pass (a new build where everything was followed).
"""
import argparse
import hashlib
import json
import pathlib
import re
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import modlist  # noqa: E402

MODS = modlist.rva_tables()  # every folder below mod/ with an rvas.json
SHORT = {m: {"Nioh3EngineFix": "EF", "Nioh3BossRematch": "BR", "Nioh3Training": "TR", "Nioh3CamKiProbe": "CamKi"}.get(m, m) for m in MODS}
DLL = {m.folder: pathlib.PurePath(m.dll).stem for m in modlist.mods()}
PASS_STATES = {"FOUND", "NOPAT", "FIXED"}


class Image:
    def __init__(self, data: bytes):
        self.b = data
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[pe:pe + 4] != b"PE\0\0":
            raise SystemExit("not a PE image")
        self.stamp = struct.unpack_from("<I", data, pe + 8)[0]
        nsec = struct.unpack_from("<H", data, pe + 6)[0]
        opt = pe + 24
        self.size = struct.unpack_from("<I", data, opt + 56)[0]
        self.base = struct.unpack_from("<Q", data, opt + 24)[0]
        self.imp_rva = struct.unpack_from("<I", data, opt + 112 + 8)[0]  # data dir 1 = imports
        sh = opt + struct.unpack_from("<H", data, pe + 20)[0]
        self.secs = []
        for i in range(nsec):
            o = sh + 40 * i
            name = data[o:o + 8].rstrip(b"\0").decode("latin1")
            vs, va, rs, ro = struct.unpack_from("<IIII", data, o + 8)
            ch = struct.unpack_from("<I", data, o + 36)[0]
            self.secs.append((name, vs, va, rs, ro, ch))
        self.exec = [(va, va + vs) for (_, vs, va, _, _, ch) in self.secs if ch & 0x20000000]

    def u32(self, rva):
        return struct.unpack_from("<I", self.b, rva)[0]

    def cstr(self, rva):
        e = self.b.index(b"\0", rva)
        return self.b[rva:e].decode("latin1")

    def iat(self):
        """{"DLL!name" or "DLL!#n": slot rva} from the import directory (dump layout)."""
        out = {}
        d = self.imp_rva
        while d and self.u32(d + 12):
            dll = self.cstr(self.u32(d + 12))
            oft, ft = self.u32(d), self.u32(d + 16)
            k = 0
            while True:
                v = struct.unpack_from("<Q", self.b, (oft or ft) + 8 * k)[0]
                if not v:
                    break
                key = "%s!#%d" % (dll, v & 0xFFFF) if v >> 63 else "%s!%s" % (dll, self.cstr((v & 0xFFFFFFFF) + 2))
                out[key.lower()] = ft + 8 * k
                k += 1
            d += 20
        return out


def compile_pattern(pat: str):
    toks = pat.split()
    lit = [None if t.startswith("?") else int(t, 16) for t in toks]
    rx = re.compile(b"".join(b"." if v is None else re.escape(bytes([v])) for v in lit), re.S)
    best, cur, st = (0, 0), 0, 0
    for i, v in enumerate(lit):  # longest literal run = find() anchor (as the runtime memchr anchor)
        if v is None:
            cur = 0
            continue
        if cur == 0:
            st = i
        cur += 1
        if cur > best[1]:
            best = (st, cur)
    ao, al = best
    return rx, len(toks), ao, bytes(lit[ao:ao + al]) if al else b""


_cache = {}


def scan(img: Image, pat: str, limit=3):
    """match starts in the executable sections (overlapping, like the runtime memchr loop), at most `limit`"""
    if pat in _cache:
        return _cache[pat]
    rx, n, ao, anchor = compile_pattern(pat)
    hits = []
    if anchor:
        for lo, hi in img.exec:
            pos = lo + ao
            while len(hits) < limit:
                f = img.b.find(anchor, pos, hi)
                if f < 0:
                    break
                st = f - ao
                if st + n > hi:
                    break
                if st >= lo and rx.match(img.b, st):
                    hits.append(st)
                pos = f + 1
            if len(hits) >= limit:
                break
    _cache[pat] = hits
    return hits


def num(v):
    return int(v, 16) if isinstance(v, str) else int(v)


def classify(hits, expected):
    if not hits:
        return "MISSING", None
    if len(hits) > 1:
        return "AMBIG", None
    return ("FOUND" if hits[0] == expected else "MOVED"), hits[0]


def check_rvas(img, mod, iat):
    doc = json.loads((ROOT / "mod" / mod / "rvas.json").read_text())
    out = []
    for e in doc["rvas"]:
        rva, kind = num(e["rva"]), e["kind"]
        r = {"mod": SHORT[mod], "table": "rvas.json", "id": "0x%X" % rva, "kind": kind, "rva": rva,
             "used_in": ",".join(e.get("used_in", []))}
        if kind == "none":
            r["state"], r["why"] = "NOPAT", e.get("why", "")
        elif kind == "iat":
            slot = iat.get(e["iat"].lower())
            r["state"] = "MISSING" if slot is None else ("FOUND" if slot == rva else "MOVED")
            r["new"] = slot
        else:
            off = e.get("offset", 0)
            exp = (num(e["anchor"]) if kind == "global" else rva) - off
            st, hit = classify(scan(img, e["pattern"]), exp)
            new = None
            if hit is not None:
                site = hit + off
                if kind == "code":
                    new = site
                else:
                    disp = struct.unpack_from("<i", img.b, site + e["disp_off"])[0]
                    new = site + e["insn_len"] + disp + e.get("addend", 0)
                    if st == "FOUND" and new != rva:
                        st = "MOVED"  # same anchor instruction, its data target moved
            r["state"], r["new"] = st, new
        out.append(r)
    return out


def fnv1a(b):
    h = 0x811C9DC5
    for x in b:
        h = ((h ^ x) * 0x01000193) & 0xFFFFFFFF
    return h


def hexbytes(t):
    return bytes(int(x, 16) for x in t.split())


def dep_ok(img, d, at):
    """the exact code of a dep at `at`"""
    if "bytes" in d:
        return img.b[at:at + len(d["bytes"].split())] == hexbytes(d["bytes"])
    return fnv1a(img.b[at:at + int(d["len"])]) == num(d["fnv1a"])


def locate_dep(img, d, deps):
    """patcher.cpp LocateDep: (state, place). By the dep's own pattern, or through the instruction at `anchor` in another dep."""
    if d.get("pattern"):
        st, hit = classify(scan(img, d["pattern"]), num(d["rva"]) - d.get("poff", 0))
        return st, None if hit is None else hit + d.get("poff", 0)
    if d.get("anchor"):
        for e in deps:
            off = num(d["anchor"]) - num(e["rva"])
            size = len(e["bytes"].split()) if "bytes" in e else int(e["len"])
            if e["group"] != d["group"] or not e.get("pattern") or not 0 <= off < size:
                continue
            st, at = locate_dep(img, e, deps)
            if at is None:
                return st, None
            at += off
            to = at + d["insn_len"] + struct.unpack_from("<i", img.b, at + d["disp_off"])[0]
            return ("FOUND" if to == num(d["rva"]) else "MOVED"), to
    return "MISSING", None


def expected_callee(img, s, deps):
    """patcher.cpp ExpectedCallee: the function this call goes to, by the group's own dep or the site's callee_pattern"""
    for d in deps:
        if d["group"] == s["group"] and num(d["rva"]) == num(s["callee"]) and d.get("pattern"):
            at = locate_dep(img, d, deps)[1]
            if at is not None:
                return at
    hits = scan(img, s["callee_pattern"]) if s.get("callee_pattern") else []
    return hits[0] if len(hits) == 1 else None


def known_stamp():
    """the game version patches.json was written for (mod/shared/known_build.h)"""
    return num(re.search(r"#define N3KB_STAMP (0x[0-9A-Fa-f]+)", (ROOT / "mod" / "shared" / "known_build.h").read_text()).group(1))


def check_patches(img):
    doc = json.loads((ROOT / "mod" / "Nioh3EngineFix" / "patches.json").read_text())
    deps, known = doc.get("deps", []), img.stamp == known_stamp()
    out = []
    for s in doc["sites"]:
        rva = num(s["rva"])
        r = {"mod": "EF", "table": "patches.json", "id": s["id"], "kind": s["kind"], "rva": rva, "used_in": s["group"]}
        off = s.get("offset", 0)
        if s["kind"] == "vptr":  # the only aligned pointer to the function, which is found by its pattern
            st, fn = classify(scan(img, s["pattern"]), num(s["vtarget"]) - off)
            hit = None
            if fn is not None:
                want = struct.pack("<Q", img.base + fn + off)
                pos, found = 0, []
                while True:
                    pos = img.b.find(want, pos)
                    if pos < 0:
                        break
                    if pos % 8 == 0:
                        found.append(pos)
                    pos += 1
                st, hit = classify(found, rva)
            r["state"], r["new"] = st, hit
            out.append(r)
            continue
        st, hit = classify(scan(img, s["pattern"]), rva - off)
        new = hit + off if hit is not None else None
        if new is not None and "orig" in s:  # the pattern's wildcards inside the site are distances: checked by `callee` below
            wild = [t.startswith("?") for t in s["pattern"].split()]
            for k, x in enumerate(hexbytes(s["orig"])):
                if img.b[new + k] != x and not (off + k < len(wild) and wild[off + k]):
                    st = "BYTES"
        if new is not None and s.get("callee") and st in ("FOUND", "MOVED"):
            at = new + s.get("call_at", 0)
            if img.b[at] in (0xE8, 0xE9):
                goes = at + 5 + struct.unpack_from("<i", img.b, at + 1)[0]
                if goes != num(s["callee"]):
                    want = expected_callee(img, s, deps)
                    st = "MOVED" if goes == want else "BYTES"
                    if st == "BYTES":
                        r["used_in"] += " (goes to %X, expected %s)" % (goes, "not found" if want is None else "%X" % want)
        r["state"], r["new"] = st, new
        out.append(r)
    for i, d in enumerate(deps):  # original code a cave reproduces
        r = {"mod": "EF", "table": "patches.json deps", "id": "dep%d:%s" % (i, d["group"]), "kind": "dep", "rva": num(d["rva"]),
             "used_in": d["group"]}
        st, hit = locate_dep(img, d, deps)
        # as DepsOk: the exact code on the known build; on another one the pattern decides, it leaves only distances open
        if hit is not None and (known or not d.get("pattern")) and not dep_ok(img, d, hit):
            st = "BYTES"
        r["state"], r["new"] = st, hit
        out.append(r)
    return out


def natives(img):
    """BossRematch sites.cpp LoadNatives: the script native table {char* name, fn*}, located from "Mission::BossBattleMode"."""
    key = b"Mission::BossBattleMode\0"
    s = 0
    while True:
        s = img.b.find(key, s + 1)
        if s < 0:
            return {}, "name string not found"
        if img.b[s - 1] == 0:
            break
    ptr = struct.pack("<Q", img.base + s)
    p = -1
    while True:
        p = img.b.find(ptr, p + 1)
        if p < 0:
            return {}, "no pointer to the name"
        if p % 8 == 0:
            break
    lo, hi = img.base, img.base + img.size

    def entry(at):
        if at < 0 or at + 16 > len(img.b):
            return None
        n, f = struct.unpack_from("<QQ", img.b, at)
        if not (lo < n < hi and lo < f < hi):
            return None
        e = img.b.find(b"\0", n - lo, n - lo + 128)
        name = img.b[n - lo:e]
        if e < 0 or len(name) <= 2 or b"::" not in name or any(c < 0x20 or c > 0x7E for c in name):
            return None
        return name.decode(), f - lo

    for _ in range(4096):
        if not entry(p - 16):
            break
        p -= 16
    out = {}
    for _ in range(8192):
        e = entry(p)
        if not e:
            break
        out[e[0]] = e[1]
        p += 16
    return out, (None if len(out) >= 100 else "too few entries")


def check_sites(img):
    doc = json.loads((ROOT / "mod" / "Nioh3BossRematch" / "sites.json").read_text())
    out = []
    nat, nat_why = natives(img)
    for s in doc["sites"]:
        rva, kind, off = num(s["rva"]), s["kind"], s.get("offset", 0)
        r = {"mod": "BR", "table": "sites.json", "id": s["name"], "kind": kind, "rva": rva, "used_in": s["group"]}
        if kind == "native":  # found by name in the native table, then its head bytes must match the pattern
            f = nat.get(s["native"])
            if f is None:
                r["state"], r["new"] = "MISSING", None
                r["used_in"] += " (native table: %s)" % (nat_why or "name not in table")
            else:
                rx = compile_pattern(s["pattern"])[0]
                ok = rx.match(img.b, f) is not None
                r["state"], r["new"] = ("FOUND" if f == rva else "MOVED") if ok else "BYTES", f
            out.append(r)
            continue
        exp = (num(s["anchor"]) if kind == "global" else rva) - off
        hits = scan(img, s["pattern"])
        for o in s.get("older", []):  # the same function as an older game version compiled it, as sites.cpp does
            hits = hits or scan(img, o["pattern"])
        st, hit = classify(hits, exp)
        new = None
        if hit is not None:
            site = hit + off
            if kind == "global":
                disp = struct.unpack_from("<i", img.b, site + s["disp_off"])[0]
                new = site + s["insn_len"] + disp + s.get("addend", 0)
                if st == "FOUND" and new != rva:
                    st = "MOVED"
            else:
                new = site
                if kind == "call" and s.get("callee"):
                    tgt = site + 5 + struct.unpack_from("<i", img.b, site + 1)[0]
                    if st == "FOUND" and tgt != num(s["callee"]):
                        st = "MOVED"
        r["state"], r["new"] = st, new
        out.append(r)
    return out


def fixed_uses():
    """raw base+RVA uses (no pattern) from tools/check_fixed_rvas.py"""
    sys.path.insert(0, str(ROOT / "tools"))
    import check_fixed_rvas  # noqa: E402
    uses, _ = check_fixed_rvas.scan()
    allow = set()
    try:
        allow = {l.strip() for l in (ROOT / "tools" / "fixed_rvas_allow.txt").read_text().splitlines() if l.strip() and not l.startswith("#")}
    except OSError:
        pass
    out, seen = [], set()
    for u in uses:
        if u["kind"] == "bound" or (u.get("wrapped") and u.get("listed")):  # Grva + rvas.json: covered by check_rvas
            continue
        where = u.get("used_at", "%s:%d" % (u["file"], u["line"]))
        f = u["file"]
        if any(a == f + ":*" or a == "%s:0x%X" % (f, u["rva"]) or a == "%s:%s" % (f, hex(u["rva"])) for a in allow):
            continue
        mod = f.split("/")[1] if f.startswith("mod/") else "?"
        k = (mod, u["rva"], where)
        if k in seen:
            continue
        seen.add(k)
        out.append({"mod": SHORT.get(mod, mod), "table": "fixed", "id": "0x%X" % u["rva"], "kind": "raw", "rva": u["rva"],
                    "used_in": where, "state": "FIXED", "new": None})
    return out


def dump_matches_exe(dump: Image, exe: Image, exe_bytes: bytes):
    msgs, ok = [], True
    if (dump.stamp, dump.size) != (exe.stamp, exe.size):
        return False, ["stamp/size differ: dump %08X/%X exe %08X/%X" % (dump.stamp, dump.size, exe.stamp, exe.size)]
    if [(n, vs, va) for (n, vs, va, *_r) in dump.secs] != [(n, vs, va) for (n, vs, va, *_r) in exe.secs]:
        return False, ["section tables differ"]
    for name in (".pdata", ".rsrc"):
        for (n, vs, va, rs, ro, _c) in exe.secs:
            if n != name:
                continue
            ln = min(vs, rs)
            a = hashlib.sha256(exe_bytes[ro:ro + ln]).hexdigest()
            b = hashlib.sha256(dump.b[va:va + ln]).hexdigest()
            good = a == b
            ok &= good
            msgs.append("%s %d bytes %s (sha %s)" % (name, ln, "equal" if good else "DIFFER", a[:8]))
    msgs.insert(0, "stamp %08X, SizeOfImage %X, %d sections equal" % (exe.stamp, exe.size, len(exe.secs)))
    return ok, msgs


def asi_coverage(rows, asi_dir: pathlib.Path):
    """every pattern string of a mod's tables is inside its .asi / .dll"""
    pats = {}
    for mod, short in SHORT.items():
        ps = set()
        doc = json.loads((ROOT / "mod" / mod / "rvas.json").read_text())
        ps |= {e["pattern"] for e in doc["rvas"] if e.get("pattern")}
        if mod == "Nioh3EngineFix":
            ps |= {s["pattern"] for s in json.loads((ROOT / "mod" / mod / "patches.json").read_text())["sites"] if s.get("pattern")}
        if mod == "Nioh3BossRematch":
            ps |= {s["pattern"] for s in json.loads((ROOT / "mod" / mod / "sites.json").read_text())["sites"] if s.get("pattern")}
        pats[short] = ps
    out = {}
    for mod, short in SHORT.items():
        p = next((q for x in (".asi", ".dll") for q in [asi_dir / (DLL.get(mod, mod) + x)] if q.exists()), None)
        if p is None:
            out[short] = None
            continue
        b = p.read_bytes()
        missing = [x for x in pats[short] if x.encode() not in b]
        out[short] = (len(pats[short]) - len(missing), len(pats[short]), hashlib.sha256(b).hexdigest()[:8], missing[:3])
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dump", required=True)
    ap.add_argument("--exe")
    ap.add_argument("--asi")
    ap.add_argument("--json")
    ap.add_argument("--allow-moved", action="store_true")
    ap.add_argument("--simulate-patch", action="store_true",
                    help="self-test: insert 16 bytes into .text at +0x1C70140 (as tests/test_sites.py does) before checking; "
                         "entries after that point must come out MOVED, not FOUND")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()

    dump_b = pathlib.Path(a.dump).read_bytes()
    img = Image(dump_b)
    if a.simulate_patch:  # shift .text code after the cut by 16 bytes, keep the image size (drop 16 bytes of .text tail)
        lo, hi = img.exec[0]
        cut = lo + 0x1C70140
        b = bytearray(dump_b)
        b[cut:hi] = bytes([0xCC]) * 16 + bytes(b[cut:hi - 16])
        img = Image(bytes(b))
        img.stamp = 0  # not the known build any more
        print("SIMULATED PATCH: 16 bytes inserted at .text+0x1C70140 (RVA %X)" % cut)
    print("dump %s: sha %s stamp %08X SizeOfImage %X (v2.02 = 6AA7C106/52FB000)" % (
        a.dump, hashlib.sha256(dump_b).hexdigest()[:8], img.stamp, img.size))
    bad_hdr = False
    if a.exe:
        exe_b = pathlib.Path(a.exe).read_bytes()
        ok, msgs = dump_matches_exe(img, Image(exe_b), exe_b)
        print("exe  %s: sha %s; dump matches exe: %s" % (a.exe, hashlib.sha256(exe_b).hexdigest()[:8], "YES" if ok else "NO"))
        for m in msgs:
            print("     " + m)
        bad_hdr = not ok

    iat = img.iat()
    rows = []
    for mod in MODS:
        rows += check_rvas(img, mod, iat)
    rows += check_patches(img)
    rows += check_sites(img)
    rows += fixed_uses()

    states = ["FOUND", "MOVED", "MISSING", "AMBIG", "BYTES", "NOPAT", "FIXED"]
    print("\n%-6s %-18s %6s %s" % ("mod", "table", "total", "  ".join("%7s" % s for s in states)))
    for short in SHORT.values():
        for table in ("rvas.json", "patches.json", "patches.json deps", "sites.json", "fixed"):
            sub = [r for r in rows if r["mod"] == short and r["table"] == table]
            if not sub:
                continue
            print("%-6s %-18s %6d %s" % (short, table, len(sub), "  ".join("%7d" % sum(r["state"] == s for r in sub) for s in states)))
    tot = {s: sum(r["state"] == s for r in rows) for s in states}
    print("%-6s %-18s %6d %s" % ("all", "", len(rows), "  ".join("%7d" % tot[s] for s in states)))

    passing = PASS_STATES | ({"MOVED"} if a.allow_moved else set())
    fails = [r for r in rows if r["state"] not in passing]
    show = rows if a.verbose else [r for r in rows if r["state"] not in ("FOUND",)]
    if show:
        print("\n%-6s %-18s %-30s %-8s %-8s %10s %10s  %s" % ("mod", "table", "id", "kind", "state", "v2.02", "now", "used in"))
        for r in show:
            print("%-6s %-18s %-30s %-8s %-8s %10X %10s  %s" % (r["mod"], r["table"], r["id"][:30], r["kind"], r["state"], r["rva"],
                                                         "%X" % r["new"] if r.get("new") is not None else "-", r["used_in"][:60]))
    if a.asi:
        print("\n.asi tables (pattern strings present in the binary):")
        for short, v in asi_coverage(rows, pathlib.Path(a.asi)).items():
            if v is None:
                print("  %-6s no .asi" % short)
                continue
            have, n, sha, miss = v
            print("  %-6s %4d/%-4d sha %s%s" % (short, have, n, sha, ("  e.g. not in .asi: " + " | ".join(miss)) if miss else ""))
            if have != n:
                fails.append({"mod": short, "state": "ASI"})
    if a.json:
        pathlib.Path(a.json).write_text(json.dumps(rows, indent=1))
    verdict = "PASS" if not fails and not bad_hdr else "FAIL"
    print("\n%s: %d entries, %d not followable (%s)%s" % (
        verdict, len(rows), len(fails), ", ".join("%s %d" % (s, tot[s]) for s in states if tot[s] and s not in passing) or "none",
        "; dump does not match exe" if bad_hdr else ""))
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
