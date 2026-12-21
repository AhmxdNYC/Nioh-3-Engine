r"""test_anybuild_r292.py - report #292: the EngineFix features a 3.00.01 player (DRM-stripped exe, stamp 6B1FC343 = 3.00.01
day one without its .bind section) saw skipped must find their code by pattern on 3.00.01 AND 3.00.02, and no pattern the
mod resolves on another build may span bytes the mod itself has already written by then.

    py -I tests/test_anybuild_r292.py [NEW_DUMP] [OLD_DUMP]

Dumps as in test_r330_relocation.py (raw offset == RVA). Skips (exit 0) without them. Parts:
  1. groups RD PD W6 WL RS: every site and dep resolves on both builds (patcher::Resolve / DepsOk unknown path)
  2. expected callees (#292 Item::expect): every call/jmp site with "callee" - on both builds the site's live rel32 target is
     the function patcher::ExpectedCallee finds (the group's dep at that RVA, else the site's callee_pattern)
  3. W6: the replaced call [rip+x] reads the import slot named KERNEL32.dll!Sleep (the check no longer looks at the pointer
     in the slot, which the ASI loader shims until IATS undoes it)
  4. self-overlap: the bytes the mod writes BEFORE a pattern is resolved must not be literal bytes of that pattern:
       - deps are located before the first main-phase write (patcher::PrecheckDeps), so only the boot-time writes count
         for them: P12 / WC / AS0 / AS sites and PTS (entry+9, 7 bytes)
       - rvas.json entries are resolved by gamerva::Verify after the boot loop: the same boot-time writes count; PTS's own
         overlap with 1A82298 is resolved from its hooked form (src/pts_seed.h) - checked here on PTS-patched copies
     plus the WL/R1 case itself: WL's dep pattern does span R1's site (why the precheck exists).
"""
import importlib.util
import json
import pathlib
import re
import struct
import sys

HERE = pathlib.Path(__file__).resolve().parent
MOD = HERE.parent
_spec = importlib.util.spec_from_file_location("r330", HERE / "test_r330_relocation.py")
r330 = importlib.util.module_from_spec(_spec)
_argv, sys.argv = sys.argv, sys.argv[:1] + sys.argv[1:3]
_spec.loader.exec_module(r330)
sys.argv = _argv

# patches.json groups written inside the boot loop on ANOTHER build (dllmain, before Verify). AS0 is not: off the known build it
# is written after Verify (dllmain `as0Pending && !known`). asyncslots' own boot write of the same gate byte (226A497) is
# modelled below as "AS gate"; it resolves 226A490 / 226A497 through Grva itself before writing, so those two are cached first.
BOOT_GROUPS = {"P12", "WC", "AS"}
SELF_RESOLVED = {"0X1A82298": {"PTS"}, "0X226A490": {"AS gate"}, "0X226A497": {"AS gate"}}
PTS_OFF, PTS_LEN = 9, 7                   # ptstart.cpp: `mov rcx,[rcx+7720h]` at entry+9 -> E8 rel32 66 90
fails = []


def check(ok, msg):
    if not ok:
        fails.append(msg)
    print("%s %s" % ("OK  " if ok else "FAIL", msg))


def pat_list(p):
    return [None if t.startswith("?") else int(t, 16) for t in p.split()]


def literal_span(start, pat):
    return {start + i for i, b in enumerate(pat) if b is not None}


def callee_at(img, a):
    return a + 5 + struct.unpack_from("<i", img.b, a + 1)[0] if img.b[a] in (0xE8, 0xE9) else None


def expected_callee(img, s, deps):
    t = int(s["callee"], 16)
    for d in deps:
        if d["group"] == s["group"] and int(d["rva"], 16) == t and "pattern" in d:
            a, _ = r330.locate_dep(img, d, deps)
            if a is not None:
                return a
    if s.get("callee_pattern"):
        h = img.find(s["callee_pattern"])
        return h[0] if len(h) == 1 else None
    return None


def import_slot(img, dll, fn):
    pe = struct.unpack_from("<I", img.b, 0x3C)[0]
    imp = struct.unpack_from("<I", img.b, pe + 24 + 112 + 8)[0]
    while imp:
        ilt, _, _, name, iat = struct.unpack_from("<IIIII", img.b, imp)
        if not name:
            return None
        if img.b[name:img.b.index(b"\0", name)].decode("latin1").lower() == dll.lower():
            src, k = ilt or iat, 0
            while True:
                e = struct.unpack_from("<Q", img.b, src + 8 * k)[0]
                if not e:
                    break
                if not e >> 63 and img.b[(e & 0x7FFFFFFF) + 2:img.b.index(b"\0", (e & 0x7FFFFFFF) + 2)].decode("latin1") == fn:
                    return iat + 8 * k
                k += 1
        imp += 20
    return None


def pts_entry(img, rvas):
    e = next(x for x in rvas if x["rva"].upper() == "0X1A82298")
    a, why = r330.resolve_rva(img, e)
    return a


def main():
    if not r330.NEW.exists() or not r330.OLD.exists():
        print("SKIP: dumps not found")
        return 0
    imgs = {"3.00.02": r330.Img(r330.NEW), "3.00.01": r330.Img(r330.OLD)}
    doc = json.loads((MOD / "patches.json").read_text(encoding="utf-8"))
    rvas = json.loads((MOD / "rvas.json").read_text(encoding="utf-8"))["rvas"]
    sites, deps = doc["sites"], doc["deps"]

    # 1. the #292 groups
    for g in ("RD", "PD", "W6", "WL", "RS"):
        for name, img in imgs.items():
            bad = []
            for s in [s for s in sites if s["group"] == g]:
                a, why = r330.resolve_site(img, s)
                if a is None:
                    bad.append("site %s: %s" % (s["id"], why))
            for d in [d for d in deps if d["group"] == g]:
                a, why = r330.locate_dep(img, d, deps)
                if a is None:
                    bad.append("dep %s: %s" % (d["rva"], why))
            check(not bad, "group %-3s resolves on %s%s" % (g, name, (": " + "; ".join(bad)) if bad else ""))

    # 2. expected callees
    n = 0
    for s in [s for s in sites if s["kind"] in ("call", "jmp") and "callee" in s]:
        for name, img in imgs.items():
            a, why = r330.resolve_site(img, s)
            if a is None:
                check(False, "callee %s: site not found on %s (%s)" % (s["id"], name, why))
                continue
            live = callee_at(img, a + int(s.get("call_at", 0)))
            exp = expected_callee(img, s, deps)
            if name == "3.00.02" and exp != int(s["callee"], 16):
                check(False, "callee %s: expected callee found at %s on 3.00.02, patches.json says %s" % (s["id"], exp, s["callee"]))
            elif live is None or live != exp:
                check(False, "callee %s on %s: live %s, expected %s" % (s["id"], name, live and hex(live), exp and hex(exp)))
            else:
                n += 1
    check(n == 2 * len([s for s in sites if s["kind"] in ("call", "jmp") and "callee" in s]),
          "%d expected-callee checks pass on both builds (RS1 on 3.00.01 = +%X)" % (n, expected_callee(imgs["3.00.01"], next(s for s in sites if s["id"] == "RS1"), deps)))

    # 3. W6 reads the KERNEL32.dll!Sleep slot (by import name)
    w6 = next(s for s in sites if s["id"] == "W6")
    for name, img in imgs.items():
        a, _ = r330.resolve_site(img, w6)
        c = a + 2
        ok = img.b[c] == 0xFF and img.b[c + 1] == 0x15
        slot = c + 6 + struct.unpack_from("<i", img.b, c + 2)[0] if ok else None
        check(ok and slot == import_slot(img, "KERNEL32.dll", "Sleep"),
              "W6 call [rip+x] reads the KERNEL32.dll!Sleep import slot on %s (slot +%X)" % (name, slot or 0))

    # 4. self-overlap
    for name, img in imgs.items():
        boot = {}  # address -> who writes it during the boot loop
        for s in sites:
            if s["group"] in BOOT_GROUPS and s["kind"] not in ("check", "vptr") and s.get("pattern"):
                a, _ = r330.resolve_site(img, s)
                if a is not None:
                    for k in range(int(s["len"])):
                        boot[a + k] = "site " + s["id"]
        gate, _ = r330.resolve_rva(img, next(x for x in rvas if x["rva"].upper() == "0X226A497"))
        for k in range(2):
            boot[gate + k] = "AS gate"
        entry = pts_entry(img, rvas)
        for k in range(PTS_LEN):
            boot[entry + PTS_OFF + k] = "PTS"
        bad = []
        for d in deps:
            if "pattern" not in d or d["group"] in BOOT_GROUPS | {"AS0"}:
                continue
            h = img.find(d["pattern"])
            if len(h) == 1:
                hit = literal_span(h[0], pat_list(d["pattern"])) & set(boot)
                if hit:
                    bad.append("dep %s %s spans %s" % (d["group"], d["rva"], boot[min(hit)]))
        for e in rvas:
            if e["kind"] not in ("code", "global") or not e.get("pattern"):
                continue
            h = img.find(e["pattern"])
            if len(h) != 1:
                continue
            hit = literal_span(h[0], pat_list(e["pattern"])) & set(boot)
            if hit and not {boot[x] for x in hit} <= SELF_RESOLVED.get(e["rva"].upper(), set()):
                bad.append("rvas %s spans %s" % (e["rva"], boot[min(hit)]))
        check(not bad, "no dep / rvas.json pattern spans a boot-time write on %s%s" % (name, (": " + "; ".join(bad[:6])) if bad else ""))

        # WL vs R1: the reason PrecheckDeps exists - this overlap is real, so the precheck must stay
        wl = next(d for d in deps if d["group"] == "WL" and d["rva"].upper() == "0X385808")
        r1 = next(s for s in sites if s["id"] == "R1")
        hw = img.find(wl["pattern"])[0]
        a, _ = r330.resolve_site(img, r1)
        check(bool(literal_span(hw, pat_list(wl["pattern"])) & set(range(a, a + int(r1["len"])))),
              "WL dep 385808 pattern spans R1's site on %s (PrecheckDeps locates it before R1 writes)" % name)

        # PTS-hooked 1A82298 (src/pts_seed.h) is unique at the entry once the PTS bytes are in
        seed = re.search(r'kHookedEntryPattern = "([0-9A-F? ]+)"', (MOD / "src/pts_seed.h").read_text(encoding="utf-8")).group(1)
        b = bytearray(img.b)
        b[entry + PTS_OFF:entry + PTS_OFF + PTS_LEN] = bytes([0xE8, 0x11, 0x22, 0x33, 0x44, 0x66, 0x90])
        stock = r330.ds.count(bytes(b), img.secs, pat_list(next(x for x in rvas if x["rva"].upper() == "0X1A82298")["pattern"]))
        hooked = r330.ds.count(bytes(b), img.secs, pat_list(seed))
        check(stock == [] and hooked == [entry], "1A82298 after PTS on %s: stock pattern %d hits, hooked form at +%X" % (name, len(stock), hooked[0] if hooked else 0))

    print("%d failure(s)" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
