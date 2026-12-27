r"""test_anybuild_patterns.py - #anybuild for Nioh3Training and the module DLLs that share its pattern table (common/gamerva.h +
mod/Nioh3Training/rvas.json -> common/rvas_gen.h): DarkRealm, EnemyAI, BossInsert, SoulCores, FrameMeter, StyleMeter, Weather, the Combat tool, ...

Every game address those mods use goes through Grva(v2.02 rva), which on any build other than v2.02 (so on every DLC2 build:
3.00.01, 3.00.02, later) is found by its rvas.json byte pattern. This test proves, for the live sources (every file reached by
#include from the build roots below):

  1. every Grva(0x...) / GrFn(0x...) literal in them is an rvas.json entry, and every rvas.json entry is used by them;
  2. every pattern is UNIQUE in the executable sections of 3.00.02 and 3.00.01 (and resolves inside the image);
  3. every ?? in a pattern is a displacement: a memory-operand disp8/disp32, a rel8/rel32 branch target, or (globals) the disp32
     the address is read from - checked by disassembly (capstone) on both dumps;
  4. on the v2.02 dump (when present) every row that has a pattern of its own for it ("older") is found at its address, and that pattern is nowhere
     else on the newer versions (tools/anybuild_patterns.py check_older); the rows that are still missing there are reported only.

  5. what the features read at their addresses and hand to the game's functions means the same on every version, v2.02 included (arts_proficiency,
     rainbow and meanings below).
  6. an address one mod hooks and another mod uses has a pattern that leaves out the bytes the hook writes over: a mod that starts after the
     hook (switched on while you play) still finds it.

    py -I tests/test_anybuild_patterns.py [DUMP_30002] [DUMP_30001] [DUMP_V202]

Raw offset == RVA in the dumps. Parts 2-5 skip (exit 0) without the dumps; part 3 skips without capstone. The dumps are mapped
(mmap), never read into memory. Same checks as mod/Nioh3EngineFix/tests/test_anybuild_sites.py (helpers copied: that script runs
its own checks when imported).
"""
import json
import mmap
import os
import pathlib
import re
import struct
import sys

MOD = pathlib.Path(__file__).resolve().parent.parent
SRC = MOD.parent  # mod/
sys.path.insert(0, str(SRC.parent / "tools"))
import anybuild_patterns as ab  # noqa: E402
ROOTS = [MOD / "src" / "training.c"] + [SRC / d / f for d, f in (
    ("artsproficiency", "artsproficiency.c"), ("combatcolors", "combatcolors.c"), ("bossinsert", "bossinsert.c"),
    ("dpsmeter", "dpsmeter.c"), ("enemyai", "enemyai.c"), ("combatflow", "combatflow.c"), ("framemeter", "framemeter.c"),
    ("playerlog", "playerlog.c"), ("soulcores", "crouchcancel.c"), ("soulcores", "soulcores.cpp"), ("stylemeter", "stylemeter.c"),
    ("tokoyamiwatch", "tokoyamiwatch.c"), ("weather", "weather.c"), ("jumpscare", "jumpscare.c"), ("tools/trips", "trips.c"), ("tools/combat", "combat.c"), ("tools/frames", "frames.c"))]
RVAS = {int(e["rva"], 16): e for e in json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]}
a = sys.argv[1:]
DUMPS = {
    "3.00.02": pathlib.Path(a[0] if len(a) > 0 else r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
    "3.00.01": pathlib.Path(a[1] if len(a) > 1 else r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe"),
}
NEWEST = pathlib.Path(os.environ.get("NIOH3_DUMP_30101") or r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe")
if NEWEST.exists():
    DUMPS["3.01.01"] = NEWEST
V202 = pathlib.Path(a[2] if len(a) > 2 else r"D:\nioh3-re\exe-baseline-pre-dlc2-e22c4a63\Nioh3.dump.exe")

bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)
    return ok


def live_sources():
    """every source file reached by #include "..." from the build roots (the files the builds compile)"""
    seen, todo = set(), [p.resolve() for p in ROOTS]
    while todo:
        p = todo.pop()
        if p in seen or not p.exists():
            continue
        seen.add(p)
        t = p.read_text(encoding="utf-8", errors="replace")
        t = re.sub(r"/\*.*?\*/", "", t, flags=re.S)
        for m in re.finditer(r'^\s*#\s*include\s+"([^"]+)"', t, re.M):
            todo.append((p.parent / m.group(1)).resolve())
    return sorted(seen)


def strip_comments(t):
    t = re.sub(r"/\*.*?\*/", "", t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


def used_rvas(files):
    """{v2.02 rva: [file:line]} for every Grva / GrFn / GrRd64(Grva ...) literal and HOOK_IF / HookChainIf rva argument"""
    out = {}
    rx = re.compile(r"\b(?:Grva|GrFn|HOOK_IF\s*\(\s*[^,]+,|HookChainIf\s*\(\s*[^,]+,|HookIfBytes\s*\(\s*[^,]+,)\s*\(?\s*(0x[0-9A-Fa-f]+)")
    for f in files:
        if f.name == "rvas_gen.h":
            continue
        t = strip_comments(f.read_text(encoding="utf-8", errors="replace"))
        for m in rx.finditer(t):
            out.setdefault(int(m.group(1), 16), []).append("%s:%d" % (f.relative_to(SRC).as_posix(), t.count("\n", 0, m.start()) + 1))
    return out


def shared_hooks(files):
    """[(rva, bytes written over, hooked at, used at)]: hooked in one mod's folder, used in another one or in the shared headers"""
    hooks, users = {}, {}
    hook = re.compile(r"\b(?:HOOK_IF|HookChainIf)\s*\(\s*[^,;]+,\s*(0x[0-9A-Fa-f]+)\s*,[^,;]+,[^,;]+,\s*(\d+)\s*,")
    for f in files:
        if f.name in ("rvas_gen.h", "sites_gen.h"):
            continue
        rel = f.relative_to(SRC)
        mod = "/".join(rel.parts[:2] if rel.parts[0] == "tools" else rel.parts[:1]).replace("Nioh3Training", "training")
        t = strip_comments(f.read_text(encoding="utf-8", errors="replace"))
        for m in hook.finditer(t):
            hooks.setdefault(int(m.group(1), 16), []).append((mod, int(m.group(2)), rel.as_posix()))
        for m in re.finditer(r"\b(?:Grva|GrFn)\s*\(\s*(0x[0-9A-Fa-f]+)", t):
            users.setdefault(int(m.group(1), 16), set()).add((mod, rel.as_posix()))
    out = []
    for rva, hs in sorted(hooks.items()):
        for mod, n, at in hs:
            other = sorted({u[1] for u in users.get(rva, ()) if u[0] != mod} | {h[2] for h in hs if h[0] != mod})
            if other and RVAS.get(rva, {}).get("kind") == "code":
                out.append((rva, n, at, other[0]))
    return out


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
    return struct.unpack_from("<I", img, struct.unpack_from("<I", img, 0x3C)[0] + 24 + 56)[0]


def iat_slots(img):
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    imp = struct.unpack_from("<I", img, pe + 24 + 112 + 8)[0]
    out = {}
    while imp:
        ilt, _, _, name, iat = struct.unpack_from("<IIIII", img, imp)
        if not name:
            break
        dll = img[name:img.find(b"\0", name)].decode("latin1")
        src, k = ilt or iat, 0
        while True:
            e = struct.unpack_from("<Q", img, src + 8 * k)[0]
            if not e:
                break
            fn = "#%d" % (e & 0xFFFF) if e >> 63 else img[(e & 0x7FFFFFFF) + 2:img.find(b"\0", (e & 0x7FFFFFFF) + 2)].decode("latin1")
            out[("%s!%s" % (dll, fn)).lower()] = iat + 8 * k
            k += 1
        imp += 20
    return out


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


def resolve(img, secs, iat, e):
    """(address or None, match start or None, why) - same rule as GrResolveOne in common/gamerva.h"""
    k = e["kind"]
    if k == "iat":
        r = iat.get(e["iat"].lower())
        return r, None, "import %s" % e["iat"] if r else "import %s missing" % e["iat"]
    if k == "none":
        return None, None, "no pattern (kind none)"
    h = scan(img, secs, e["pattern"])
    if len(h) != 1:
        return None, None, "pattern hits %d" % len(h)
    at = h[0] + e.get("offset", 0)
    if k == "code":
        return at, h[0], "ok"
    disp = struct.unpack_from("<i", img, at + e["disp_off"])[0]
    r = at + e["insn_len"] + disp + e.get("addend", 0)
    return (r, h[0], "ok") if 0 < r < size_of_image(img) else (None, h[0], "global outside the image")


def _fields(ins, base):
    """byte offsets (relative to base) of the instruction's displacement and relative-branch fields"""
    from capstone import CS_OP_MEM
    out = set()
    o = ins.address - base
    if ins.disp_size and any(op.type == CS_OP_MEM for op in ins.operands):
        out.update(range(o + ins.disp_offset, o + ins.disp_offset + ins.disp_size))
    if ins.imm_size and (ins.group(1) or ins.group(2) or ins.group(7)):  # jump / call / relative branch: rel8 / rel32 target
        out.update(range(o + ins.imm_offset, o + ins.imm_offset + ins.imm_size))
    return out


def wildcard_fields(img, start, toks, cs):
    """None if every ?? byte lies in a displacement field or a relative branch target of the code the pattern matches, else the
    first bad offset (decoding may start up to 15 bytes before the pattern: a global's anchor window can start mid-instruction)"""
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


def i32(img, at):
    return struct.unpack_from("<i", img, at)[0]


def call_to(img, at):  # the target of the call at `at`, None if there is none
    return at + 5 + i32(img, at + 1) if at and img[at] == 0xE8 else None


def arts_proficiency(name, img, secs):
    """ap_status_read.h, ap_glow_game.h, ap_hud_game.h, arts_gauge.h: the instructions they take their numbers from"""
    def at(r):
        a_ = ab.find_row(img, secs, RVAS[r])
        check(a_, "%s: Arts Proficiency address %X not found" % (name, r))
        return a_ or 0
    old = name == "2.02"
    # the status lookup: mov rcx,[rcx+3A0]; test; je; add rcx,list; jmp
    r = at(0x357818)
    check(img[r:r + 15] == bytes.fromhex("488B89A00300004885C9740C4881C1") and i32(img, r + 15) == (0x3300 if old else 0x3440) and img[r + 19] == 0xE9, "%s: status lookup" % name)
    # the glow: the slot table and the glow id where it is switched on, the record where the running glow is compared with it (mov edx,[r8+rec];
    # lea rax,[rcx+rec]; cmp edx,[rax]), and the fade that moves the colour +10 from +20 to +30 (lea r8 / rdx / rcx)
    r = at(0x7C3A4F)
    check(i32(img, r + 5) == (0x9F0 if old else 0xA00) and i32(img, r + 15) == 0xED39, "%s: glow id and slot table" % name)
    r = at(0x6E675C)
    check(img[r:r + 3] == b"\x41\x8B\x90" and i32(img, r + 3) == 0xA0 and img[r + 7:r + 10] == b"\x48\x8D\x81" and i32(img, r + 10) == 0xA0 and img[r + 14:r + 16] == b"\x3B\x10", "%s: glow record" % name)
    r = at(0x72194B)
    check(img[r + 5:r + 17] == bytes.fromhex("4C8D4330488D5320488D4B10"), "%s: glow fade" % name)
    # AP ends without a fight: the same question "is an enemy engaged" (EE) as in the gauge's tick
    r, q = at(0x968A5F), at(0x358EC2)
    check(img[r:r + 5] == b"\xBA\xEE\0\0\0" and call_to(img, r + 5) and call_to(img, r + 5) == call_to(img, q + 5), "%s: AP ends without a fight" % name)
    # the HUD: as AP begins the game takes widget 10 (+50) of the UI manager and starts animations 19 and 20 of group 8 in its layout
    r, mgr = at(0x72A29F), at(0x45C84A8)
    layout, ids = i32(img, r + 3), 0
    for lo, hi in secs:
        for m in re.compile(rb"\x48\x8B\x05(....)\x48\x8B\x48\x50\x48\x85\xC9\x74\x05\xE8", re.S).finditer(img, lo, hi):
            if m.start() + 7 + struct.unpack("<i", m.group(1))[0] == mgr:
                f = call_to(img, m.end() - 1)
                f = img[f:f + 0xE0]
                ids += all(x in f for x in (b"\x41\xB8\x08\0\0\0", b"\x48\x8D\x8B" + struct.pack("<i", layout), b"\xC7\x45\xC7\x19\0\0\0", b"\xC7\x45\xC7\x20\0\0\0"))
    check(layout == 0x140 and ids == 1, "%s: stance widget (layout +%X, %d places start its animations)" % (name, layout, ids))
    print("  %s: Arts Proficiency: status, glow, HUD and end read as expected" % name)


def rainbow(name, img, secs):
    """cc_rainbow.h RbRead: the same numbers from the same places as the code takes them, on every version"""
    p = {r: ab.find_row(img, secs, RVAS[r]) for r in (0x7C3A20, 0x7C3AD8, 0x7C3B36, 0xADF476, 0x6FBAD2, 0x30E464, 0x24F7AC, 0x310E8C)}
    if not check(all(p.values()), "%s: rainbow address(es) not found: %s" % (name, " ".join("%X" % r for r in p if not p[r]))):
        return
    old = name == "2.02"
    sh, se, asked, a_, z = (p[r] for r in (0x7C3A20, 0x7C3AD8, 0x7C3B36, 0xADF476, 0x6FBAD2))
    gauge = i32(img, sh + 34)
    check(i32(img, sh + 22) == i32(img, a_ + 41) == 0x3A0 and gauge == (0x3738 if old else 0x3908), "%s: shine: status and gauge (+%X)" % (name, gauge))
    check((i32(img, se + 2), i32(img, se + 12)) == (0x358, 0x354), "%s: glow id of a weapon" % name)
    check(img[asked:asked + 4] == bytes.fromhex("807B5600" if old else "40386B56"), "%s: AP asked for" % name)
    check(img[a_ + 3] == img[z + 3] == 0x70 and i32(img, a_ + 10) == 0x184E7 and i32(img, a_ + 16) == 0x11 and img[a_ + 31] == 0x44, "%s: start of the aura" % name)
    check([i32(img, a_ + k) for k in (53, 60, 67)] == [0x2470, 0xF70, 0x14F8], "%s: weapon in hand" % name)
    w = 4 if old else 0
    check(img[z + 7:z + 9] == b"\x0F\x84" if old else img[z + 7] == 0x74, "%s: end of the aura, the jump" % name)
    check(i32(img, z + w + 12) == 0xA8 and i32(img, z + w + 24) == 0x184E7 and call_to(img, z + w + 28) and img[z + w + 33:z + w + 37] == b"\xC6\x43\x44\0", "%s: end of the aura" % name)
    # the "asked" byte is the gauge object's: the shine calls that function with status + gauge, and the byte is read off its first argument (rbx)
    f = call_to(img, sh + 38)
    check(f and 0 < asked - f < 0x60 and b"\x48\x8B\xD9" in img[f:asked], "%s: AP asked for is not in the function the shine calls" % name)
    # one effect: its start and its end are asked of the same manager
    c, e = p[0x24F7AC], p[0x310E8C]
    check(call_to(img, c + 24) and call_to(img, e + 22) and c + 7 + i32(img, c + 3) == e + 14 + i32(img, e + 10), "%s: start and end of one effect" % name)
    print("  %s: rainbow: shine, aura and effects read as expected" % name)


class Code:
    """what the game's code says at an address of one version, for the checks below (needs capstone)"""

    def __init__(self, name, img, secs, cs):
        self.name, self.img, self.secs, self.cs = name, img, secs, cs
        self.old = name == "2.02"

    def at(self, r):
        a_ = ab.find_row(self.img, self.secs, RVAS[r])
        check(a_, "%s: address %X not found" % (self.name, r))
        return a_ or 0

    def ins(self, a_, size=0x400):
        """the instructions from a_ on, to the first int3"""
        out = []
        for x in self.cs.disasm(self.img[a_:a_ + size], a_) if a_ else ():
            if x.mnemonic == "int3":
                break
            out.append(x)
        return out

    def calls(self, ins):
        return [int(x.op_str, 16) for x in ins if x.mnemonic in ("call", "jmp") and x.op_str.startswith("0x")]

    def reads(self, ins):
        """the addresses the instructions name (rip-relative)"""
        return {x.address + x.size + o.mem.disp for x in ins for o in x.operands if o.type == 3 and x.reg_name(o.mem.base) == "rip"}

    def callers(self, target):
        return [m.start() for lo, hi in self.secs for m in re.compile(rb"\xE8(?=(....))", re.S).finditer(self.img, lo, hi)
                if m.start() + 5 + struct.unpack("<i", m.group(1))[0] == target]

    def want(self, what, ins, *texts):
        """every text is in one of the instructions ("mnemonic operands")"""
        have = ["%s %s" % (x.mnemonic, x.op_str) for x in ins]
        for t in texts:
            check(any(t in h for h in have), "%s: %s: no '%s'" % (self.name, what, t))

    def goes(self, what, ins, *rows):
        """the code calls these functions"""
        c = self.calls(ins)
        for r in rows:
            check(self.at(r) in c, "%s: %s: does not call %X" % (self.name, what, r))

    def names(self, what, ins, *rows):
        n = self.reads(ins)
        for r in rows:
            check(self.at(r) in n, "%s: %s: does not use %X" % (self.name, what, r))


def summon(c):
    """boss_spawn.h, boss_gauge.h, player_put.h, trips_place.h Warp: bring a boss, show its health bar, put the player into the arena"""
    # CreateDynamic(chr ecx, pos rdx, yaw xmm2 in degrees, r9d, owner and one more on the stack): the resource must be loaded (+2C8), the owner's
    # wrapper gives its live actor (+0) and that one the team (+B0, +10). Training hooks the first 13 bytes.
    f = c.ins(c.at(0x1C0C5E0))
    frame = [int(x.op_str.split("-")[1][:-1], 16) for x in f if x.mnemonic == "lea" and x.op_str.startswith("rbp, [rax - ")]
    check(len(frame) == 1, "%s: create a boss: stack frame" % c.name)
    c.goes("create a boss", f, 0x134314, 0x133440)
    c.names("create a boss", f, 0x45B9E40, 0x45B9E60)
    c.want("create a boss", f, "movaps xmm6, xmm2", "mov r14d, ecx", "[rax + 0x2c8]", "[rcx + 0x48]", "[rdi + 0xb0]", "ecx, dword ptr [rax + 0x10]",
           *["esi, dword ptr [rbp + 0x%x]" % (frame[0] + 0x28), "eax, dword ptr [rbp + 0x%x]" % (frame[0] + 0x30)] if frame else [])
    check(f and c.img[f[0].address:f[0].address + 13] == bytes.fromhex("488BC455535657415441564157"), "%s: create a boss: first bytes" % c.name)
    # ShowBossGauge(id, id, id): the boss HUD of the UI manager (TrBossHudOff), and what that HUD does with it: rows of 0x60 bytes at +3C0 / +3C8,
    # elements at +140 (row F5, detail F6), its "may I" (+50) that asks +2C (opening) and +1F
    f = c.ins(c.at(0x1D115D4))
    c.names("show the bar", f, 0x45C84A8)
    c.want("show the bar", f, "rcx, qword ptr [rax + 0x%x]" % (0xA8 if c.old else 0xB0), "mov r9d, r8d", "mov r8d, edx")
    f = c.ins(c.calls(f)[0], 0x600)
    c.goes("set the bar up", f, 0x300F44, 0x5D1D8C, 0x1CEC2E0)
    c.want("set the bar up", f, "call qword ptr [rax + 0x50]", "[rdi + 0x3c0]", "[rdi + 0x3c8]", "[rdi + 0x140]", "mov r8d, 0xf5", "mov r8d, 0xf6", ", 0x60")
    # Player::SetPos, which Warp copies: found by its "is the player attached to something" (kN3RidePat)
    m = [x for lo, hi in c.secs for x in re.compile(rb"\x83\xB8....\xFF\xF3\x0F\x11\x4C\x24\x50\xF3\x0F\x10\x0D", re.S).finditer(c.img, lo, hi)]
    if check(len(m) == 1, "%s: put the player: %d places" % (c.name, len(m))):
        f = c.ins(m[0].start())
        c.goes("put the player", f, 0x20CF24, 0x1C27010, 0xA429B4, 0x1C2A3CC, 0x3A083C)
        c.names("put the player", f, 0x45B9E40, 0x45B9E58)
        c.want("put the player", f, "movaps xmm2, xmm6", "[rbx + 0x3b0]", "[rax + 0x28]", "[rax + 0x18]", "call qword ptr [rax + 0xd0]", "xmmword ptr [rbx + 0x110]",
               "[rcx + 0x48]", "[rax + 0xd0], xmm0", "lea rcx, [rbx + 0x110]", "lea rdx, [rcx + 0x10b0]", "[rcx + 0x10c0], 1", "add rcx, 0x500")
    print("  %s: boss summon, HP bar and in-place travel read as expected" % c.name)


def travel(c):
    """trips_native.h, trips_xworld.h, trips_return.h: the world switch and the mission request, and the load they wait for"""
    size = 0x58 if c.old else 0x68
    queue, start = c.at(0x45BC420), c.at(0x45BC42C)
    check(start == queue + 0xC and c.at(0x45BC428) == queue + 8, "%s: the queue's world and start point" % c.name)
    # both requests fill one record on the stack and hand it to the same function, which looks for a free slot (+4 and +8 zero) of three
    world, mission = c.ins(c.at(0x22399B8)), c.ins(c.at(0x2239600))
    both = [x for x in c.calls(world) if x in c.calls(mission)]
    if check(len(both) == 1, "%s: %d functions put a request into the queue" % (c.name, len(both))):
        f = c.ins(both[0])
        c.want("the queue", f, "dword ptr [rcx - 4], 0", "byte ptr [rcx], 0", "add rcx, 0x%x" % size, ", 3")
        check(queue + 8 in c.reads(f), "%s: the queue: not at %X" % (c.name, queue))
    # the parameters are read as 16 + 8 bytes (3.00.x: + 4); start point, mode and mission id by value
    for what, f in (("world request", world), ("mission request", mission)):
        c.want(what, f, "movaps xmm0, xmmword ptr [r", "movsd xmm1, qword ptr [r", " + 0x10]", "mov ebx, r8d")
    c.want("world request", world, "cl", "dl", "r9d", "[rcx + 0x48]")
    c.want("mission request", mission, "ecx", "dl", "r9", ", 2")
    f = c.ins(c.at(0x1BF7D68), 0x24)
    c.want("empty parameters", f, "dword ptr [rcx], 0x101", "dword ptr [rcx + 4], 0x1000000", "[rcx + 8], 0x10100", "[rcx + 0x10], 0", "[rcx + 0x14], 0")
    # the step of the load, which the return waits for (9), is written in one place per step
    seq = c.at(0x45BA21C)
    n = [m.start() for lo, hi in c.secs for m in re.compile(rb"\x89[\x05\x0D\x15\x1D\x25\x2D\x35\x3D](?=(....))", re.S).finditer(c.img, lo, hi)
         if m.start() + 6 + struct.unpack("<i", m.group(1))[0] == seq]
    check(len(n) >= 12, "%s: the load's step is written in %d places" % (c.name, len(n)))
    # what a load still waits for (LoadGates): the game's own question asks the same functions
    f = c.ins(c.at(0x3B3A28))
    c.goes("the area is ready", f, 0x46518, 0xD3B9C)
    c.want("the area is ready", f, "+ 0x560]", "+ 0x540]", "+ 0x30]", "[rcx + 0x1f0], 0", "[rcx + 0x1ec], 0", "[rax + 0x1c0], 0")
    c.goes("a cell is asked for", c.ins(c.at(0x3A0534)), 0xDD570)
    f = [c.ins(x, 0x40) for x in c.callers(c.at(0x2BE284))]
    check(any(c.at(0x3B3A28) in c.calls(x) and c.at(0x46518) in c.calls(x) for x in f), "%s: the end of a load is asked for differently" % c.name)
    f = c.ins(c.at(0x46518), 0x20)
    c.names("online state", f, 0x4759910)
    print("  %s: world switch and mission request read as expected" % c.name)


def fight_now(c):
    """training_boss_mode.h, training_arena.h PlayerSetNoDeath, training_actors.h: start and end of a boss fight without its mission"""
    d = 0 if c.old else 0x60
    # BossBattleMode, the script function BossModeBegin copies: behind the one message about the boss
    p = [x for x in c.callers(c.at(0xE33410)) if c.at(0x1C20600) in c.calls(c.ins(x - 0xB4, 0xB4))]
    if check(len(p) == 1, "%s: boss mode: %d places" % (c.name, len(p))):
        a_ = next(a_ for a_ in range(p[0] - 0xC8, p[0]) if c.ins(a_, 8) and "[rdx + 0x%x], 1" % (0x26AA if c.old else 0x26C2) in c.ins(a_, 8)[0].op_str)
        f = c.ins(a_, 0x120)
        c.goes("boss mode", f, 0x135B78, 0x1341F8, 0x1C19E14, 0x374184, 0x1C20600, 0x85948, 0x1CA885C, 0xE33410, 0x66BBF4)
        c.names("boss mode", f, 0x45B9E40)
        c.want("boss mode", f, "[rbx + 0x28], 0x4acdf", "mov edx, 0xc12", " + 0x%x], 0" % (0x3036 + d), "[rdx + 0x%x], 0" % (0x305A + d), "eax, dword ptr [rbx + 0x20]",
               "xadd dword ptr [rcx + 8], eax", "xadd dword ptr [rbx + 0xc], eax", "call qword ptr [rax + 8]")
    # Character::SetNoDeath: the message from one byte, sent to the player's wrapper in the same way
    p = c.callers(c.at(0x2386460))
    if check(len(p) == 1, "%s: cannot die: %d places" % (c.name, len(p))):
        f = c.ins(p[0], 0x80)
        c.goes("cannot die", f, 0x2386460, 0x66BBF4)
        c.want("cannot die", f, "xadd dword ptr [rcx + 8], eax", "xadd dword ptr [rbx + 0xc], eax", "call qword ptr [rax + 8]")
    # the end of boss mode: every step takes the character manager and works on what it points at
    for r in (0x1C1AE20, 0x1C0CFB4, 0x1C0CEEC, 0x1C0D068, 0x1C0E83C, 0x9DECF8):
        c.want("end of boss mode %X" % r, c.ins(c.at(r))[:8], ", qword ptr [rcx]")
    c.goes("end of boss mode", c.ins(c.at(0x1C0CEEC)), 0x374184, 0x135B78)
    c.goes("end of boss mode", c.ins(c.at(0x1C0D068)), 0x374184, 0x135B78)
    # the boss music: the id at +B4 of the sound state
    f = c.ins(c.at(0x29057EC))
    c.goes("boss music", f, 0x5A16F8)
    c.want("boss music", f, "[rax + 0xb4], edx")
    # is he down or dead: by actor (status +3A0, death +48), and by wrapper (actor +0)
    f = c.ins(c.at(0x4892A8))
    c.want("down or dead", f[:8], "[rcx + 0x3a0]", "[rax + 0x48], 1")
    f = c.ins(c.at(0x7E11F0), 0x20)
    c.want("down or dead", f[:1], "mov rax, qword ptr [rcx]")
    c.goes("down or dead", f, 0x4892A8)
    # the kill: leaves at once while two bytes are set (+EB2, +894 on 2.02), and asks 27 "stand up again with 1 health" at the place Training hooks
    f = c.ins(c.at(0x786C84), 0x800)
    head = f if c.old else f[:60] + [x for t in c.calls(f[:60]) for x in c.ins(t, 0x40)]  # 3.00.x asks for the first byte in a function of its own
    c.want("kill", head, "[rcx + 0x48], " + ("1" if c.old else "r12d"), "[rcx + 0xeb2], 0" if c.old else "[rcx + 0xeb6]")
    c.want("kill", f, "[rax + 0x%x], " % (0x894 if c.old else 0x8A4))
    s, img = c.at(0x787004), c.img
    check(f[0].address < s < f[-1].address and img[s - 8:s + 1] == bytes.fromhex("BA27000000488BCFE8") and img[s + 5:s + 8] == b"\x84\xC0\x74"
          and img[s + 9 + img[s + 8]:][:3] == b"\x44\x8A\xC3" and img[c.at(0x787219):][:4] == b"\x84\xDB\x75\x08", "%s: kill: the question" % c.name)
    t, r = c.at(0x78714B), c.at(0x78700D)
    check(r == s + 9 and call_to(img, t) == c.at(0x2086D4), "%s: kill: stand up again" % c.name)
    if c.old:  # what the hook puts into r12b and r14d
        c.want("kill: stand up again", c.ins(r, 0x40), "mov r12b, 1")
        c.want("kill: stand up again", c.ins(c.at(0x7870E4), 8), "mov r14d, 0x308")
    print("  %s: boss mode, cannot die and the kill read as expected" % c.name)


def meanings(name, img, secs, cs):
    if cs is not None:
        c = Code(name, img, secs, cs)
        summon(c)
        travel(c)
        fight_now(c)


def main():
    files = live_sources()
    print("live sources: %d files from %d build roots" % (len(files), len(ROOTS)))
    uses = used_rvas(files)
    shared = shared_hooks(files)
    check(len(shared) >= 4, "shared hooks: only %d found, the search for them is broken" % len(shared))
    for rva, n, at, user in shared:
        for e in [RVAS[rva]] + RVAS[rva].get("older", []):
            left = [k for k, w in enumerate(e["pattern"].split()) if 0 <= k - e["offset"] < n and not w.startswith("?")]
            check(not left, "%X: %s hooks its first %d bytes and %s uses it: begin the pattern after them (\"offset\": -%d), or a mod that starts later does not find it" % (rva, at, n, user, n))
    for r, where in sorted(uses.items()):
        check(r in RVAS, "Grva(0x%X) at %s is not in rvas.json (run tools/gen_rvas.py DUMP)" % (r, where[0]))
    # a game function called through (B + Grva(x)) would be called at B + 0 (the PE header) where x is not found: GrFn(x) instead
    rx_call = re.compile(r"\(\s*B\s*\+\s*Grva\(0x[0-9A-Fa-f]+\)\s*\)\s*\)\s*\("  # ((T)(B + Grva(x)))(args)
                         r"|\(\s*B\s*\+\s*\([^()]*\?\s*Grva\([^()]*\)\s*:\s*Grva\([^()]*\)\s*\)\s*\)\s*\)\s*\("  # ((T)(B + (c ? Grva(x) : Grva(y))))(..)
                         r"|\(\w*Fn\)\s*\(\s*B\s*\+\s*Grva\(")  # (XxFn)(B + Grva(x)) kept and called later
    for f in files:
        t = strip_comments(f.read_text(encoding="utf-8", errors="replace"))
        for m in rx_call.finditer(t):
            check(False, "%s:%d: game function called through B + Grva(..) - use GrFn(..) (common/gamerva.h)" % (
                f.relative_to(SRC).as_posix(), t.count("\n", 0, m.start()) + 1))
    unused = sorted(set(RVAS) - set(uses))
    if unused:
        print("  note: %d rvas.json entries not named by a literal in the live sources (helper / table use): %s" % (
            len(unused), " ".join("%X" % r for r in unused[:20])))
    need = sorted(RVAS)
    print("rvas.json: %d entries" % len(need))
    if not all(p.exists() for p in DUMPS.values()):
        print("test_anybuild_patterns: dumps not found - pattern part skipped")
        return
    try:
        import capstone
        cs = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        cs.detail = True
    except ImportError:
        cs = None
        print("test_anybuild_patterns: capstone not installed - wildcard disassembly part skipped")
    for name, p in DUMPS.items():
        img = map_dump(p)
        try:
            secs, iat = exec_sections(img), iat_slots(img)
            found = 0
            for r in need:
                e = RVAS[r]
                at, start, why = resolve(img, secs, iat, e)
                if not check(at is not None, "%s: v2.02 RVA %X (%s) not found: %s" % (name, r, ", ".join(e.get("used_in", [])), why)):
                    continue
                found += 1
                if cs is not None and start is not None:
                    w = wildcard_fields(img, start, e["pattern"].split(), cs)
                    check(w is None, "%s: RVA %X pattern byte +%d is a wildcard outside a displacement / branch target (or the "
                                     "pattern does not start on an instruction)" % (name, r, w if w is not None else -1))
            print("  %s: %d/%d addresses found by unique pattern" % (name, found, len(need)))
            arts_proficiency(name, img, secs)
            rainbow(name, img, secs)
            meanings(name, img, secs, cs)
        finally:
            img.close()
    ab.V202, ab.DUMPS = V202, DUMPS
    ab.check_older(RVAS.values(), cs)
    check(not ab.bad, "older patterns: see above")
    if V202.exists():
        img = map_dump(V202)
        try:
            secs, iat = exec_sections(img), iat_slots(img)
            arts_proficiency("2.02", img, secs)
            rainbow("2.02", img, secs)
            meanings("2.02", img, secs, cs)
            miss = [r for r in need if resolve(img, secs, iat, RVAS[r])[0] is None and not ab.find_row(img, secs, RVAS[r])]
            print("  v2.02 (report only): %d/%d found by pattern%s" % (
                len(need) - len(miss), len(need), (", missing " + " ".join("%X" % r for r in miss[:12]) + (" ..." if len(miss) > 12 else "")) if miss else ""))
        finally:
            img.close()


main()
print("test_anybuild_patterns: %s" % ("ALL OK" if not bad else "%d FAILURE(S)" % bad))
sys.exit(1 if bad else 0)
