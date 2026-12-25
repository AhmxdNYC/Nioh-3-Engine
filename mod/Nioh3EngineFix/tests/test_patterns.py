"""test_patterns.py - verify patches.json against the decrypted Nioh 3 image it was made for (stdlib only).

    py -I tests/test_patterns.py [path/to/Nioh3.dump.exe]

The dump is a memory-layout snapshot of the decrypted image (raw offset == RVA). The full checks need the build named in
patches.json "build". For a dump of any other build only the site patterns are checked (each must match exactly once):
the RVAs and original bytes in patches.json belong to one build. Addresses this file needs beyond patches.json are found
by pattern (rvas.json or a pattern written here), never typed in, so a new patches.json build needs no edit here. Checks:
  * build identity (PE TimeDateStamp / SizeOfImage) matches patches.json
  * every pattern matches EXACTLY ONCE in the executable sections (same scan scope as the mod) and
    resolves (match + offset) to the expected RVA
  * the dump's bytes at each site equal `orig`; sites are instruction-aligned in the pattern; no two sites overlap
    (except a `check` site that `supersedes` a `bytes` site over the same range: W1B over W1)
  * replacement shapes: bytes kind same length; call kind fits (E8 rel32 + nops); ripload is 6 bytes
  * values the mod reads from original bytes resolve to what the scripts hard-coded:
      W3 disp32 -> IAT slot of USER32!PeekMessageA, L1 / P7 / P11 callees, P8a-d all call the same function (GetFps)
  * experimental sites: `jmp` shapes, `vptr` slots (value = image base + vtarget, the only aligned pointer to it),
    `callee` E8 targets, `iat_name` FF 15 slots (ordinal imports as DLL!#n), and every `deps` range (exact bytes or
    FNV-1a) against the dump
  * src/patches_gen.h is in sync with patches.json
  * mod menu: the XInputGetState IAT slot and the engine stop-flag code it relies on (pause hint)
  * game 'menu open' getters, v2.02 0x5A37D4 / 0xD63C0 (pause hint, FG pause reason)
  * frame generation telemetry provenance: original game setter/gate/dirty-store bytes, their slots/flags,
    config descriptors 50/54 and path string (the mod no longer invokes those setters or accesses that file)
  * (info) any Lyall Nioh3Fix 0.0.6 pattern that lands within 32 bytes of one of our sites
"""
import sys as _efs_sys, pathlib as _efs_pl; _efs_sys.path.insert(0, str(_efs_pl.Path(__file__).resolve().parents[1] / "tools")); from ef_src import EfSrc  # src/ + feature folders (TASK #186944)
import json, re
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import _codehash  # noqa: E402
import _gamedump  # noqa: E402
import gen_header  # noqa: E402

DUMP = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(r"re\Nioh3.dump.exe")

NIOH3FIX_PATTERNS = [  # notes/nioh3fix-signatures.md (informational overlap check only)
    "41 ?? ?? ?? 04 00 00 00 EB ?? 41 ?? ?? ?? 03 00 00 00 EB ?? 8A ?? ?? 41 88 ?? ??",
    "4C 8D ?? ?? ?? ?? ?? 48 ?? ?? 41 ?? ?? ?? 75 ?? 8B ?? ?? ?? ?? ??",
    "48 89 ?? ?? 75 ?? 8B ?? ?? ?? ?? ?? 4C 8D ?? ?? 89 ?? ?? ?? 45 33 ??",
    "0F 28 ?? 48 83 ?? ?? C3 48 83 ?? ?? F3 0F ?? ?? ?? ?? ?? ?? E8 ?? ?? ?? ??",
    "89 ?? ?? ?? ?? ?? 8B ?? 48 69 ?? ?? ?? ?? ?? 80 ?? ?? ?? ?? ?? ?? 00 75 ??",
    "89 ?? ?? 49 8B ?? ?? 48 8B ?? FF 90 ?? ?? ?? ?? 8B ?? 33 ??",
    "4C 8B ?? 45 84 ?? 0F 85 ?? ?? ?? ?? 80 ?? ?? ?? 00 41 ?? 01 00 00 00",
    "E8 ?? ?? ?? ?? F3 0F ?? ?? ?? ?? ?? ?? F7 ?? 66 0F ?? ?? 0F ?? ??",
    "E8 ?? ?? ?? ?? 0F ?? ?? 0F ?? ?? F3 0F ?? ?? F3 0F ?? ?? 0F ?? ?? 76 ??",
    "8B ?? 48 8D ?? 78 E8 ?? ?? ?? ?? 0F 2F ?? ??",
    "BA 08 00 00 00 83 ?? 01 74 ?? 83 ?? 01 75 ??",
    "75 ?? E8 ?? ?? ?? ?? 41 ?? ?? 84 ?? 74 ?? 40 ?? ?? 49 8B ?? ?? ?? ?? ??",
    "44 39 ?? ?? ?? ?? ?? 75 ?? 45 89 ?? ?? E9 ?? ?? ?? ?? 45 38 ?? ?? 0F 85 ?? ?? ?? ??",
    "45 89 ?? ?? 48 8B ?? ?? ?? ?? ?? 48 85 ?? 74 ?? 89 ?? ?? ?? ?? ?? 48 83 ?? ?? C3",
    "48 8B ?? ?? 0F 28 ?? 48 8B ?? 48 ?? ?? 74 ?? 48 8B ?? ??",
]


def parse_pattern(p):
    toks = p.split()
    return bytes(0 if t == "??" else int(t, 16) for t in toks), [t == "??" for t in toks]


def exec_sections(img):
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    nsec = struct.unpack_from("<H", img, pe + 6)[0]
    opt = pe + 24
    sh = opt + struct.unpack_from("<H", img, pe + 20)[0]
    secs = []
    for i in range(nsec):
        vs, va = struct.unpack_from("<II", img, sh + 40 * i + 8)
        ch = struct.unpack_from("<I", img, sh + 40 * i + 36)[0]
        if ch & 0x20000000:
            secs.append((va, vs))
    return secs


def find_all(img, secs, pattern, limit=1000):
    pat, wild = parse_pattern(pattern)
    # anchor = longest exact run (same strategy as the mod's scanner)
    best = blen = cur = cs = 0
    for i, w in enumerate(wild):
        if w:
            cur = 0
            continue
        if cur == 0:
            cs = i
        cur += 1
        if cur > blen:
            best, blen = cs, cur
    anchor = pat[best:best + blen]
    hits = []
    for va, vs in secs:
        end = va + vs
        pos = va
        while len(hits) < limit:
            j = img.find(anchor, pos, end)
            if j < 0:
                break
            st = j - best
            if st >= va and st + len(pat) <= end and all(w or img[st + k] == pat[k] for k, w in enumerate(wild)):
                hits.append(st)
            pos = j + 1
    return hits


def iat_names(img):
    """IAT slot rva -> 'DLL!name' from the import directory of the dump."""
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    dd = pe + 24 + 112
    imp = struct.unpack_from("<I", img, dd + 8)[0]
    res = {}
    d = imp
    while True:
        oft, _, _, name_rva, ft = struct.unpack_from("<IIIII", img, d)
        if name_rva == 0:
            break
        dll = img[name_rva:img.index(b"\0", name_rva)].decode("ascii").upper()
        th = oft or ft
        i = 0
        while True:
            ent = struct.unpack_from("<Q", img, th + 8 * i)[0]
            if ent == 0:
                break
            if not ent >> 63:
                nm = img[ent + 2:img.index(b"\0", ent + 2)].decode("ascii")
                res[ft + 8 * i] = dll + "!" + nm
            elif oft:
                res[ft + 8 * i] = dll + "!#%d" % (ent & 0xFFFF)
            i += 1
        d += 20
    return res


def xinput_getstate_slots(img):
    """IAT slot rvas of XInputGetState (ordinal 2 of xinput1_x, or by name) - the mod menu hooks that slot."""
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    imp = struct.unpack_from("<I", img, pe + 24 + 112 + 8)[0]
    out = []
    d = imp
    while True:
        oft, _, _, name_rva, ft = struct.unpack_from("<IIIII", img, d)
        if name_rva == 0:
            break
        dll = img[name_rva:img.index(b"\0", name_rva)].decode("ascii").upper()
        if dll.startswith("XINPUT") and oft:
            i = 0
            while True:
                ent = struct.unpack_from("<Q", img, oft + 8 * i)[0]
                if ent == 0:
                    break
                if ent >> 63:
                    if dll.startswith("XINPUT1_") and ent & 0xFFFF == 2:
                        out.append(ft + 8 * i)
                elif img[ent + 2:img.index(b"\0", ent + 2)] == b"XInputGetState":
                    out.append(ft + 8 * i)
                i += 1
        d += 20
    return out


def lo_sim(img, by_id, iat, check):
    """Runs 1A3146A..1A31486 (stock, RWb rewrite, LO cave word 0/1) through a tiny interpreter; compares ebx + calls."""
    src = (ROOT / ".." / "loading" / "loadonly.cpp").read_text(encoding="utf-8")
    m = re.search(r"kRwbCave\[0x4C\] = \{(.*?)\};", src, re.S)
    if not check(m is not None, "LO: kRwbCave not found in ../loading/loadonly.cpp"):
        return False
    body = re.sub(r"/\*.*?\*/|//[^\n]*", "", m.group(1), flags=re.S)
    cave = bytes(int(t, 0) for t in body.replace(",", " ").split())
    if not check(len(cave) == 0x4C, "LO: kRwbCave is %d bytes, expected 0x4C" % len(cave)):
        return False
    SITE = int(by_id["RWb"]["rva"], 16)
    BACK, SKIP, CAVE = SITE + 6, SITE + 28, 0x7000000
    cave = bytearray(cave)
    for off, val in ((0x15, BACK), (0x31, BACK), (0x3F, SKIP)):  # what InstallRwb fills in (base 0 here)
        cave[off:off + 8] = struct.pack("<Q", val)
    sleep_slot = SITE + 22 + 6 + struct.unpack_from("<i", img, SITE + 22 + 2)[0]
    wake_callee = SITE + 14 + struct.unpack_from("<i", img, SITE + 10)[0]
    ok = check(iat.get(sleep_slot) == "KERNEL32.DLL!Sleep", "LO: 0x%X does not call Sleep" % (SITE + 22))

    def run(mem_patch, word, ebx):
        def rd(a, n):
            if CAVE <= a < CAVE + len(cave):
                b = bytes(cave[a - CAVE:a - CAVE + n])
                if a - CAVE == 0x48 and n == 4:
                    return struct.pack("<I", word)
                return b
            out = bytearray(img[a:a + n])
            for pa, pb in mem_patch.items():
                for k in range(len(pb)):
                    if a <= pa + k < a + n:
                        out[pa + k - a] = pb[k]
            return bytes(out)
        pc, zf, edx, rcx, ev = SITE, None, None, "?", []
        for _ in range(64):
            if pc == SKIP:
                return ebx & 0xFFFFFFFF, tuple(ev)
            b = rd(pc, 8)
            if b[:2] == b"\x83\x3D":
                d = struct.unpack_from("<i", b, 2)[0]
                zf = struct.unpack("<I", rd(pc + 7 + d, 4))[0] == b[6]
                pc += 7
            elif b[0] == 0x75:
                pc += 2 + (0 if zf else struct.unpack_from("<b", b, 1)[0])
            elif b[:2] == b"\x8B\x95":
                edx = ("[rbp+%X]" % struct.unpack_from("<i", b, 2)[0]); pc += 6
            elif b[:3] == b"\x48\x8B\xCD":
                rcx = "rbp"; pc += 3
            elif b[0] == 0xE8:
                t = pc + 5 + struct.unpack_from("<i", b, 1)[0]
                ev.append(("call %X" % t, rcx, edx)); pc += 5; rcx = edx = "clobbered"
            elif b[:2] == b"\xFF\xC3":
                ebx += 1; zf = (ebx & 0xFFFFFFFF) == 0; pc += 2
            elif b[:2] == b"\xFF\xCB":
                ebx -= 1; zf = (ebx & 0xFFFFFFFF) == 0; pc += 2
            elif b[:2] == b"\x84\xDB":
                zf = (ebx & 0xFF) == 0; pc += 2
            elif b[:2] == b"\x33\xC9":
                rcx = 0; pc += 2
            elif b[:2] == b"\xFF\x15":
                slot = pc + 6 + struct.unpack_from("<i", b, 2)[0]
                ev.append(("call [%s]" % iat.get(slot), rcx)); pc += 6
            elif b[:2] == b"\xFF\x25":
                pc = struct.unpack("<Q", rd(pc + 6 + struct.unpack_from("<i", b, 2)[0], 8))[0]
            elif b[0] == 0xE9:
                pc += 5 + struct.unpack_from("<i", b, 1)[0]
            elif b[0] == 0x90:
                pc += 1
            else:
                return ("undecoded %X: %s" % (pc, b.hex()), ())
        return ("no exit", ())

    # what RWb did in place until 2.0.28 (unsafe to write: tools/patch_returns.py) is the model for the cave: inc ebx; test bl,bl;
    # jne +16h; mov edx,[rbp+3A8h]; mov rcx,rbp; call <wake>; xor ecx,ecx
    rwb_patch = {SITE: bytes.fromhex("FFC384DB75168B95A8030000488BCDE8") + struct.pack("<i", wake_callee - (SITE + 20)) + b"\x33\xC9"}
    rel = CAVE - (SITE + 5)
    lo_patch = {SITE: b"\xE9" + struct.pack("<i", rel) + b"\x90"}
    for hi in (0x0, 0x1200):
        for bl in range(256):
            e0 = hi + bl
            st, rb = run({}, 0, e0), run(rwb_patch, 0, e0)
            c0, c1 = run(lo_patch, 0, e0), run(lo_patch, 1, e0)
            ok &= check(c0 == st, "LO: cave word 0 differs from stock at ebx %X: %s vs %s" % (e0, c0, st))
            ok &= check(c1 == rb, "LO: cave word 1 differs from RWb at ebx %X: %s vs %s" % (e0, c1, rb))
            ok &= check(bool(st[1]) and st[1][0][0] == ("call %X" % wake_callee) and st[1][0][1] == "rbp", "LO: stock path does not wake via %X" % wake_callee)
            if not ok:
                return False
    # sanity: RWb skips the wake unless bl wraps, stock always wakes
    ok &= check(len(run(rwb_patch, 0, 5)[1]) == 0 and len(run(rwb_patch, 0, 0xFF)[1]) == 2, "LO: RWb reference semantics unexpected")
    return ok


def resolve_rvas(img, secs, iat):
    """v2.02 RVA -> RVA in this dump, from every mod's rvas.json (mirrors gamerva.cpp Grva()); an address not found is missing"""
    iat_rev = {v.upper(): k for k, v in iat.items()}
    out = {}
    for e in _gamedump.RVAS.values():
        rva = int(e["rva"], 16)
        if e["kind"] == "iat":
            out[rva] = iat_rev.get(e["iat"].upper(), 0)
            continue
        hits = find_all(img, secs, e["pattern"], limit=2)
        if len(hits) != 1:
            continue
        a = hits[0] + e["offset"]
        if e["kind"] == "code":
            out[rva] = a
        elif e["kind"] == "global":
            out[rva] = a + e["insn_len"] + struct.unpack_from("<i", img, a + e["disp_off"])[0] + e.get("addend", 0)
    return out


# Every way a source file installs a patches.json group by name: dllmain.cpp expGroup("X") / expOn("X"), and the feature
# files' InstallCtx calls c.group("X") / c.on("X") (mod/shared/ef_feature.h), whatever the variable is called.
RX_INSTALL = re.compile(r'\b(?:expGroup|expOn|\w+\.group|\w+\.on)\("(\w+)"')


def unresolved_groups(src, groups):
    """(groups the source installs, those of them that patches.json "groups" never resolves)"""
    used = set(RX_INSTALL.findall(src))
    return used, sorted(used - {g["group"] for g in groups if g["resolve"].strip() != "false"})


def other_build(doc, img, secs):
    """a dump patches.json was not made for: every code-site pattern must still match exactly once"""
    bad = [(s["id"], n) for s in doc["sites"] if s["kind"] != "vptr"
           for n in [len(find_all(img, secs, s["pattern"], limit=2))] if n != 1]
    n = sum(s["kind"] != "vptr" for s in doc["sites"])
    print("not the build of patches.json (%s): only the site patterns are checked" % doc["build"]["name"])
    print("site patterns that match exactly once: %d/%d" % (n - len(bad), n))
    for sid, k in bad:
        print("  - %s: %s" % (sid, "not found" if k == 0 else "matches more than once"))
    return 1 if bad else 0


def main():
    fails = []

    def check(cond, msg):
        if not cond:
            fails.append(msg)
        return cond

    doc = json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))
    img = DUMP.read_bytes()
    secs = exec_sections(img)
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    ts = struct.unpack_from("<I", img, pe + 8)[0]
    soi = struct.unpack_from("<I", img, pe + 24 + 56)[0]
    print("dump %s  TimeDateStamp 0x%08X  SizeOfImage 0x%X  exec sections %s"
          % (DUMP.name, ts, soi, ", ".join("%X+%X" % s for s in secs)))

    if (ts, soi) != (int(doc["build"]["timestamp"], 16), int(doc["build"]["size_of_image"], 16)):
        return other_build(doc, img, secs)

    iat = iat_names(img)
    rva_map = resolve_rvas(img, secs, iat)
    grva = lambda r: rva_map.get(r, 0)

    def rip(at, ln, disp_at):
        return at + ln + struct.unpack_from("<i", img, at + disp_at)[0]

    def find_one(pattern, what):
        """the single match of a pattern, or 0 (reported)"""
        hits = find_all(img, secs, pattern, limit=3)
        return hits[0] if check(len(hits) == 1, "%s: pattern matched %d times (need exactly 1)" % (what, len(hits))) else 0

    ranges = []
    p8_targets = set()
    print("%-4s %-8s %9s %4s %6s  %s" % ("id", "group", "rva", "len", "hits", "result"))
    ib0 = struct.unpack_from("<Q", img, pe + 24 + 24)[0]
    for s in doc["sites"]:
        sid, rva, ln = s["id"], int(s["rva"], 16), s["len"]
        if s["kind"] == "vptr":
            # aligned pointer in .rdata (no code pattern): value = image base + vtarget, and it is the only such pointer
            want = ib0 + int(s["vtarget"], 16)
            ok = check(ln == 8 and rva % 8 == 0, "%s: vptr must be an aligned 8-byte slot" % sid)
            ok &= check(struct.unpack_from("<Q", img, rva)[0] == want, "%s: slot 0x%X != base+%s" % (sid, rva, s["vtarget"]))
            needle, n, pos = struct.pack("<Q", want), 0, 0
            while True:
                pos = img.find(needle, pos)
                if pos < 0:
                    break
                n += pos % 8 == 0
                pos += 1
            ok &= check(n == 1, "%s: %d aligned pointers to %s in the image (need exactly 1, the slot)" % (sid, n, s["vtarget"]))
            ok &= check(s.get("target") in gen_header.TARGETS[1:], "%s: unknown target" % sid)
            ranges.append((rva, rva + ln, sid))
            print("%-4s %-8s %9X %4d %6s  %s" % (sid, s["group"], rva, ln, "-", "OK" if ok else "FAIL"))
            continue
        off = s["offset"]
        orig = bytes(int(x, 16) for x in s["orig"].split())
        pat, wild = parse_pattern(s["pattern"])
        ok = True
        ok &= check(len(orig) == ln, "%s: orig length %d != len %d" % (sid, len(orig), ln))
        ok &= check(off + ln <= len(pat), "%s: site extends past pattern" % sid)
        hits = find_all(img, secs, s["pattern"])
        ok &= check(len(hits) == 1, "%s: pattern matched %d times (need exactly 1)" % (sid, len(hits)))
        if hits:
            ok &= check(hits[0] + off == rva, "%s: resolves to 0x%X, expected 0x%X" % (sid, hits[0] + off, rva))
        ok &= check(img[rva:rva + ln] == orig, "%s: dump bytes at 0x%X != orig" % (sid, rva))
        # exact (non-wildcard) pattern bytes inside the site must equal orig
        ok &= check(all(wild[off + k] or pat[off + k] == orig[k] for k in range(ln)), "%s: pattern/orig disagree" % sid)
        k = s["kind"]
        if k == "bytes":
            ok &= check(len(s["new"].split()) == ln, "%s: replacement length" % sid)
        elif k == "call":
            ca = int(s.get("call_at", 0))
            ok &= check(ca + 5 <= ln and ln - ca - 5 in (0, 1, 2, 3, 5), "%s: call does not fit / bad nop pad" % sid)
            ok &= check(s.get("target") in gen_header.TARGETS[1:], "%s: unknown target" % sid)
        elif k == "jmp":
            ok &= check(ln - 5 in (0, 1, 2, 3, 4, 5), "%s: jmp does not fit / bad nop pad" % sid)
            ok &= check(s.get("target") in gen_header.TARGETS[1:], "%s: unknown target" % sid)
        elif k == "check":
            pass  # verified like every site (pattern, RVA, bytes), never written (GP marker code, 1.7.0)
            if "supersedes" in s:  # 1.7.42 W1B: a module cave over another group's in-place bytes (same range; either is accepted)
                sup = next((t for t in doc["sites"] if t["id"] == s["supersedes"]), None)
                ok &= check(sup is not None and sup["kind"] == "bytes" and int(sup["rva"], 16) == rva and sup["len"] == ln
                            and sup["orig"] == s["orig"], "%s: supersedes %s but the ranges / orig differ" % (sid, s["supersedes"]))
        elif k == "ripload":
            ok &= check(ln == 6 and len(s["opcode"].split()) == 2, "%s: ripload must be 6 bytes" % sid)
            ok &= check(s.get("data") in gen_header.DATAS[1:], "%s: unknown data slot" % sid)
        else:
            ok &= check(False, "%s: unknown kind %s" % (sid, k))
        reads = s.get("reads")
        if reads == "iat_disp32@2":
            slot = rva + 6 + struct.unpack_from("<i", orig, 2)[0]
            ok &= check(iat.get(slot) == "USER32.DLL!PeekMessageA", "%s: disp32 -> 0x%X = %s" % (sid, slot, iat.get(slot)))
        elif reads == "callee_rel32@6":
            ok &= check(rva + 10 + struct.unpack_from("<i", orig, 6)[0] == 0x995BC8, "%s: callee != 0x995BC8" % sid)
        elif reads == "callee_rel32@1":
            want = {"P11": 0x8165B4, "T3": 0x4E90C8, "T4": 0x4E90C8, "T5": 0x4E90C8}.get(sid, 0xCFD54)  # P11 (GH #159): hit-stop drain; T3-T5 (RealTick): the tick gate; P7: GetDelta60
            ok &= check(rva + 5 + struct.unpack_from("<i", orig, 1)[0] == want, "%s: callee != 0x%X" % (sid, want))
        if "callee" in s:
            ok &= check(orig[0] == 0xE8 and rva + 5 + struct.unpack_from("<i", orig, 1)[0] == int(s["callee"], 16),
                        "%s: E8 target != %s" % (sid, s["callee"]))
        if "iat_name" in s:
            at = int(s["iat_disp_at"])
            slot = rva + at + 4 + struct.unpack_from("<i", orig, at)[0]
            ok &= check(orig[at - 2:at] == b"\xFF\x15" and iat.get(slot, "").upper() == s["iat_name"].upper(),
                        "%s: call [rip+disp] -> 0x%X = %s, expected %s" % (sid, slot, iat.get(slot), s["iat_name"]))
        if sid.startswith("P8"):
            p8_targets.add(rva + 5 + struct.unpack_from("<i", orig, 1)[0])
        ranges.append((rva, rva + ln, sid))
        print("%-4s %-8s %9X %4d %6d  %s" % (sid, s["group"], rva, ln, len(hits), "OK" if ok else "FAIL"))

    # coexistence: TSb sits 5 bytes after R1j; its pattern must still match once R1/R1j are written (R1 first)
    by_id = {s["id"]: s for s in doc["sites"]}
    if "TSb" in by_id and "R1j" in by_id:
        r1img = bytearray(img)
        for sid in ("R1j",):
            s = by_id[sid]
            a = int(s["rva"], 16)
            r1img[a:a + s["len"]] = bytes(int(x, 16) for x in s["new"].split())
        hits_r1 = find_all(bytes(r1img), secs, by_id["TSb"]["pattern"])
        check(hits_r1 == [int(by_id["TSb"]["rva"], 16) - by_id["TSb"]["offset"]],
              "TSb pattern does not survive R1j being patched (%d hits)" % len(hits_r1))
        print("coexistence: TSb pattern still unique with R1j written: %s" % ("OK" if len(hits_r1) == 1 else "FAIL"))

    # dependencies of the caves: original code they reproduce or rely on beyond their own site
    deps = doc.get("deps", [])
    # a dep belongs to a group with sites, or to a declared group whose site a feature writes itself (LO: loadonly.cpp)
    groups = {s["group"] for s in doc["sites"]} | {g["group"] for g in doc["groups"]}

    def fnv1a(b):
        h = 0x811C9DC5
        for x in b:
            h = ((h ^ x) * 0x01000193) & 0xFFFFFFFF
        return h
    dep_ok = 0
    for d in deps:
        a = int(d["rva"], 16)
        good = d["group"] in groups
        if "bytes" in d:
            want = bytes(int(x, 16) for x in d["bytes"].split())
            good = good and img[a:a + len(want)] == want
        else:
            good = good and fnv1a(img[a:a + int(d["len"])]) == int(d["fnv1a"], 16)
        dep_ok += good
        check(good, "dep %s @0x%X (%s) differs from the dump" % (d["group"], a, d.get("what", "")))
    print("deps: %d/%d dependency ranges match the dump" % (dep_ok, len(deps)))

    check(p8_targets == {0xA3088}, "P8 call targets %s != {GetFps 0xA3088}" % sorted(hex(t) for t in p8_targets))
    ranges.sort()
    sup_pairs = {frozenset((s["id"], s["supersedes"])) for s in doc["sites"] if "supersedes" in s}
    for (a0, a1, an), (b0, b1, bn) in zip(ranges, ranges[1:]):
        check(a1 <= b0 or (frozenset((an, bn)) in sup_pairs and (a0, a1) == (b0, b1)), "sites %s and %s overlap" % (an, bn))
    ids = [s["id"] for s in doc["sites"]]
    check(len(ids) == len(set(ids)), "duplicate site ids")

    hdr = (EfSrc(ROOT) / "patches_gen.h").read_text(encoding="utf-8")
    check(hdr == gen_header.render(doc), "src/patches_gen.h out of sync with patches.json (run py tools/gen_header.py)")

    # mod menu (mod/tools/menu/menu.cpp) assumptions about DLC2 - not patch sites, but read/hooked at run time
    xin = xinput_getstate_slots(img)
    xslot = grva(0x38E2C50)
    check(xslot != 0 and xin == [xslot], "menu: XINPUT1_4 ordinal-2 (XInputGetState) IAT slots %s != [0x%X]" % ([hex(x) for x in xin], xslot))
    x1 = int(by_id["X1"]["rva"], 16)  # the active-pad scan calls XInputGetState through that slot
    check(img[x1:x1 + 2] == b"\xFF\x15" and rip(x1, 6, 2) == xslot, "menu: call at 0x%X does not go through the XInputGetState IAT slot" % x1)
    n0 = len(fails)
    find_one("80 BF 94 05 00 00 00 74 0A 83 A7 2C 06 00 00 00 0F 57 D2 80 BF 93 05 00 00 00", "menu: FrameDtSetup 594/593 stop time (DLC2 +8)")
    find_one("80 79 04 00 74 06 B8 04 00 00 00 C3 80 39 00 75 24 80 79 01 00 75 1E", "menu: GetStopState(G+590)")
    # stop block latch: 6 flags from the counters at +8 (too short to be unique: it must sit in the frame code before P2)
    p2 = int(by_id["P2"]["rva"], 16)
    check(img.count(bytes.fromhex("488D510841B806000000"), p2 - 0x1000, p2) == 1, "menu: stop block latch before P2 differs")
    print("menu: XInputGetState IAT slot %s, stop-flag code %s" % (", ".join("0x%X" % x for x in xin) or "MISSING", "OK" if len(fails) == n0 else "DIFFERS"))

    # "a game menu is open" getters (menu.cpp pause hint + FG pause reason, 1.7.13): called at run time, not patched
    def masked_at(a, hx):
        pat, wild = parse_pattern(hx)
        return a != 0 and all(w or img[a + k] == pat[k] for k, w in enumerate(wild))

    ma_, mb_ = grva(0x5A37D4), grva(0xD63C0)
    gm_ok = check(masked_at(ma_, "40 53 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B 98 90 01 00 00 48 85 DB 74 1D 48 8B 03 48 8B CB FF 90 00 01 00 00 "
                                 "84 C0 74 0D 48 8B 03 48 8B CB FF 50 48 84 C0 75 08 32 C0 48 83 C4 20 5B C3 B0 01 EB F6")
                  and masked_at(mb_, "48 8B 0D ?? ?? ?? ?? 48 85 C9 74 07 48 8B 01 48 FF 60 08 32 C0 C3"),
                  "menu: game 'menu open' getters 0x%X / 0x%X differ" % (ma_, mb_))
    gm_ok = gm_ok and check(rip(ma_ + 6, 7, 3) == grva(0x45C84A8) != 0, "menu: 0x%X does not read the screen manager 0x%X" % (ma_, grva(0x45C84A8)))
    print("menu: game 'menu open' getters %X / %X %s" % (ma_, mb_, "OK" if gm_ok else "DIFFER"))

    # Original-game provenance for read-only FG telemetry. No mod setter/dirty-store call remains.
    n0 = len(fails)
    fgtype = grva(0x45BB008)  # FRAME_GENERATION, from its own rvas.json pattern
    fset = find_one("40 53 48 83 EC 20 8B D9 E8 ?? ?? ?? ?? 33 C9 84 C0 74 3E 89 1D ?? ?? ?? ?? 83 EB 01 74 20 83 FB 02 74 09 "
                    "48 89 0D ?? ?? ?? ?? EB 2B C7 05 ?? ?? ?? ?? 01 00 00 00 89 0D ?? ?? ?? ?? EB 19 48 C7 05 ?? ?? ?? ?? 01 "
                    "00 00 00 89 0D ?? ?? ?? ?? EB 06 89 0D ?? ?? ?? ??", "fg: FrameGenSettingWrite")
    favail = find_one("48 83 EC 28 83 E9 01 74 16 83 E9 01 74 0D 83 F9 01 75 08 8A 05 ?? ?? ?? ?? EB 0F B0 01 EB 0B E8 ?? ?? ?? ?? "
                      "8A 80 F0 00 00 00 48 83 C4 28 C3", "fg: IsFrameGenTypeAvailable")
    watch = find_one("FF 15 ?? ?? ?? ?? 8B 05 ?? ?? ?? ?? 3B 83 CC 01 00 00 74 1E 48 8B 8B", "fg: display watcher")
    if fset and favail and watch and check(fgtype != 0, "fg: FRAME_GENERATION not found (rvas.json 0x45BB008)"):
        check(rip(fset + 0x13, 6, 2) == fgtype, "fg: FrameGenSettingWrite does not store FRAME_GENERATION 0x%X" % fgtype)
        check(rip(watch + 6, 6, 2) == fgtype, "fg: display watcher does not read FRAME_GENERATION 0x%X" % fgtype)
        check(rip(favail + 0x13, 6, 2) == fgtype + 0x8EF2, "fg: IsFrameGenTypeAvailable does not read g_XessFgAvailable")
        check(masked_at(rip(favail + 0x1F, 5, 1), "48 83 EC 28 65 48 8B 04 25 58 00 00 00 BA 18 00 00 00 48 8B 08 8B 04 0A 39 05 ?? ?? ?? ?? "
                                                  "0F 8F ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 83 C4 28 C3"),
              "fg: IsFrameGenTypeAvailable does not call SlGetFeatureSupport (returns the caps static)")
        calls = [i for va, vs in secs for i in range(va, va + vs - 5) if img[i] == 0xE8 and rip(i, 5, 1) == fset]
        check(len(calls) == 1 and img[calls[0] - 2:calls[0]] == b"\x8B\xCF", "fg: FrameGenSettingWrite callers %s (need SetOptionValue's only)" % [hex(c) for c in calls])
    ib = struct.unpack_from("<Q", img, pe + 24 + 24)[0]

    def cstr(va):
        a = va - ib
        end = img.find(b"\0", a) if 0 < a < len(img) else -1
        return img[a:end].decode("latin1") if end >= 0 else None

    def option_desc(name):
        """[(address, value names)] of the option descriptors (30h bytes: name, values, .., count at +24h) with this name"""
        out = []
        for m in re.finditer(re.escape(b"\0" + name.encode() + b"\0"), img):
            needle, pos = struct.pack("<Q", ib + m.start() + 1), -1
            while (pos := img.find(needle, pos + 1)) >= 0:
                vals, cnt = struct.unpack_from("<Q", img, pos + 8)[0] - ib, struct.unpack_from("<i", img, pos + 0x24)[0]
                if pos % 8 == 0 and 0 < cnt <= 16 and 0 < vals < len(img) - 8 * cnt:
                    out.append((pos, [cstr(struct.unpack_from("<Q", img, vals + 8 * i)[0]) for i in range(cnt)]))
        return out

    dfg, drs = option_desc("FRAME_GENERATION"), option_desc("RESOLUTION_SCALING")
    check([v for _, v in dfg] == [["OFF", "DLSS", "FSR", "XeSS"]], "fg: FRAME_GENERATION descriptor = %s" % dfg)
    check([v for _, v in drs] == [["OFF", "DLSS", "FSR", "XESS"]], "fg: RESOLUTION_SCALING descriptor = %s" % drs)
    check(bool(dfg and drs) and dfg[0][0] - drs[0][0] == (54 - 50) * 0x30, "fg: the two descriptors are not entries 54 and 50 of one table")
    check(len(re.findall(re.escape("\\koeitecmo\\nioh3\\config.xml\0".encode("utf-16-le")), img, re.I)) == 1, "fg: config path string not found once")
    print("fg: setter/gate bytes, references, descriptors 50/54, config path %s" % ("OK" if len(fails) == n0 else "DIFFER"))

    near = []
    for p in NIOH3FIX_PATTERNS:
        for h in find_all(img, secs, p, limit=50):
            plen = len(p.split())
            for (r0, r1, sid) in ranges:
                if h < r1 + 32 and r0 < h + plen + 32:
                    near.append("%s @0x%X near %s" % (p[:23], h, sid))
    print("Nioh3Fix 0.0.6 patterns within 32 bytes of our sites: %s" % ("; ".join(near) if near else "none"))

    # 1.7.3: every Target enum entry needs a written trampoline (1.7.2 SPR hung because kLastTarget stopped at caveSPF)
    hdr = (EfSrc(ROOT) / "patches_gen.h").read_text(encoding="utf-8")
    m = re.search(r"enum class Target : uint8_t \{([^}]*)\}", hdr)
    ents = [e.strip() for e in m.group(1).split(",") if e.strip()] if m else []
    # the trampoline table and kLastTarget are generated from the same TARGETS list as the enum (rewrite M3)
    m2 = re.search(r"constexpr int kTargetCount = (\d+);", hdr)
    m3 = re.search(r"#define GEN_FOR_EACH_TARGET\(X\) (.*)", hdr)
    fns = re.findall(r"X\((\w+)\)", m3.group(1)) if m3 else []
    check(bool(ents) and bool(m2) and int(m2.group(1)) == len(ents) and fns == ents[1:], "generated target table does not match the Target enum")
    check("kLastTarget = gen::kTargetCount - 1" in (EfSrc(ROOT) / "ef_patch.cpp").read_text(encoding="utf-8"), "ef_patch kLastTarget is not derived from gen::kTargetCount")
    # #171871: a group that expGroup()/run() installs must also be resolved by groupOn(), else its sites are never
    # scanned, allFound() is false and the log only says "<group>: SKIPPED" (FgUiWait probe FGU1 on the Ally run).
    # Rewrite M3: groupOn() is generated from patches.json "groups" (GEN_FOR_EACH_GROUP), so every expGroup("X") group
    # needs a patches.json row whose resolve is not "false"; expGroup calls are read from every src unit (unit_source).
    import unit_source  # noqa: E402  (each .cpp with its src/<stem>/ parts, rewrite M4)
    dsrc = "".join(unit_source.read(p) for p in sorted((EfSrc(ROOT)).glob("*.cpp")))
    used, never = unresolved_groups(dsrc, doc["groups"])
    check("GEN_FOR_EACH_GROUP(GEN_GROUP_ON)" in (EfSrc(ROOT) / "ef_install.cpp").read_text(encoding="utf-8") and bool(used) and not never,
          "groups installed by expGroup but never resolved by groupOn: %s" % never)
    # the scan itself: each call form is seen, and a group without a row or with resolve "false" is reported
    rows = [{"group": "A1", "resolve": "true"}, {"group": "B1", "resolve": "false"}]
    for form in ('expGroup("%s", 1)', 'expOn("%s")', 'c.group("%s", cfg.x)', 'cx.group("%s", 1)', 'c.on("%s")', 'cx.on("%s")', 'h.group("%s", true)'):
        check([unresolved_groups(form % g, rows) for g in ("A1", "B1", "C1")] == [({"A1"}, []), ({"B1"}, ["B1"]), ({"C1"}, ["C1"])],
              "the scan for installed groups misses %s" % form)
    print("installed groups: %d by name in the sources, every one resolved: %s" % (len(used), "OK" if used and not never else "FAIL"))
    # 1.7.43: drawprep FrozenWrite's saved-protection array must hold one entry per site write Start can queue (1.7.42 kept
    # `DWORD oldProt[2]` beside `Write w[4]`: with 3-4 groups on, VirtualProtect overran it, the worker faulted with every
    # game thread suspended and the game hung at boot). Every array of Writes / old protections is sized kMaxWrites, and
    # Start queues at most kMaxWrites site writes.
    # Rewrite M6 F1: the saved-protection array now lives in shared codepatch::FrozenWrite<kMax> (DWORD oldProt[kMax], refuses
    # n > kMax); drawprep passes kMaxWrites as kMax, so the same invariant is: Write arrays [kMaxWrites] + FrozenWrite<kMaxWrites>.
    dps = re.sub(r"//[^\n]*", "", (ROOT / ".." / "perf" / "drawprep.cpp").read_text(encoding="utf-8"))
    cps = re.sub(r"//[^\n]*", "", (ROOT.parent / "shared" / "codepatch.h").read_text(encoding="utf-8"))
    fw_ok = bool(re.search(r"template <int kMax, class W>\s*bool FrozenWrite\(W\* w, int n\) \{\s*if \(n < 0 \|\| n > kMax\) return false;\s*DWORD oldProt\[kMax\]", cps))
    mx = re.search(r"constexpr int kMaxWrites = (\d+);", dps)
    arrs = re.findall(r"\b(?:Write\s+\w+|DWORD\s+oldProt)\[([^\]]*)\]", dps)
    calls = re.findall(r"FrozenWrite<([^>]*)>\(w, n\)", dps)
    queued = len(re.findall(r"JmpBytes\(w\[n\+\+\]", dps))
    check(fw_ok and bool(mx) and len(arrs) >= 1 and all(a.strip() == "kMaxWrites" for a in arrs) and calls == ["kMaxWrites"]
          and queued <= int(mx.group(1)),
          "drawprep: Write arrays %s / FrozenWrite<%s> must all be kMaxWrites (= %s, codepatch oldProt[kMax] %s) and Start's %d queued writes must fit"
          % (arrs, calls, mx and mx.group(1), fw_ok, queued))
    # 1.7.3: no branch may land inside the bytes a call-kind site overwrites (SPR: SPg, SPu); scanned over the +-0x400 window
    for st in doc["sites"]:
        if st.get("kind") != "call" or st.get("group") != "SPR":
            continue
        rva = int(st["rva"], 16); ln = st["len"]; lo, hi = rva + 1, rva + ln
        base = rva - 0x400
        # rva -> file offset via exec sections is not needed: patterns are resolved in the dump image by find_all
        offs = find_all(img, secs, st["pattern"].replace(" ", " "))
        hit = [o for o in offs if True]
        check(len(hit) == 1, "%s: pattern not unique for branch scan" % st["id"])
        if len(hit) != 1:
            continue
        a = hit[0][1] if isinstance(hit[0], tuple) else hit[0]
        va_of = lambda fo: fo  # offsets below are relative to the match
        # find_all returns (rva, fileoff) style results in this file; derive file offset of RVA via the match
        site_fo = a + st["offset"]
        bad = []
        for d in range(-0x400, 0x400):
            fo = site_fo + d
            if fo < 0 or fo + 6 >= len(img):
                continue
            b0 = img[fo]; tgt = None
            if b0 in (0xE8, 0xE9):
                tgt = d + 5 + struct.unpack_from("<i", img, fo + 1)[0]
            elif b0 == 0x0F and 0x80 <= img[fo + 1] <= 0x8F:
                tgt = d + 6 + struct.unpack_from("<i", img, fo + 2)[0]
            elif 0x70 <= b0 <= 0x7F or b0 == 0xEB:
                tgt = d + 2 + struct.unpack_from("<b", img, fo + 1)[0]
            if tgt is not None and 1 <= tgt < ln and d != 0:
                bad.append("%+d->%+d" % (d, tgt))
        check(not bad, "%s: branch(es) land inside the overwritten range: %s" % (st["id"], bad))
    print("SPR branch-into-range scan and trampoline coverage checked")

    # 1.7.14: GL1 / LC / LW. Site starts are RVAs and the dump is laid out raw == RVA, so the dump is scanned directly.
    def branch_targets_into(rva, ln, win=0x400):
        """near jumps/calls/jcc (rel8/rel32 forms) in [rva-win, rva+win) that land strictly inside (rva, rva+ln)"""
        bad = []
        for fo in range(rva - win, rva + win):
            b0 = img[fo]
            tgt = None
            if b0 in (0xE8, 0xE9):
                tgt = fo + 5 + struct.unpack_from("<i", img, fo + 1)[0]
            elif b0 == 0x0F and 0x80 <= img[fo + 1] <= 0x8F:
                tgt = fo + 6 + struct.unpack_from("<i", img, fo + 2)[0]
            elif 0x70 <= b0 <= 0x7F or b0 == 0xEB:
                tgt = fo + 2 + struct.unpack_from("<b", img, fo + 1)[0]
            if tgt is not None and rva < tgt < rva + ln and fo != rva:
                bad.append("%X->%X" % (fo, tgt))
        return bad
    new_sites = [st for st in doc["sites"] if st["group"] in ("GL1", "LC", "LW")]
    check(len(new_sites) == 8, "1.7.14: expected 8 GL1/LC/LW sites, found %d" % len(new_sites))
    # raw byte scan (no disassembler in stdlib): these two hits are mid-instruction byte patterns, not branches - a linear
    # capstone sweep of E266B0 / E26680 / 1FEE28 / 1FF320 / 1343D00 finds no branch into any of the 8 sites
    not_branches = {"E2666B->E26691", "1FEECE->1FEE6C"}
    for st in new_sites:
        rva, ln = int(st["rva"], 16), st["len"]
        bad = [x for x in branch_targets_into(rva, ln) if x not in not_branches]
        check(not bad, "%s: branch(es) land inside the overwritten range: %s" % (st["id"], bad))
    # 1.7.32 DQ / P1E7 (drawprep.cpp): verify DQ byte arrays via Grva() (P1E7: run_drawprep_p1e7_test.py).
    dsrc = (ROOT / ".." / "perf" / "drawprep.cpp").read_text(encoding="utf-8")
    darr = {m.group(1): bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(2)))
            for m in re.finditer(r"const uint8_t (k\w+)\[\] = \{([^}]*)\};", dsrc)}
    dval = {k: int(v, 16) for k, v in re.findall(r"\b(k\w+) = 0x([0-9A-Fa-f]+)", dsrc)}
    for arr, rv in [("kDqOrig", "kDqSite"), ("kDqHead", "kDqLoop"), ("kDqTail", "kDqExit")]:
        ok = check(arr in darr and rv in dval and grva(dval[rv]) != 0, "drawprep.cpp: %s / %s not found" % (arr, rv))
        if ok:
            a = grva(dval[rv])
            check(img[a:a + len(darr[arr])] == darr[arr], "drawprep.cpp: %s @0x%X differs from the dump" % (arr, a))
    # kDqXmm6 (prefix 4B) and kDqBody (mask call rel32 [7..10] & timer disp32 [53..56])
    ax = grva(dval["kDqXmm6Rva"])
    check(ax != 0 and img[ax:ax + 4] == darr["kDqXmm6"][:4], "drawprep.cpp: kDqXmm6 prefix differs")
    ab = grva(dval["kDqBodyRva"])
    kb = darr["kDqBody"]
    check(ab != 0 and img[ab:ab + 7] == kb[:7] and img[ab + 11:ab + 53] == kb[11:53] and img[ab + 57:ab + len(kb)] == kb[57:],
          "drawprep.cpp: kDqBody masked check differs")
    sdq, spf = by_id.get("DQ"), by_id.get("P1E7")
    check(bool(sdq) and bool(spf), "1.7.32: DQ / P1E7 sites missing in patches.json")
    if sdq and spf:
        dq_site, dq_loop, dq_exit, dq_body = grva(dval["kDqSite"]), grva(dval["kDqLoop"]), grva(dval["kDqExit"]), grva(dval["kDqBodyRva"])
        check(int(sdq["rva"], 16) == dq_site, "drawprep.cpp DQ site RVA != patches.json")
        check(dq_loop + len(darr["kDqHead"]) == int(by_id["DS"]["rva"], 16), "DQ head check must stop at DS's site")
        check(dq_body == int(by_id["DS"]["rva"], 16) + by_id["DS"]["len"] and dq_body + len(kb) == dq_site, "DQ body check must span DS..DQ")
        check(dq_exit == dq_site + 5, "DQ exit must be the instruction after the site")
        check(img[dq_site + 3] == 0x77 and dq_site + 5 + struct.unpack_from("<b", img, dq_site + 4)[0] == dq_loop,
              "DQ site's ja does not go to the loop head")
        bad = branch_targets_into(dq_site, sdq["len"])
        check(not bad, "DQ: branch(es) land inside the overwritten range: %s" % bad)
    print("1.7.32 DQ / P1E7: drawprep.cpp byte checks, site RVAs, DS coexistence, branch scan checked")
    # 1.7.42 W1B / RPA (drawprep.cpp): the pieces of code both rely on
    pieces = {r[0]: r for r in _codehash.regions(dsrc)}
    wr_ok = True
    w1b_site = grva(dval["kW1bSite"])
    wr_ok &= check(w1b_site != 0 and img[w1b_site:w1b_site + len(darr["kW1bOrig"])] == darr["kW1bOrig"],
                   "drawprep.cpp: kW1bOrig @0x%X differs from the dump" % w1b_site)
    for pre in ("kW1bHead", "kW1bTail", "kRpaCode"):
        _, rva, n, h, moves = pieces[pre]
        a = grva(rva)
        wr_ok &= check(a != 0 and _codehash.code_hash(img[a:a + n], moves) == h, "drawprep.cpp: %s FNV-1a differs from the dump" % pre)
        wr_ok &= check(any(int(d["rva"], 16) == a and d.get("len") == n for d in deps),
                       "drawprep.cpp: %s range is not a patches.json dep" % pre)
    sw1, sw1b, srpa = by_id.get("W1"), by_id.get("W1B"), by_id.get("RPA")
    wr_ok &= check(bool(sw1 and sw1b and srpa), "1.7.42: W1 / W1B / RPA sites missing in patches.json")
    if sw1 and sw1b:
        wr_ok &= check(darr.get("kW1bW1") == bytes(int(x, 16) for x in sw1["new"].split()), "drawprep.cpp kW1bW1 != patches.json W1 new")
        wr_ok &= check(int(sw1b["rva"], 16) == w1b_site, "W1B RVA != patches.json")
        wr_ok &= check(grva(dval["kW1bHeadRva"]) + pieces["kW1bHead"][2] == w1b_site and grva(dval["kW1bTailRva"]) == w1b_site + 22,
                       "W1B head / tail ranges must touch the site")
        bad = [x for x in branch_targets_into(w1b_site, 22) if x not in ("%X->%X" % (w1b_site + 20, w1b_site + 2), "%X->%X" % (w1b_site - 0x73, w1b_site + 0xB))]
        wr_ok &= check(not bad, "W1B: branch(es) land inside an overwritten range: %s" % bad)
    print("1.7.42 W1B / RPA: drawprep.cpp byte + FNV-1a checks, W1 bytes, resumes, branch scan: %s" % ("OK" if wr_ok else "FAIL"))

    byid = {s["id"]: s for s in doc["sites"]}
    hb = bytes.fromhex
    # GL1: DLC2 swapped inlining: GL1a (EE31C0) is `cmp rbx,[rdi]; je rel8` (5B), GL1b (EE3042) is `cmp rbx,[rsi]; je rel32` (9B)
    ga, gb = int(byid["GL1a"]["rva"], 16), int(byid["GL1b"]["rva"], 16)
    check(img[ga:ga + 4] == hb("483B1F74") and ga + 5 + struct.unpack_from("<b", img, ga + 4)[0] == 0xEE31D9,
          "GL1a: not `cmp rbx,[rdi]; je EE31D9`")
    check(img[gb:gb + 5] == hb("483B1E0F84") and gb + 9 + struct.unpack_from("<i", img, gb + 5)[0] == 0xEE317E,
          "GL1b: not `cmp rbx,[rsi]; je EE317E`")
    check(img[ga + 5:ga + 9] == hb("488B4B08") and img[gb + 9:gb + 13] == hb("488B7B08"),
          "GL1: resume points are not `mov rcx|rdi,[rbx+8]` (entry = {?, task*}, 16 bytes)")
    # LC: only the two immediates change (and r15,-9 -> -15; add r15,0Ah -> 10h; mov eax,0Ah -> 10h)
    oa, na = hb(byid["LCa"]["orig"].replace(" ", "")), hb(byid["LCa"]["new"].replace(" ", ""))
    ob, nb = hb(byid["LCb"]["orig"].replace(" ", "")), hb(byid["LCb"]["new"].replace(" ", ""))
    check([i for i in range(len(oa)) if oa[i] != na[i]] == [3, 11] and (oa[3], na[3], oa[11], na[11]) == (0xF7, 0xF1, 0x0A, 0x10),
          "LCa: must change exactly the and-mask imm8 (F7 -> F1) and the add imm8 (0A -> 10)")
    check([i for i in range(len(ob)) if ob[i] != nb[i]] == [1] and nb[1] == 0x10, "LCb: must change exactly mov eax,0Ah -> 10h")
    # cap arithmetic: ((-(f != 0)) & mask) + base -> f = 0: base, f != 0: must stay 1 (the boot-flag cap)
    check(((-1) & -15) + 16 == 1 and (0 & -15) + 16 == 16 and ((-1) & -9) + 10 == 1, "LC: cap arithmetic")
    # 1.7.30 LC = N (dllmain BuildRepl): LCa imm8 at +3 = (1 - N) & FF, imm8 at +11 = N; LCb imm32 low byte = N. Both imm8 are
    # sign-extended (83 /4 and 83 /0), so N must stay <= 127 and 1 - N >= -128; the boot flag must still give 1, flag 0 N.
    for n in range(11, 65):
        ra = bytearray(na); ra[3] = (1 - n) & 0xFF; ra[11] = n
        rb = bytearray(nb); rb[1] = n
        m = ra[3] - 256 if ra[3] >= 128 else ra[3]
        add = ra[11] - 256 if ra[11] >= 128 else ra[11]
        check(((-1) & m) + add == 1 and (0 & m) + add == n, "LC=%d: cap arithmetic" % n)
        check([i for i in range(len(oa)) if oa[i] != ra[i]] == [3, 11] and [i for i in range(len(ob)) if ob[i] != rb[i]] == [1]
              and struct.unpack_from("<I", bytes(rb), 1)[0] == n, "LC=%d: only the immediates may change" % n)
    na16 = bytearray(na); na16[3] = (1 - 16) & 0xFF; na16[11] = 16
    check(bytes(na16) == bytes(na), "LC: BuildRepl's formula for N = 16 must equal patches.json")
    # LW: the three Sleep sites run with ecx = 1; the signal site sits between the done-bit store and `cmp [rax+54h],0`
    for sid, pre in (("LWa", hb("8D4A01")), ("LWb", hb("418BCD")), ("LWc", hb("B901000000"))):
        a = int(byid[sid]["rva"], 16)
        check(img[a - len(pre):a] == pre, "%s: ecx = 1 setup before the Sleep call differs" % sid)
    ws = int(byid["LWs"]["rva"], 16)
    check(img[ws:ws + 8] == hb("834B2401488B4338"), "LWs: displaced instructions differ")
    check(img[ws - 8:ws] == hb("B801000000874334"), "LWs: not preceded by `mov eax,1 / xchg [rbx+34h],eax`")
    job = find_one("40 53 48 83 EC 20 48 8B D9 48 8B 49 38 E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8B 4B 38 48 8B 53 48 48 8B 01 FF 50 10 8B 43 24", "LW: ResourceStepJob_Run")
    check(job < ws < job + 0x80,
          "LW: ResourceStepJob_Run prologue (push rbx / sub rsp,20h => rsp 16-aligned at the site) differs")
    print("1.7.14 GL1/LC/LW: %d sites, branch scan, loop exits, cap arithmetic, Sleep ecx = 1, job prologue checked" % len(new_sites))

    # 1.7.23 LO: the RWb switchable cave (../loading/loadonly.cpp kRwbCave) behaves exactly like the stock order with its word = 0
    # and exactly like the RWb rewrite with word = 1, for every value of bl (small x86 interpreter over the real bytes)
    lo_ok = lo_sim(img, by_id, iat, check)
    print("LO: RWb switchable cave == stock (word 0) and == RWb (word 1) for all 256 bl values: %s" % ("OK" if lo_ok else "FAIL"))

    # 1.7.39 MA: main-thread atomic-load idiom `xor eax,eax; lock cmpxchg [m],rZ` (rZ == 0) -> `mov eax,[m]` + NOP.
    # Mechanical check of every site: orig is lock cmpxchg r/m32 with the expected zero register in modrm.reg, new is
    # mov eax,<the same memory operand> (REX.R dropped, reg field 0, same SIB/disp) followed by a standard NOP of the
    # remaining length. That the register IS zero on every path to the site is proven by re/scripts_cpu/ma_zero.fsx
    # (Iced reaching-definition over all chained pieces of 4AA34 / 4B104 / 419A8 / 1E80B0); the deps pin those bodies.
    nops = {1: b"\x90", 2: b"\x66\x90", 3: b"\x0F\x1F\x00", 4: b"\x0F\x1F\x40\x00"}
    zero_reg = {"MA1": 10, "MA2": 5, "MA3": 11}  # r10d, ebp, r11d (DLC2 MA3: edx -> r11d)
    ma = [s for s in doc["sites"] if s["group"] == "MA"]
    ma_ok = check(len(ma) == 25, "MA: expected 25 sites, found %d" % len(ma))
    for s in ma:
        o = bytes(int(x, 16) for x in s["orig"].split())
        n = bytes(int(x, 16) for x in s["new"].split())
        i, rex = 1, 0
        good = o[0] == 0xF0
        if 0x40 <= o[1] <= 0x4F:
            rex, i = o[1], 2
        good &= o[i:i + 2] == b"\x0F\xB1" and not (rex & 8)  # 32-bit operand size
        modrm = o[i + 2]
        good &= (modrm >> 6) != 3  # memory operand
        reg = ((modrm >> 3) & 7) | (8 if rex & 4 else 0)
        good &= reg == zero_reg[s["id"][:3]]
        mem = o[i + 3:]  # SIB + disp, unchanged
        nrex = rex & ~4
        want = (bytes([nrex]) if nrex not in (0, 0x40) else b"") + b"\x8B" + bytes([modrm & 0xC7]) + mem
        pad = len(o) - len(want)
        good &= pad in nops and n == want + nops[pad]
        ma_ok &= check(good, "MA %s: replacement is not mov eax,<same mem> + NOP of the lock cmpxchg with the zero register" % s["id"])
    print("1.7.39 MA: %d sites = lock cmpxchg [m],<zero reg> -> mov eax,[m] + NOP (zero-source proof: re/scripts_cpu/ma_zero.fsx): %s"
          % (len(ma), "OK" if ma_ok else "FAIL"))

    # 1.7.41: the boss rematch / BossLog / RematchLog / InvLog sites moved to the add-on mod\Nioh3BossRematch (its own
    # patch-resilient site table and tests\test_sites.py); no BL / RM group is left in patches.json.
    check(not any(st["group"] in ("BL", "RM") for st in doc["sites"]), "BL / RM sites belong to Nioh3BossRematch now")
    check(not (EfSrc(ROOT) / "rematch.cpp").exists() and not (EfSrc(ROOT) / "bosslog.cpp").exists(), "boss code is in the add-on")

    # 1.7.44 AS (asyncslots.cpp / .asm): engine async-compute slots (resolved via Grva(); slot 4 ASp4 inlined in DLC2).
    asrc = re.sub(r"//[^\n]*", "", (ROOT / ".." / "perf" / "asyncslots.cpp").read_text(encoding="utf-8"))
    aasm = (ROOT / ".." / "perf" / "asyncslots.asm").read_text(encoding="utf-8")
    as_ok = True
    asites = [(grva(int(a, 16)), int(b)) for a, b in re.findall(r"\{0x([0-9A-Fa-f]+), (\d+), \"\w+\"\}", asrc)]
    jsites = sorted((int(st["rva"], 16), int(st["id"][3:])) for st in doc["sites"] if st["group"] == "AS")
    as_ok &= check(sorted(asites) == jsites and len(asites) == 6, "AS: asyncslots.cpp kSites %s != patches.json ASp* %s" % (asites, jsites))
    def as_arr(name):
        m = re.search(r"const uint8_t %s\[\] = \{([^}]*)\};" % name, asrc)
        return bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(1))) if m else None
    def as_const(name):
        m = re.search(r"\b%s = 0x([0-9A-Fa-f]+)" % name, asrc)
        return int(m.group(1), 16) if m else None
    gbytes = as_arr("kGetCtxBytes")
    gctx = grva(as_const("kGetCtx"))
    as_ok &= check(gbytes is not None and gctx == 0xED190 and img[gctx:gctx + len(gbytes)] == gbytes and len(gbytes) == 0x22,
                   "AS: kGetCtxBytes != dump ED190..ED1B1")
    as_ok &= check(grva(as_const("kGetCtxResume")) == gctx + 6 and img[gctx:gctx + 6] == hb("8B81CC010000")
                   and img[gctx + 6:gctx + 9] == hb("0FA3D0"), "AS: resume must be `bt eax,edx` right after `mov eax,[rcx+1CCh]`")
    as0 = by_id.get("AS0")
    as_ok &= check(as0 is not None and as_arr("kGateNew") == bytes(int(x, 16) for x in as0["new"].split())
                   and as_arr("kGateOrig") == bytes(int(x, 16) for x in as0["orig"].split()) and grva(as_const("kGate")) == int(as0["rva"], 16)
                   and img[grva(as_const("kGateCmp")):grva(as_const("kGateCmp")) + 7] == as_arr("kGateCmpBytes"), "AS: gate bytes != patches.json AS0 / dump")
    tbl, live = grva(as_const("kTable")), grva(as_const("kLive"))
    as_ok &= check(tbl != 0 and live != 0 and tbl != live, "AS: slot tables not found (0x%X / 0x%X)" % (tbl, live))
    as_ok &= check([struct.unpack_from("<I", img, live + 12 * i + 8)[0] for i in range(13)] == list(range(13)), "AS: live slot table ids")
    ids = [struct.unpack_from("<I", img, tbl + 12 * i + 8)[0] for i in range(13)]
    ens = [img[tbl + 12 * i] for i in range(13)]
    as_ok &= check(ids == list(range(13)) and [i for i in range(13) if ens[i]] == [3, 4, 6]
                   and abs(struct.unpack_from("<f", img, tbl + 12 * 6 + 4)[0] - 0.5) < 1e-6, "AS: static slot table ids / enables (%s %s)" % (ids, ens))
    callers = []
    for (sa, sz) in secs:
        i = img.find(b"\xE8", sa, sa + sz - 5)
        while i != -1:
            if i + 5 + struct.unpack_from("<i", img, i + 1)[0] == gctx:
                callers.append(i)
            i = img.find(b"\xE8", i + 1, sa + sz - 5)
    as_ok &= check(len(callers) == 30, "AS: expected 30 direct callers of AsyncSlotGetCtx 0x%X, found %d" % (gctx, len(callers)))
    for rva, slot in asites:
        if slot == 4:  # the game has GetCtx(ctx, 4) inlined here: test of bit 4 in +1CCh, `je`, slot index 4 of the table at +17Ch
            t = b"\xF6\x83" + struct.pack("<IB", 0x1CC, 1 << slot)
            as_ok &= check(img[rva:rva + 9] == t + b"\x0F\x84", "AS: slot 4 is not the inlined test at %X" % rva)
            as_ok &= check(img[rva + 13:rva + 20] == b"\x48\x63\x83" + struct.pack("<I", 0x17C + 4 * slot), "AS: slot 4 reads another table entry")
            # the byte scan also reads the distance of the `jne rel32` right before the site as code; that is no branch
            as_ok &= check(img[rva - 6:rva - 4] == b"\x0F\x85", "AS: no jne before slot 4's test")
            into = [x for x in branch_targets_into(rva, 7) if not rva - 4 <= int(x.split("->")[0], 16) < rva]
            as_ok &= check(not into, "AS: branch into producer site %X: %s" % (rva, into))
            as_ok &= check(re.search(r"kAs4Test\[7\] = \{%s\}" % ", ".join("0x%02X" % x for x in t), asrc) is not None
                           and "test    al, 10h\n    jmp     qword ptr [as2_resume]" in aasm.replace("\r", ""), "AS: caveAs2 is not that test")
            continue
        pre = img[rva - 0x40:rva]
        want = b"\x33\xD2" if slot == 0 else b"\xBA" + struct.pack("<I", slot)
        as_ok &= check(want in pre, "AS: no edx = %d setup before %X" % (slot, rva))
        as_ok &= check(not branch_targets_into(rva, 5), "AS: branch into producer site %X" % rva)
    # a join gate ends in `jne rel32`: the distance is build data, so asyncslots.cpp checks where it lands (asyncslots_gates_test.cpp)
    gates = [(grva(int(a, 16)), int(n), join == "true", bytes(int(x, 16) for x in re.findall(r"0x([0-9A-Fa-f]{2})", body)))
             for a, join, n, body in re.findall(r"\{0x([0-9A-Fa-f]+), (true|false), (\d+), \{([^}]*)\}\}", asrc)]
    depb = {int(dd["rva"], 16): bytes(int(x, 16) for x in dd["bytes"].split()) for dd in doc["deps"] if dd["group"] == "AS" and "bytes" in dd}
    as_ok &= check([j for _, _, j, _ in gates] == [True, False, True, True, False]
                   and all(len(g) == n and img[a:a + n] == g and depb.get(a, b"")[:n] == g and len(depb[a]) == n + 4 * j for a, n, j, g in gates),
                   "AS: kSlot0Gates != dump / patches.json deps AS")
    as_ok &= check(depb.get(gctx) == gbytes, "AS: GetCtx dep != kGetCtxBytes")
    for nm in ("caveAs0", "caveAs1", "caveAs2", "caveAs3", "caveAs4", "caveAs5"):
        as_ok &= check(("%s PROC" % nm) in aasm, "AS: %s missing in asyncslots.asm" % nm)
    as_ok &= check("mov     eax, dword ptr [rcx+1CCh]" in aasm and aasm.count("jmp     qword ptr [as_resume]") == 2,
                   "AS: caveAs must run GetCtx's first instruction and resume through as_resume")
    as_ok &= check("constexpr int kMaxWrites = kNumSites;" in asrc and "codepatch::FrozenWrite<kMaxWrites>(w, n)" in asrc and "Write w[kMaxWrites];" in asrc and fw_ok,
                   "AS: FrozenWrite<kMaxWrites> / Start arrays must be [kMaxWrites] = kNumSites (oldProt[kMax] in codepatch.h)")
    print("1.7.44 AS: 5 live producer sites (+1 inlined ASp4) == patches.json, edx = slot, 30 callers of ED190, GetCtx bytes / resume, "
          "gate == AS0, slot table, caves: %s" % ("OK" if as_ok else "FAIL"))

    print()
    if fails:
        print("FAILED (%d):" % len(fails))
        for f in fails:
            print("  - " + f)
        return 1
    print("ALL %d SITES OK: unique pattern, expected RVA, original bytes, shapes, derived targets, header in sync" % len(doc["sites"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
