r"""test_r330_relocation.py - GH #330: the features a player on Nioh 3 3.00.01 saw skipped must find their own code on that
build, and still on 3.00.02 (the build the fixes target), by pattern only.

    py -I tests/test_r330_relocation.py [NEW_DUMP] [OLD_DUMP]

NEW_DUMP = decrypted 3.00.02 image (default D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe), OLD_DUMP = decrypted 3.00.01 image
(default D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe). Raw offset == RVA in both. For every feature of the #330 report it runs
the resolver the mod runs on a non-known build over both dumps:
  * patches.json sites of the group: unique pattern (vptr: the function by pattern + the only aligned pointer to it)
  * patches.json deps of the group: unique pattern (patcher::DepsOk unknown path) / data dep through its anchor, exact bytes
  * rvas.json entries the feature reads (Grva): unique pattern in both; the code around the hit is the same in both
    (rel32 / rip displacements masked) and a global is reached from that same code
and asserts every feature resolves, or is listed in EXPLAINED_SKIPS with the reason. Exit 1 on any failure.
The semantic proof of each wildcard (same call target / same global on both builds) is tools/gen_dep_patterns.py, which
only writes a dep pattern after it; this test re-runs the cheap part on every build.
"""
import importlib.util
import json
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
ROOT = MOD.parent.parent
NEW = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe")
OLD = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")

_spec = importlib.util.spec_from_file_location("derive_sites", ROOT / "mod/Nioh3BossRematch/tools/derive_sites.py")
ds = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ds)

# the #330 report (3.00.01, mod 2.0.9): feature -> what it needs. groups = patches.json groups (sites + deps);
# grva = rvas.json used_in files and/or explicit RVAs (the features that read game addresses through Grva)
OSD_RVAS = ["0x4759910", "0x45BA588", "0x45BAF54", "0x45BAF58", "0x45BB008", "0x45BAFF8"]
FEATURES = {
    "AS boot slots": {"groups": ["AS"], "grva": ["asyncslots.cpp"]},
    "POOLOPT MeshletCap": {"grva": ["poolopt.cpp"]},
    "POOLOPT HybridPin": {"grva": ["poolopt.cpp"]},
    "ReadFix (RC)": {"grva": ["readfix.cpp", "readprobe.cpp"]},
    "AiTimer120": {"grva": ["aitimer120.cpp"]},
    "GroupTimer120": {"grva": ["groupthink120.cpp"]},
    "overlay engine readouts": {"grva": OSD_RVAS},
}
for g in "FPC MW AW AABB GL1 LW TSQ TSM UTM IK WS DS MA BPO CP SPF PT1 PM RS".split():
    FEATURES[g] = {"groups": [g]}
EXPLAINED_SKIPS = {}  # feature -> why it deliberately stays off on 3.00.01 (none: every #330 feature resolves)


class Img:
    def __init__(self, path):
        self.b = path.read_bytes()
        self.secs = ds.exec_sections(self.b)
        pe = struct.unpack_from("<I", self.b, 0x3C)[0]
        self.stamp = struct.unpack_from("<I", self.b, pe + 8)[0]
        self.base = struct.unpack_from("<Q", self.b, pe + 24 + 24)[0]
        self.size = struct.unpack_from("<I", self.b, pe + 24 + 56)[0]
        self.iat = self._iat(pe)

    def is_exec(self, a):
        return any(va <= a < va + vs for va, vs in self.secs)

    def find(self, pattern, limit=3):
        return ds.count(self.b, self.secs, [None if t.startswith("?") else int(t, 16) for t in pattern.split()] if isinstance(pattern, str) else pattern, limit)

    def _iat(self, pe):
        out = {}
        imp = struct.unpack_from("<I", self.b, pe + 24 + 112 + 8)[0]
        while imp:
            ilt, _, _, name, iat = struct.unpack_from("<IIIII", self.b, imp)
            if not name:
                break
            dll = self.b[name:self.b.index(b"\0", name)].decode("latin1").lower()
            src, k = ilt or iat, 0
            while True:
                e = struct.unpack_from("<Q", self.b, src + 8 * k)[0]
                if not e:
                    break
                fn = "#%d" % (e & 0xFFFF) if e >> 63 else self.b[(e & 0x7FFFFFFF) + 2:self.b.index(b"\0", (e & 0x7FFFFFFF) + 2)].decode("latin1")
                out[("%s!%s" % (dll, fn)).lower()] = iat + 8 * k
                k += 1
            imp += 20
        return out


def hx(s):
    return bytes(int(x, 16) for x in s.split())


def fnv1a(b):
    h = 0x811C9DC5
    for x in b:
        h = ((h ^ x) * 0x01000193) & 0xFFFFFFFF
    return h


def locate_dep(img, d, deps):
    """patcher.cpp LocateDep + the exact-bytes check of DepsOk's unknown-build path; RVA or (None, why)"""
    if "pattern" in d:
        h = img.find(d["pattern"])
        return (h[0] + int(d.get("poff", 0)), None) if len(h) == 1 else (None, "%d pattern hits" % len(h))
    if "anchor" in d:
        an = int(d["anchor"], 16)
        for e in deps:
            er = int(e["rva"], 16)
            ln = len(hx(e["bytes"])) if "bytes" in e else int(e["len"])
            if e["group"] != d["group"] or not er <= an < er + ln or "pattern" not in e:
                continue
            a, why = locate_dep(img, e, deps)
            if a is None:
                return None, "anchor dep: " + why
            insn = a + (an - er)
            t = insn + d["insn_len"] + struct.unpack_from("<i", img.b, insn + d["disp_off"])[0]
            want = hx(d["bytes"]) if "bytes" in d else None
            ok = img.b[t:t + len(want)] == want if want else fnv1a(img.b[t:t + int(d["len"])]) == int(d["fnv1a"], 16)
            return (t, None) if ok else (None, "bytes at the anchor's target differ")
    return None, "no pattern (fixed RVA only)"


def resolve_site(img, s):
    if s["kind"] == "vptr":
        if not s.get("pattern"):
            return None, "vptr without a pattern"
        h = img.find(s["pattern"])
        if len(h) != 1:
            return None, "function: %d hits" % len(h)
        needle, slots, pos = struct.pack("<Q", img.base + h[0] + s.get("offset", 0)), [], 0
        while True:
            pos = img.b.find(needle, pos)
            if pos < 0:
                break
            if pos % 8 == 0 and not img.is_exec(pos):
                slots.append(pos)
            pos += 1
        return (slots[0], None) if len(slots) == 1 else (None, "%d slots" % len(slots))
    h = img.find(s["pattern"])
    return (h[0] + s["offset"], None) if len(h) == 1 else (None, "%d pattern hits" % len(h))


def resolve_rva(img, e):
    k = e["kind"]
    if k == "iat":
        a = img.iat.get(e["iat"].lower())
        return (a, None) if a else (None, "import missing")
    if k == "none":
        return None, "no pattern"
    h = img.find(e["pattern"])
    if len(h) != 1:
        return None, "%d pattern hits" % len(h)
    site = h[0] + e.get("offset", 0)
    if k == "code":
        return site, None
    return site + e["insn_len"] + struct.unpack_from("<i", img.b, site + e["disp_off"])[0] + e.get("addend", 0), None


def same_code(new, old, a, b, n=32):
    """the code at a (NEW) and b (OLD) is the same, rel32 / rip displacements masked"""
    pat = ds.wild_mask(new.b, a, n)
    return bool(pat) and all(p is None or old.b[b + i] == p for i, p in enumerate(pat))


def pacing_probe_errors(new, old):
    source = (MOD.parent / "framepacing/pm_probes.cpp").read_text()
    errors = []
    for name, rva in (("Watcher", 0x13E955A), ("Setter", 0x323DA8C)):
        pattern = re.search(r"k%s\[\] =\s*([^;]+);" % name, source).group(1)
        pattern = "".join(re.findall(r'"([^"]*)"', pattern))
        offset = int(re.search(r"k%sAt = (\d+);" % name, source).group(1))
        hits = [img.find(pattern) for img in (new, old)]
        if any(len(h) != 1 for h in hits) or hits[0][0] + offset != rva:
            errors.append("%s writer site differs" % name)
        elif not same_code(new, old, rva, hits[1][0] + offset, 6):
            errors.append("%s store differs between builds" % name)
    deps = re.search(r"kDeps\[\] = \{([^}]+)", source).group(1)
    for pattern in re.findall(r'"([^"]+)"', deps):
        if any(len(img.find(pattern)) != 1 for img in (new, old)):
            errors.append("missing or ambiguous PM dependency: %s" % pattern)
    return errors


def main():
    if not NEW.exists() or not OLD.exists():
        print("SKIP: dumps not found (%s, %s)" % (NEW, OLD))
        return 0
    new, old = Img(NEW), Img(OLD)
    assert new.stamp == 0x6B223E95 and old.stamp == 0x6B1FC343, "dumps: %X / %X" % (new.stamp, old.stamp)
    doc = json.loads((MOD / "patches.json").read_text(encoding="utf-8"))
    rvas = json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]
    own = {f: json.loads((MOD.parent / m / "rvas.json").read_text(encoding="utf-8"))["rvas"]  # features of a mod with its own table
           for f, m in (("AiTimer120", "framepacing"), ("GroupTimer120", "framepacing"), ("ReadFix (RC)", "streaming"))}
    bad_total = 0
    runs = []
    for feat, need in FEATURES.items():
        bad = []
        for g in need.get("groups", []):
            if g == "PM":
                bad.extend(pacing_probe_errors(new, old))
                continue
            sites = [s for s in doc["sites"] if s["group"] == g]
            if not sites and g != "AS":
                bad.append("group %s has no sites" % g)
            for s in sites:
                a, why = resolve_site(new, s)
                if a != int(s["rva"], 16):
                    bad.append("site %s on 3.00.02: %s" % (s["id"], why or "at %X" % a))
                b, why = resolve_site(old, s)
                if b is None:
                    bad.append("site %s on 3.00.01: %s" % (s["id"], why))
                elif s["kind"] != "vptr" and not same_code(new, old, a or 0, b, s["len"]):
                    bad.append("site %s: code differs on 3.00.01" % s["id"])
            for d in [d for d in doc["deps"] if d["group"] == g]:
                a, why = locate_dep(new, d, doc["deps"])
                if a != int(d["rva"], 16):
                    bad.append("dep %s on 3.00.02: %s" % (d["rva"], why or "at %X" % a))
                b, why = locate_dep(old, d, doc["deps"])
                if b is None:
                    bad.append("dep %s on 3.00.01: %s" % (d["rva"], why))
        feature_rvas = own.get(feat, rvas)
        wanted = [e for e in feature_rvas if e["rva"] in need.get("grva", []) or set(e.get("used_in", [])) & set(need.get("grva", []))]
        if need.get("grva") and not wanted:
            bad.append("no rvas.json entries for %s" % need["grva"])
        for e in wanted:
            a, why = resolve_rva(new, e)
            b, why2 = resolve_rva(old, e)
            if a is None or b is None:
                bad.append("Grva %s: %s" % (e["rva"], why or why2))
            elif e["kind"] in ("code", "global"):
                h = new.find(e["pattern"])[0] + e.get("offset", 0) if e["kind"] == "global" else a
                hb = old.find(e["pattern"])[0] + e.get("offset", 0) if e["kind"] == "global" else b
                if not same_code(new, old, h, hb, 24):
                    bad.append("Grva %s: code at the hit differs" % e["rva"])
        if bad and feat in EXPLAINED_SKIPS:
            print("%-26s SKIP (explained: %s)" % (feat, EXPLAINED_SKIPS[feat]))
            continue
        if bad:
            bad_total += 1
            print("%-26s FAIL: %s" % (feat, "; ".join(bad[:6])))
        else:
            runs.append(feat)
            print("%-26s OK on 3.00.01 and 3.00.02" % feat)
    print("%d/%d #330 features resolve on 3.00.01 and 3.00.02; %d explained skips" % (len(runs), len(FEATURES), len(EXPLAINED_SKIPS)))
    # GroupTimer120 writes its call (rvas 0x23D81A3) with one interlocked write: the whole 5 bytes or, when they straddle
    # (3.00.02 +265BE5F was "call write failed"), the rel32 alone (fps120/groupthink120_retarget.h). Both builds must fit one.
    call = next(e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"] if e["rva"].upper() == "0X23D81A3")
    for name, img in (("3.00.02", new), ("3.00.01", old)):
        a, why = resolve_rva(img, call)
        def fits(x, n):
            return x + n <= (x & ~7) + 8 or x + n <= (x & ~15) + 16
        ok = a is not None and img.b[a] == 0xE8 and (fits(a, 5) or fits(a + 1, 4))
        if not ok:
            bad_total += 1
        print("GroupTimer120 call write  %s on %s (+%X, %s)" % ("OK" if ok else "FAIL", name, a or 0,
              "not found: %s" % why if a is None else "whole call" if fits(a, 5) else "rel32 only" if fits(a + 1, 4) else "straddles"))
    return 1 if bad_total else 0


if __name__ == "__main__":
    sys.exit(main())
