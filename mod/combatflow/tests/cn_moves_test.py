r"""cn_moves_test.py - Cancel against the game's own move tables, all weapons of both styles (archive_01 of the installed game).

What a switch lets through is an action without a move of its own; its keys pick the move. Read here for every weapon table:
  Dodge (1050): dodges only.   Mist (1071, Ninja): the plain Mist only.   Block (1698; Ninja 1012): guard and deflect only.
The keys are judged by cn_calc.h itself (CnKind, CnOwnKey, CnLiftTime), the moves by their motion numbers, written down here on their own.
Mist early: in which moves its Ki window is given up (attacks on the ground, no walking, dodge, guard or Mist), and that its action always
goes on to a plain Mist at once, whatever is pressed: it cannot hang between the two.
Also: no key of these actions says "or" to, or turns round, a condition CnLiftTime takes out. Skipped when the game is not on this PC.

    py -I mod/combatflow/tests/cn_moves_test.py
"""
import os
import pathlib
import struct
import subprocess
import sys
import zlib

HERE = pathlib.Path(__file__).resolve().parent
GAME = pathlib.Path(os.environ.get("NIOH3_ARCHIVE") or r"C:\Program Files (x86)\Steam\steamapps\common\Nioh3\archive")
ARCHIVE = GAME / "archive_01.bin"
if not ARCHIVE.is_file():
    print("cn_moves_test: skipped (archive_01.bin not present)")
    sys.exit(0)
DODGE, PULSE, GUARD, HOLD = 1050, 1071, 1698, 1012
ROW, HIT, KEY = 0x150, 0xC0, 0x80
NONE = 0xFFFF
bad = 0


def check(ok, msg):
    global bad
    if not ok:
        bad += 1
        print("FAIL:", msg)


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def read(f, off, size, packed, flag, want):
    f.seek(off)
    if not flag:
        return f.read(min(size, want))
    d = f.read(min(max(packed, 0x4100), want + 0x8000))
    out, p = bytearray(), 0
    while len(out) < min(size, want) and p + 4 <= len(d):
        h = u32(d, p)
        p += 4
        n = (h & 0x7FFF) if h & 0x8000 else (h & 0x7FFF or 0x4000)
        out += zlib.decompress(d[p:p + n]) if h & 0x8000 else d[p:p + n]
        p = (p + n + 15) & ~15
    return bytes(out[:min(size, want)])


def table(b, rows=None):
    """{action: (motion, [keys])} of a move table, or None. rows: gets {action: row}"""
    sec = [struct.unpack_from("<2I", b, 4 + 8 * k) for k in range(16)]
    if any(o + z > len(b) for o, z in sec) or sec[1][1] % ROW or sec[3][1] % KEY:
        return None
    n = sec[1][1] // ROW
    sizes = struct.unpack_from("<%dH" % n, b, sec[0][0] + 0x40)
    p = sec[0][0] + sec[0][1] - sum(sizes)
    out = {}
    for k in range(n):
        row = sec[1][0] + ROW * k
        q = p + 2 + 2 * u16(b, p)
        keys = struct.unpack_from("<%dH" % u16(b, q), b, q + 2)
        if rows is not None:
            rows.setdefault(u16(b, row + 0xC), b[row:row + ROW])
        out.setdefault(u16(b, row + 0xC), (u16(b, row + 0x20), [b[sec[3][0] + KEY * t:][:KEY] for t in keys]))
        p += sizes[k]
    return out


HARNESS = r"""
#include <stdio.h>
#include "../cn_calc.h"
int main(int argc, char** argv) {  // a file of keys -> one line each: the switch in Samurai, in Ninja, CnOwnKey, conditions taken out, Ki windows given up
    FILE* f = argc > 1 ? fopen(argv[1], "rb") : 0; uint8_t k[CN_KEY_SIZE];
    if (!f) return 2;
    while (fread(k, sizeof k, 1, f) == 1) { const unsigned a = k[0] | k[1] << 8; const int own = CnOwnKey(k), time = CnLiftTime(k); printf("%d %d %d %d %d\n", CnKind(a, 0), CnKind(a, 1), own, time, CnLiftWindow(k)); }
    return 0;
}
"""
build = HERE.parent / "build"
build.mkdir(exist_ok=True)
(build / "cn_moves_harness.c").write_text(HARNESS, encoding="utf-8")
exe = build / "cn_moves_harness.exe"
subprocess.check_call([sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-std=c11", "-O1", "-Wall",
                       str(build / "cn_moves_harness.c"), "-o", str(exe)])


def judge(keys):
    (build / "cn_moves_keys.bin").write_bytes(b"".join(keys))
    r = subprocess.run([str(exe), str(build / "cn_moves_keys.bin")], capture_output=True, text=True, check=True)
    return [tuple(map(int, x.split())) for x in r.stdout.splitlines()]


def is_dodge(m):
    return m % 1000 in (80, 81, 82, 83, 86, 87, 90, 91, 92, 93) and m // 1000 in (1, 2, 7, 61) or m in range(10200, 10204) or m in range(13300, 13304)


def is_mist(m):
    return m in range(2050, 2054)


def is_guard(m):
    return m // 1000 in (2, 3, 4) and m % 1000 in (60, 61, 80, 81, 82, 83, 84, 95, 96, 97, 98, 99)


# Actions of the table all weapons share; they have no row in a weapon's own.
SHARED_DODGE = {0xC45} | set(range(0x7F3, 0x7FF)) | set(range(0x5FF, 0x603))
SHARED_GUARD = {0x42D, 0x473, 0xC46}  # in the air, out of Ki, with another stance: the guard's own ways
tables = []
with open(ARCHIVE, "rb") as f:
    n = struct.unpack_from("<q", f.read(32), 8)[0]
    for i, e in enumerate([struct.unpack("<4q", f.read(32)) for _ in range(n)]):
        if e[1] < 0x90 or u32(read(f, *e, 0x90).ljust(4, b"\0"), 0) != 16:
            continue
        rows = {}
        t = table(read(f, *e, e[1]), rows)
        if t and all(a in t for a in (DODGE, PULSE, HOLD)):
            tables.append((i, t, rows))

samurai = ninja = 0
skipped = opened = early = 0
for i, t, rows in tables:
    sam = GUARD in t and len(t[GUARD][1]) > 1  # the guard action is there but empty or never used in two tables that are no weapon
    nin = not sam and any(is_mist(t[u16(k, 0)][0]) for k in t[PULSE][1] if u16(k, 0) in t)
    if not sam and not nin:  # a table of the game's own characters, no weapon of the player
        continue
    samurai += sam
    ninja += nin
    for branch, name, right, shared in ((DODGE, "Dodge", is_dodge, SHARED_DODGE), (PULSE, "Mist", is_mist, set()),
                                        (GUARD, "Block", is_guard, SHARED_GUARD), (HOLD, "Block", is_guard, SHARED_GUARD)):
        if branch not in t or (branch in (PULSE, HOLD) and not nin):
            continue
        keys = t[branch][1]
        plain = 0
        for k, (_, _, own, _, _) in zip(keys, judge(keys)):
            a = u16(k, 0)
            if k[0x19] == 0xFF or (branch != DODGE and not own):
                skipped += 1
                continue
            plain += 1
            ok = a in shared or a in t and (right(t[a][0]) or (branch == GUARD and a in (HOLD, 0x3F5)))
            check(ok, "table %d: %s leads to action %X, motion %s" % (i, name, a, t[a][0] if a in t else "-"))
        check(plain, "table %d: %s leads nowhere" % (i, name))
    # the keys in the moves themselves
    seen = {DODGE: 0, PULSE: 0, GUARD: 0, HOLD: 0}
    keys = [k for a in t for k in t[a][1] if k[0x19] != 0xFF and u16(k, 0) in seen]
    for k, (s, j, _, lifted, _) in zip(keys, judge(keys)):
        a = u16(k, 0)
        check((s, j) == {DODGE: (0, 0), PULSE: (-1, 1), GUARD: (2, 2), HOLD: (-1, 2)}[a], "table %d: action %d belongs to switches %d, %d" % (i, a, s, j))
        check(all(u16(k, 2 * n) == NONE for n in range(1, 6)), "table %d: a key of action %d can start another one" % (i, a))
        check(not k[0x38] & 0x1F, "table %d: a key of action %d has an 'or'" % (i, a))
        check(not any(k[0x2A] >> n & 1 and u16(k, 0x20 + 2 * n) in (0x43, 0x47, 0x48, 0x7D) for n in range(5)), "table %d: a 'not yet' turned round" % i)
        seen[a] += lifted > 0
    if nin:
        # Mist early. Row byte +124: how much of the move's Ki can be won back; row bit 400: a move in the air
        n = 0
        for a in t:
            keys = [k for k in t[a][1] if u16(k, 0) == PULSE and k[0x19] != 0xFF]
            w = [k for k, r in zip(keys, judge(keys)) if r[4]] if keys and rows[a][0x124] else []
            n += len(w)
            check(not w or not u32(rows[a], 0) & 0x400, "table %d: early Mist in the air, action %d" % (i, a))
            check(len(w) < 2 and all(u16(k, 0x10) == 0x17 and u32(k, 0x3C) == 0xFFFFFFFF for k in w), "table %d: early Mist by another key, action %d" % (i, a))
            check(not rows[a][0x124] or not (is_mist(t[a][0]) or is_dodge(t[a][0]) or t[a][0] // 10 in (200, 202, 203, 206)), "table %d: early Mist in motion %d" % (i, t[a][0]))
        check(n > 60 and all(rows[a][0x124] for a in t if t[a][0] in (2100, 2110, 2120)), "table %d: early Mist in %d attacks only" % (i, n))
        early += n
        # where it goes on to: for any buttons one key must fit. One that asks for nothing at all, or one each for the stick's four ways and its middle
        keys = [k for k in t[PULSE][1] if k[0x19] != 0xFF]
        own = [k for k, r in zip(keys, judge(keys)) if r[2]]
        always = [k for k in own if all(u16(k, o) == NONE for o in (0x12, 0x14, 0x20, 0x22, 0x24, 0x26, 0x28, 0x3A))]
        ways = {u16(k, 0x10) for k in always}
        check((NONE in ways or ways >= set(range(0x1F, 0x24))) and all(is_mist(t[u16(k, 0)][0]) for k in always), "table %d: Mist can be let through and go nowhere" % i)
        check(all(u32(k, 0x4C) & 1 for k in own), "table %d: a Mist that does not count as the Ki Pulse" % i)
    for a in (DODGE, GUARD) if sam else (DODGE, PULSE, HOLD):
        check(seen[a] > 20, "table %d: action %d can be let through in %d places only" % (i, a, seen[a]))
    opened += sum(seen.values())
check(samurai == 9 and ninja == 8, "%d Samurai and %d Ninja tables found" % (samurai, ninja))
print("cn_moves_test: %s (%d Samurai and %d Ninja tables, %d keys a switch can open, %d ways on to something else kept shut, Mist early in %d attacks)"
      % ("FAILED" if bad else "PASS", samurai, ninja, opened, skipped, early))
sys.exit(1 if bad else 0)
