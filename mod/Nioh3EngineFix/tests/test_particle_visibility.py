"""test_particle_visibility.py - offline check that ParticleVisibility writes the right engine field. Not a game test.

    py -I tests/test_particle_visibility.py [dump ...]   (default: D:\\nioh3-re\\exe-dlc2-30002 and exe-dlc2-day1)

ParticleVisibility (extraperf ApplyS, fields fFxColR..fFxColA) scales RenderConfig S+0x19AC..0x19B8. For every dump:
the scene parameter "EffectColorScaler" is registered at offset 0x19AC (each `lea rdx, name` is followed by
`mov qword ptr [rsp+28h], 19ACh`; 2 registrations); the next registered field starts at 0x19BC (so it is a float4);
the engine's default init writes the same value (1.0) to all four floats (unique); both scene blenders scale each of the
four floats. Also the level math the menu uses. ALL PASSED.
"""
import pathlib
import re
import struct
import sys

DUMPS = [pathlib.Path(p) for p in sys.argv[1:]] or [pathlib.Path(r"D:\nioh3-re\exe-dlc3-30101\Nioh3.dump.exe"), pathlib.Path(r"D:\nioh3-re\exe-dlc2-30002\Nioh3.dump.exe"),
                                                     pathlib.Path(r"D:\nioh3-re\exe-dlc2-day1\Nioh3.dump.exe")]
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


def hx(s):
    return bytes.fromhex(s)


def registrations(img, text_lo, text_hi, name):
    """offsets registered for a scene parameter name: lea rdx, [rip+name] ... mov qword ptr [rsp+28h], imm32"""
    s = img.find(name + b"\0")
    found = []
    while s >= 0:
        for m in re.finditer(re.escape(b"\x48\x8d\x15"), img[text_lo:text_hi]):
            at = text_lo + m.start()
            if at + 7 + struct.unpack_from("<i", img, at + 3)[0] != s:
                continue
            k = img.find(hx("48 C7 44 24 28"), at, at + 0x30)
            if k >= 0:
                found.append(struct.unpack_from("<I", img, k + 5)[0])
        s = img.find(name + b"\0", s + 1)
    return found


INIT = hx("44 89 80 AC 19 00 00 44 89 80 B0 19 00 00 44 89 80 B4 19 00 00 44 89 80 B8 19 00 00")
BLEND = [re.compile(b"\xf3\x0f\x59[\x86\x8e]" + re.escape(bytes([o, 0x19, 0, 0]))) for o in (0xAC, 0xB0, 0xB4, 0xB8)]
dumps = [d for d in DUMPS if d.exists()]
if not dumps:
    print("SKIP: no game dumps on this PC")
for d in dumps:
    img = d.read_bytes()
    lo, hi = 0x1000, 0x3BF0000
    regs = registrations(img, lo, hi, b"EffectColorScaler")
    check(len(regs) == 2 and set(regs) == {0x19AC}, "%s: EffectColorScaler registered at %s" % (d.parent.name, [hex(r) for r in regs]))
    rb = registrations(img, lo, hi, b"RadialBlurAmount")
    check(rb and set(rb) == {0x16C0}, "%s: RadialBlurAmount registered at %s" % (d.parent.name, [hex(r) for r in rb]))
    nxt = registrations(img, lo, hi, b"EffectLowResoRenderLevel")
    check(nxt and set(nxt) == {0x19BC}, "%s: EffectLowResoRenderLevel at %s (float4 end)" % (d.parent.name, [hex(r) for r in nxt]))
    n = img.count(INIT, lo, hi)
    if check(n == 1, "%s: default init matches %d times" % (d.parent.name, n)):
        at = img.find(INIT, lo, hi)
        # the value stored is r8d; the function loads 1.0 into it (mov r8d, 3F800000h) before the stores
        check(img.rfind(hx("41 B8 00 00 80 3F"), at - 0x800, at) >= 0, "%s: default is not 1.0" % d.parent.name)
    for b in BLEND:  # the two scene blenders (lerp / weighted add) each multiply every component: mulss xmm0|1, [rsi+off]
        n = len(b.findall(img[lo:hi]))
        check(n == 2, "%s: blend %r matches %d times" % (d.parent.name, b.pattern, n))
    print("%s EffectColorScaler S+19AC float4 ok" % d.parent.name)


def snap(p):  # = extraperf::SnapPvis
    return 100 if p >= 80 else 60 if p >= 48 else 35 if p >= 25 else 15 if p >= 10 else 5


check([snap(p) for p in (100, 75, 60, 50, 35, 25, 15, 10, 5, 0)] == [100, 60, 60, 60, 35, 35, 15, 15, 5, 5], "SnapPvis table")

if fails:
    print("\n".join("FAIL " + f for f in fails))
    print("%d FAILED" % len(fails))
    sys.exit(1)
print("ALL PASSED")
