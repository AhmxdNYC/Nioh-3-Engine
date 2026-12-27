r"""_gamedump.py - the decrypted game images the offline tests read, and how a test finds its place in each of them.

    for img in dumps(sys.argv[1:]): ...      3.01.01, 3.00.02, 3.00.01 and 2.02, those that are there; none = [] and "SKIP: dumps not found"
                                             (fastrel then reports SKIP, never PASS; a failed check still fails)
    img.grva(0x435016)                       a rvas.json address (its key is the 2.02 address) on this version: the key itself on 2.02, its
                                             pattern on the others, like the mod's Grva()
    img.site("SNY1")                         a patches.json site by its pattern

Paths: dump files given as arguments (any order, the version is read from the file), else NIOH3_DUMP_30101, NIOH3_DUMP_30002, NIOH3_DUMP_30001 and
NIOH3_DUMP_202, else the usual folders. In a dump a file offset is the address. The dumps are private: never commit or upload one.
"""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

EF = pathlib.Path(__file__).resolve().parent.parent
REPO = EF.parent.parent
VERSIONS = {0x6B2D0427: "3.01.01", 0x6B223E95: "3.00.02", 0x6B1FC343: "3.00.01", 0x6AA7C106: "2.02"}
USUAL = {
    "NIOH3_DUMP_30101": [],
    "NIOH3_DUMP_30002": [pathlib.Path(r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe")],
    "NIOH3_DUMP_30001": [pathlib.Path(r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")],
    "NIOH3_DUMP_202": [REPO / "re" / "Nioh3.dump.exe", pathlib.Path(r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe")],
}
USUAL["NIOH3_DUMP_30101"].append(pathlib.Path(r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe"))


def pattern_re(pattern):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pattern.split()), re.S)


def matches(data, pattern):
    """data (bytes) is exactly the pattern"""
    return pattern_re(pattern).fullmatch(data) is not None


class Image:
    def __init__(self, path):
        self.path = pathlib.Path(path)
        with open(path, "rb") as f:
            self.data = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        self.pe = self.u32(0x3C)
        self.stamp = self.u32(self.pe + 8)
        self.version = VERSIONS.get(self.stamp)
        if not self.version:
            sys.exit(f"FAILED: {path}: no known game version (stamp {self.stamp:08X}); add it to _gamedump.py VERSIONS")
        nsec, opt = struct.unpack_from("<H", self.data, self.pe + 6)[0], struct.unpack_from("<H", self.data, self.pe + 20)[0]
        heads = [self.pe + 24 + opt + 40 * i for i in range(nsec)]
        self.code = [(self.u32(h + 12), self.u32(h + 12) + self.u32(h + 8)) for h in heads if self.u32(h + 36) & 0x20000000]
        self._found = {}

    def __getitem__(self, k):
        return self.data[k]

    def u32(self, a):
        return struct.unpack_from("<I", self.data, a)[0]

    def i32(self, a):
        return struct.unpack_from("<i", self.data, a)[0]

    def find(self, pattern):
        """every match in the code sections"""
        rx = pattern_re(pattern)
        return [m.start() for lo, hi in self.code for m in rx.finditer(self.data, lo, hi)]

    def one(self, pattern, what):
        if pattern not in self._found:
            self._found[pattern] = self.find(pattern)
        hits = self._found[pattern]
        if len(hits) != 1:
            raise LookupError(f"{self.version}: {what}: the pattern matches {len(hits)} times, not once")
        return hits[0]

    def grva(self, key):
        e = RVAS[key]
        if e["kind"] == "iat":
            return self.imports()[1][e["iat"].upper()]
        if self.version == "2.02":
            return key
        at = self.one(e["pattern"], f"rvas.json {key:X}") + e["offset"]
        return at if e["kind"] == "code" else at + e["insn_len"] + self.i32(at + e["disp_off"]) + e.get("addend", 0)

    def site(self, sid):
        s = SITES[sid]
        return self.one(s["pattern"], "patches.json " + sid) + s["offset"]

    def callee(self, a):
        """target of the E8 / E9 at a, else None"""
        return a + 5 + self.i32(a + 1) if self.data[a] in (0xE8, 0xE9) else None

    def callers(self, target, ops=b"\xE8"):
        out = []
        for lo, hi in self.code:
            for m in re.finditer(b"[" + re.escape(ops) + b"]", self.data[lo:hi - 4]):
                if lo + m.start() + 5 + self.i32(lo + m.start() + 1) == target:
                    out.append(lo + m.start())
        return out

    def text(self, a):
        return self.data[a:self.data.find(b"\0", a)].decode("ascii")

    def imports(self):
        """({DLL: [names]}, {"DLL!NAME": slot address}), both with the DLL and slot names in upper case; an ordinal is #n"""
        if "imports" not in self._found:
            dlls, slots, d = {}, {}, self.u32(self.pe + 24 + 112 + 8)
            while name := self.u32(d + 12):
                dll, ilt, ft, k = self.text(name).upper(), self.u32(d) or self.u32(d + 16), self.u32(d + 16), 0
                while v := struct.unpack_from("<Q", self.data, ilt + 8 * k)[0]:
                    fn = "#%d" % (v & 0xFFFF) if v >> 63 else self.text((v & 0x7FFFFFFF) + 2)
                    dlls.setdefault(dll, []).append(fn)
                    slots[f"{dll}!{fn}".upper()] = ft + 8 * k
                    k += 1
                d += 20
            self._found["imports"] = dlls, slots
        return self._found["imports"]


# every mod's table, Engine Fix's own rows first: code that moved to another mod took its rows along
RVAS = {}
for _t in [EF / "rvas.json", *sorted((REPO / "mod").glob("*/rvas.json")), *sorted((REPO / "mod" / "tools").glob("*/rvas.json"))]:
    for _e in json.loads(_t.read_text(encoding="utf-8"))["rvas"]:
        RVAS.setdefault(int(_e["rva"], 16), _e)
SITES = {s["id"]: s for s in json.loads((EF / "patches.json").read_text(encoding="utf-8"))["sites"]}


def dumps(args=()):
    if args:
        paths = [pathlib.Path(a) for a in args]
        gone = [str(p) for p in paths if not p.is_file()]
    else:
        # a path that somebody set and that is not there is a mistake, not a reason to skip
        gone = [f"{v} = {os.environ[v]}" for v in USUAL if os.environ.get(v) and not pathlib.Path(os.environ[v]).is_file()]
        paths = [p for v, usual in USUAL.items() for p in [next((q for q in ([pathlib.Path(os.environ[v])] if os.environ.get(v) else usual) if q.is_file()), None)] if p]
    if gone:
        sys.exit("FAILED: no such dump: " + ", ".join(gone))
    if not paths:
        print("SKIP: dumps not found (set NIOH3_DUMP_30101 / NIOH3_DUMP_30002 / NIOH3_DUMP_30001 / NIOH3_DUMP_202)")
        return []  # the test goes on: its other checks still count
    out = [Image(p) for p in paths]
    print("dumps: " + ", ".join(i.version for i in out) + "".join(f"; {v} not here" for v in VERSIONS.values() if v not in {i.version for i in out}))
    return out
