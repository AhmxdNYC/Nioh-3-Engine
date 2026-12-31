"""Verify gs_calc.h against all 56 real Guardian Spirit skills in archive_01.bin (18/F31CD301...).
Self-contained stdlib LFM reader; skips cleanly if archive_01.bin is not installed on this machine."""
import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
GAME_ARCH = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Nioh3\archive")
ARCHIVE = GAME_ARCH / "archive_01.bin"
ORDER = GAME_ARCH / "lfm_order_01.bin"
if not ARCHIVE.is_file() or not ORDER.is_file():
    print("gs_archive_test: skipped (archive_01.bin not present)")
    sys.exit(0)


def unblock(raw: bytes) -> bytes:
    out, offs, p = bytearray(), [], 0
    while p <= len(raw) - 6:
        us = struct.unpack_from("<I", raw, p)[0]
        if 0 < us <= 0x10000 and raw[p + 4 : p + 6] == b"\x78\x9c":
            offs.append(p)
        p += 16
    for i, o in enumerate(offs):
        end = offs[i + 1] if i + 1 < len(offs) else len(raw)
        try:
            out += zlib.decompressobj().decompress(raw[o + 4 : end])
        except zlib.error:
            pass
    return bytes(out)


def read_entry(prefix: str) -> bytes:
    order = ORDER.read_bytes()
    cnt = struct.unpack_from("<I", order, 8)[0]
    names = []
    for i in range(cnt):
        _, _, ptr = struct.unpack_from("<III", order, 40 + i * 12)
        names.append(order[ptr : order.index(b"\0", ptr)].decode().strip("/"))
    with open(ARCHIVE, "rb") as f:
        n = struct.unpack_from("<q", f.read(32), 8)[0]
        tab = [struct.unpack("<qqqq", f.read(32)) for _ in range(n)]
        for i, (off, _usz, sz, isc) in enumerate(tab):
            if names[i].upper().startswith(prefix.upper()):
                f.seek(off)
                raw = f.read(sz)
                return unblock(raw) if isc == 1 else raw
    raise SystemExit(f"entry {prefix} not found in archive_01.bin")


HARNESS = HERE.parent / "build" / "gs_archive_harness.c"
EXE = HERE.parent / "build" / "gs_archive_harness.exe"
HARNESS.parent.mkdir(parents=True, exist_ok=True)
HARNESS.write_text(r"""
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../gs_calc.h"
// prints for every action: word id windupEnd firstFrameItCountsAsOver canEnd exit (over = -1: never)
int main(int argc, char** argv) {
    FILE* fp = argc > 1 ? fopen(argv[1], "rb") : 0;
    uint32_t n = 0;
    if (!fp || fread(&n, 4, 1, fp) != 1 || n > GS_MAX_ACTS) return 4;
    static GsFile f; static uint8_t hb[64 * 192], rows[GS_MAX_ACTS][0x150], recs[GS_MAX_ACTS][256][0x80]; static uint16_t nts[GS_MAX_ACTS];
    for (uint32_t i = 0; i < n; ++i) {
        uint8_t row[0x150]; uint16_t nh = 0, nt = 0, ei[16], ef[16];
        if (fread(row, sizeof row, 1, fp) != 1 || fread(&nh, 2, 1, fp) != 1 || nh > 64) return 5;
        if (nh && fread(hb, 192, nh, fp) != nh) return 5;
        if (fread(&nt, 2, 1, fp) != 1 || nt > 256) return 5;
        for (int k = 0; k < 16; ++k) { ei[k] = GsU16(row, 0x40 + 6 * k); ef[k] = GsU16(row, 0x42 + 6 * k); }
        uint32_t sk; memcpy(&sk, row + 0xDC, 4);
        GsActInfo* a = &f.acts[f.n++];
        GsSummarizeAct(a, GsU16(row, 0xC), GsU16(row, 0xE0), sk, GsU16(row, 0x20), hb, nh, ei, ef, 0, 16);
        memcpy(rows[i], row, sizeof row);
        nts[i] = nt;
        for (int k = 0; k < nt; ++k) if (fread(recs[i][k], 0x80, 1, fp) != 1) return 5;
    }
    for (uint32_t i = 0; i < n; ++i)
        for (int k = 0; k < nts[i]; ++k) GsTakeFollow(&f, &f.acts[i], recs[i][k], rows[i]);
    for (int i = 0; i < f.n; ++i) {
        const GsActInfo* a = &f.acts[i];
        if (!GsIsSpiritWord(a->skill)) continue;
        int wind = -1, over = -1, end = 0, ex = 0;
        for (int fr = 0; fr < 600; ++fr) {
            if (wind < 0 && GsEvalAction(&f, a->id, (float)fr, 0, 1, 0).state != GS_ST_WINDUP) wind = fr;
            const GsEval e = GsEvalAction(&f, a->id, (float)fr, 0, 1, 1);
            if (over < 0 && e.state == GS_ST_PAST_HIT) { over = fr; end = e.canEnd; ex = e.exitAct; }
            if (GsEvalAction(&f, a->id, (float)fr, 1, 1, 1).canEnd) return 6;   // never with a hitbox open
            if (over >= 0 && e.state != GS_ST_PAST_HIT) return 7;               // never goes back
        }
        printf("%04X %d %d %d %d %d\n", a->skill, a->id, wind, over, end, ex);
    }
    return 0;
}
""", encoding="utf-8")

subprocess.check_call([
    sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-std=c11", "-O1", "-Wall",
    str(HARNESS), "-o", str(EXE),
])

d = read_entry("18/F31CD301")
assert struct.unpack_from("<I", d, 0)[0] == 16
st = [struct.unpack_from("<II", d, 4 + 8 * i) for i in range(16)]
n_acts = st[1][1] // 0x150
sizes = struct.unpack_from(f"<{n_acts}H", d, st[0][0] + 64)
p = st[0][0] + st[0][1] - sum(sizes)
acts = {}
blob = [struct.pack("<I", n_acts)]
for r in range(n_acts):
    w = struct.unpack_from(f"<{sizes[r] // 2}H", d, p)
    p += sizes[r]
    hits = w[1 : 1 + w[0]]
    follows = w[2 + w[0] : 2 + w[0] + w[1 + w[0]]]
    row = d[st[1][0] + r * 0x150 :][:0x150]
    hrows = [d[st[2][0] + h * 0xC0 :][:0xC0] for h in hits]
    recs = [d[st[3][0] + t * 0x80 :][:0x80] for t in follows]
    blob += [row, struct.pack("<H", len(hrows)), *hrows, struct.pack("<H", len(recs)), *recs]
    u = lambda o: struct.unpack_from("<H", row, o)[0]
    ev = [(u(0x40 + 6 * k), u(0x42 + 6 * k)) for k in range(16)]
    acts[u(0x0C)] = dict(word=struct.unpack_from("<I", row, 0xDC)[0], next=u(0xE0), mot=u(0x20), row=row, recs=recs,
                         hits=[struct.unpack_from("<5H", h, 8) for h in hrows], ev=ev)
bin_path = HERE.parent / "build" / "gs_archive_dump.bin"
bin_path.write_bytes(b"".join(blob))
out = subprocess.run([str(EXE), str(bin_path)], capture_output=True, text=True)
assert out.returncode == 0, (out.returncode, out.stdout[-300:], out.stderr)
res = {}
for line in out.stdout.split("\n"):
    if line.strip():
        t = line.split()
        res[int(t[1])] = tuple(int(x) for x in t[2:])


# An own look at the same data: every frame at which an action still begins something that can hit, and all ways on.
def begins(a):
    return ([h[0] for h in acts[a]["hits"] if h[0] != 0xFFFF]
            + [f for e, f in acts[a]["ev"] if (20000 <= e < 0xFFFF) or e in (10195, 10001)])


def ways(a, frame):
    A = acts[a]
    if A["next"] in acts and A["next"] not in (17000, 1009) and A["next"] > 3:
        yield A["next"], -1
    for rec in A["recs"]:
        if rec[0x19] == 0xFF:
            continue
        end = struct.unpack_from("<h", rec, 0x0E)[0]
        if -106 <= end <= -100:
            end = struct.unpack_from("<h", A["row"], (0x100, 0x24, 0x102, 0xE8, 0xEA, 0x26, 0xEE)[-100 - end])[0]
        if 0 <= end < 0x7FFF and frame > end:
            continue
        for t in struct.unpack_from("<6H", rec, 0):
            if t in acts and acts[t]["word"] == A["word"]:
                yield t, frame if acts[t]["mot"] == A["mot"] and t != a else -1


bad = 0
for a, (wind, over, can, ex) in res.items():
    if over < 0:
        continue
    if any(f > over for f in begins(a)):
        print(f"FAIL act {a}: over at f{over} but begins {begins(a)}"); bad += 1
    todo, seen = list(ways(a, over)), set()
    while todo:
        b, fr = todo.pop()
        if (b, fr) in seen:
            continue
        seen.add((b, fr))
        late = [f for f in begins(b) if f > fr]
        if late:
            print(f"FAIL act {a}: over at f{over} but can go on to {b} (from f{fr}) which begins {late}"); bad += 1
        todo += ways(b, fr)
    if can and ex not in (17000, 1009, 2):
        print(f"FAIL act {a}: exit {ex}"); bad += 1
by = {}
for a, r in res.items():
    by.setdefault(acts[a]["word"], []).append((a, r))
if len(by) != 56:
    print("FAIL words", len(by)); bad += 1
for w, l in sorted(by.items()):
    if not any(r[1] >= 0 and r[2] for _, r in l):
        print(f"FAIL {w:04X}: no action of it can ever be ended"); bad += 1
# known cases: action -> (over, can end)
for a, want in {17208: -1, 17128: -1, 17184: -1, 17239: -1, 17173: -1, 17266: -1, 17283: 88, 17190: 44, 17009: 14}.items():
    if res[a][1] != want:
        print(f"FAIL act {a}: over {res[a][1]}, want {want}"); bad += 1
if "-v" in sys.argv:
    for w, l in sorted(by.items()):
        print(f"{w:04X}", " ".join(f"{a}:w{r[0]}/o{r[1]}{'e%d' % r[3] if r[2] else ''}" for a, r in l))
print(f"gs_archive_test: {len(res)} actions of {len(by)} attacks, {sum(r[1] >= 0 for r in res.values())} with a known end, {bad} failed")
sys.exit(1 if bad else 0)
