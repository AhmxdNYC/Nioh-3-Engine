"""test_xprt_even.py - offline check of the XPRT even-thinning sites (EPK1-4) on the saved game dumps. Not a game test.

    py -I tests/test_xprt_even.py [dump ...]     (default: D:\\nioh3-re\\exe-dlc2-30002 and exe-dlc2-day1)

For every dump and every EPK site: the patches.json pattern matches exactly once; the 10 patched bytes equal "orig";
the instruction before the site loads the pool's remaining-group counter the cave reads (mov edi / esi, eax); the jb
target the cave returns to (return address + delta) is `add rbx, 0F0h` (next group); the fall-through after the 10 bytes
is `test byte ptr [rbx-4Ch], 20h` (the engine's own per-group checks). Also the kept-share math the caves use, and the
ParticleAmount PAM1 / PAM2 pair (unique, 19h apart, nothing between them uses rax). ALL PASSED.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
DUMPS = [pathlib.Path(p) for p in sys.argv[1:]] or [pathlib.Path(r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe"), pathlib.Path(r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
                                                     pathlib.Path(r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")]
# site -> (remaining-counter load bytes before the site, cave return delta = 5 + jb disp8) - must match extraperf.asm
CAVE = {"EPK1": ("8B F8", 0x33), "EPK2": ("8B F8", 0x32), "EPK3": ("8B F0", 0x33), "EPK4": ("8B F0", 0x33)}
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


def rx(pat):
    return re.compile(b"".join(b"." if t == "??" else re.escape(bytes([int(t, 16)])) for t in pat.split()), re.S)


sites = [s for s in json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))["sites"] if s.get("group") == "EPK"]
check(len(sites) == 4, "patches.json: %d EPK sites, want 4" % len(sites))
dumps = [d for d in DUMPS if d.exists()]
if not dumps:
    print("SKIP: no game dumps on this PC")
for d in dumps:
    img = d.read_bytes()
    text = img[0x1000:0x3BF0000]
    for s in sites:
        hits = [m.start() + 0x1000 for m in rx(s["pattern"]).finditer(text)]
        if not check(len(hits) == 1, "%s %s: pattern matches %d times" % (d.parent.name, s["id"], len(hits))):
            continue
        at = hits[0] + s["offset"]
        orig = bytes(int(t, 16) for t in s["orig"].split())
        check(img[at:at + s["len"]] == orig, "%s %s: bytes at %X differ from orig" % (d.parent.name, s["id"], at))
        load, delta = CAVE[s["id"]]
        check(img[at - 2:at] == bytes.fromhex(load), "%s %s: no remaining-counter load before the site" % (d.parent.name, s["id"]))
        jb_target = at + 10 + img[at + 9]
        check(img[at + 8] == 0x72 and jb_target == at + 5 + delta, "%s %s: jb target %X is not return + %Xh" % (d.parent.name, s["id"], jb_target, delta))
        check(img[jb_target:jb_target + 7] == bytes.fromhex("48 81 C3 F0 00 00 00"), "%s %s: jb target is not add rbx,0F0h" % (d.parent.name, s["id"]))
        check(img[at + 10:at + 14] == bytes.fromhex("F6 43 B4 20"), "%s %s: fall-through is not test [rbx-4Ch],20h" % (d.parent.name, s["id"]))
        print("%s %s at %X ok" % (d.parent.name, s["id"], at))

# ParticleAmount PAM1 (count scale + floor) and PAM2 (remainder store): both unique, PAM2 = PAM1 + 19h, and the 17 bytes
# between them (cvttss2si r14d, xmm6 / movd xmm0, r14d / cvtdq2ps / subss xmm6, xmm0) never touch rax, which carries the
# debt from caveParticleSpawn to caveParticleStore.
pam = {s["id"]: s for s in json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))["sites"] if s.get("group") == "PAM"}
check(set(pam) == {"PAM1", "PAM2"}, "patches.json PAM sites: %s" % sorted(pam))
BETWEEN = bytes.fromhex("F3 44 0F 2C F6 66 41 0F 6E C6 0F 5B C0 F3 0F 5C F0")
for d in dumps:
    img = d.read_bytes()
    text = img[0x1000:0x3BF0000]
    at = {}
    for k, s in sorted(pam.items()):
        hits = [m.start() + 0x1000 for m in rx(s["pattern"]).finditer(text)]
        if check(len(hits) == 1, "%s %s: pattern matches %d times" % (d.parent.name, k, len(hits))):
            at[k] = hits[0] + s["offset"]
            orig = bytes(int(t, 16) for t in s["orig"].split())
            check(img[at[k]:at[k] + s["len"]] == orig, "%s %s: bytes differ from orig" % (d.parent.name, k))
    if len(at) == 2:
        check(at["PAM2"] == at["PAM1"] + 0x19, "%s: PAM2 is not PAM1 + 19h" % d.parent.name)
        check(img[at["PAM1"] + 8:at["PAM2"]] == BETWEEN, "%s: bytes between PAM1 and PAM2 changed" % d.parent.name)
        check(img[at["PAM2"] + 5:at["PAM2"] + 9] == bytes.fromhex("45 85 F6 7F"), "%s: PAM2 not followed by test r14d / jg" % d.parent.name)
        print("%s PAM1 at %X, PAM2 at %X ok" % (d.parent.name, at["PAM1"], at["PAM2"]))


def keep(item, keep16):  # caveFxKeep hash: ((item >> 4) * 9E3779B1h mod 2^32) >> 16 <= keep16
    return ((((item >> 4) * 0x9E3779B1) & 0xFFFFFFFF) >> 16) <= keep16


for lv, keep16 in ((1, 49152), (2, 32768), (3, 16384)):
    share = sum(keep(0x7FF612340144 + 0xF0 * i, keep16) for i in range(20000)) / 20000.0
    check(abs(share - keep16 / 65536.0) < 0.02, "level %d: hash keeps %.3f" % (lv, share))

if fails:
    print("\n".join("FAIL " + f for f in fails))
    print("%d FAILED" % len(fails))
    sys.exit(1)
print("ALL PASSED")
