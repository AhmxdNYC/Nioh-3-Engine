"""OBJN cave test (TASK #203345): byte checks against the DLC2 dump + unicorn run of the built caveObjn.

    py -I tests/objn_cave_test.py [--asi bin/Nioh3EngineFix.asi] [--dump D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe]

Checks:
  1. patches.json OBJN1: site 0x131934, orig bytes and pattern match the dump, pattern is unique, kind jmp -> caveObjn.
  2. The stock je at 0x1316FD (no-wrapper branch the player takes) is NOT patched by any OBJN item.
  3. The skip target the ASI derives (je at site-0x208, "84 C0 0F 84 rel32") resolves to 0x1346A3 in the dump.
  4. caveObjn from the built ASI, emulated:
       valid entry          -> rdi = entry, rcx = [r9+58h], exits via objn_ret, r12 untouched
       null entry           -> exits via objn_skip, r12 = [rbp+C0h]
       crash #260 RDI 0000FFFFEE29F247 (non-canonical) -> objn_skip, r12 = [rbp+C0h]
       0x8000 (low page)    -> objn_skip
Exit 0 = all pass.
"""
import argparse, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
EF = os.path.dirname(HERE)
SITE, OLD_JE, SKIP = 0x131934, 0x1316FD, 0x1346A3
fails = 0


def check(ok, what):
    global fails
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        fails += 1


def hexb(s):
    return bytes(int(x, 16) for x in s.split())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asi", default=os.path.join(EF, "bin", "Nioh3EngineFix.asi"))
    ap.add_argument("--dump", default="D:/nioh3-re/exe-dlc2-day1/Nioh3.dump.exe")
    a = ap.parse_args()
    import pefile
    pj = json.load(open(os.path.join(EF, "patches.json"), encoding="utf-8"))
    items = [p for p in pj["sites"] if p.get("group") == "OBJN"]
    check(len(items) == 1, f"one OBJN item ({len(items)})")
    it = items[0]
    check(int(it["rva"], 16) == SITE and it["len"] == 9 and it["kind"] == "jmp" and it["target"] == "caveObjn",
          f"OBJN1 = jmp caveObjn at {it['rva']} len {it['len']}")
    for p in items:
        r = int(p["rva"], 16)
        check(not (r <= OLD_JE < r + p["len"]), f"{p['id']} leaves the no-wrapper je at 0x{OLD_JE:X} stock")

    if os.path.exists(a.dump):
        img = pefile.PE(a.dump, fast_load=True).get_memory_mapped_image()
        check(img[SITE:SITE + 9] == hexb(it["orig"]), "orig bytes match the dump")
        pat = hexb(it["pattern"])
        hits, i = [], -1
        while True:
            i = img.find(pat, i + 1)
            if i < 0:
                break
            hits.append(i)
        check(hits == [SITE], f"pattern unique at site ({[hex(h) for h in hits]})")
        check(img[OLD_JE:OLD_JE + 6] == hexb("0F 84 EF 01 00 00"), "dump je at 0x1316FD is the stock je +1EF")
        je = SITE - 0x208
        ok = img[je - 2:je + 2] == hexb("84 C0 0F 84")
        tgt = je + 6 + struct.unpack("<i", img[je + 2:je + 6])[0] if ok else 0
        check(ok and tgt == SKIP, f"derived skip target 0x{tgt:X} == 0x{SKIP:X}")
    else:
        print(f"SKIP dump checks: {a.dump} missing")

    if not os.path.exists(a.asi):
        check(False, f"built ASI {a.asi} exists")
        return
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_64, UC_HOOK_CODE
    from unicorn.x86_const import (UC_X86_REG_RAX, UC_X86_REG_RBX, UC_X86_REG_RCX, UC_X86_REG_RDI, UC_X86_REG_R9,
                                   UC_X86_REG_R12, UC_X86_REG_RBP, UC_X86_REG_RIP, UC_X86_REG_RSP)
    import capstone
    pe = pefile.PE(a.asi, fast_load=True)
    asi = pe.get_memory_mapped_image()
    base = 0x180000000
    # caveObjn: starts with the stock load, then mov rcx, 0FFFFh; contains the r12 reload from [rbp+0C0h]
    start = -1
    i = -1
    while True:
        i = asi.find(hexb("48 8B 7C C7 30"), i + 1)
        if i < 0:
            break
        if hexb("4C 8B A5 C0 00 00 00") in asi[i:i + 64] and hexb("49 8B 49 58") in asi[i:i + 64]:
            start = i
            break
    check(start >= 0, "caveObjn found in the built ASI")
    if start < 0:
        return
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    jmps = [ins.address for ins in md.disasm(asi[start:start + 80], base + start)
            if ins.mnemonic == "jmp" and "rip" in ins.op_str]
    check(len(jmps) == 2, f"cave has 2 indirect exits ({len(jmps)})")
    if len(jmps) != 2:
        return
    ret_at, skip_at = jmps

    def run(entry):
        mu = Uc(UC_ARCH_X86, UC_MODE_64)
        size = (len(asi) + 0xFFF) & ~0xFFF
        mu.mem_map(base, size)
        mu.mem_write(base, asi)
        tbl, frame, r9obj = 0x10000000, 0x20000000, 0x30000000
        for m in (tbl, frame, r9obj):
            mu.mem_map(m, 0x10000)
        mu.mem_write(tbl + 0x30 + 2 * 8, struct.pack("<Q", entry))     # index 2 like crash #260 (R10 = 2)
        mu.mem_write(frame + 0xC0, struct.pack("<Q", 0x1111222233334444))
        mu.mem_write(r9obj + 0x58, struct.pack("<Q", 0x5555666677778888))
        mu.reg_write(UC_X86_REG_RDI, tbl)
        mu.reg_write(UC_X86_REG_RAX, 2)
        mu.reg_write(UC_X86_REG_RBX, 0)
        mu.reg_write(UC_X86_REG_R9, r9obj)
        mu.reg_write(UC_X86_REG_RBP, frame)
        mu.reg_write(UC_X86_REG_R12, 0xAAAABBBBCCCCDDDD)
        mu.reg_write(UC_X86_REG_RSP, frame + 0x8000)
        out = {}

        def hook(uc, addr, sz, _):
            if addr in (ret_at, skip_at):
                out["exit"] = "ret" if addr == ret_at else "skip"
                uc.emu_stop()
        mu.hook_add(UC_HOOK_CODE, hook)
        mu.emu_start(base + start, base + start + 80, count=64)
        out.update(rdi=mu.reg_read(UC_X86_REG_RDI), rcx=mu.reg_read(UC_X86_REG_RCX), r12=mu.reg_read(UC_X86_REG_R12))
        return out

    o = run(0x0000019D7EA81000)
    check(o.get("exit") == "ret" and o["rdi"] == 0x0000019D7EA81000 and o["rcx"] == 0x5555666677778888
          and o["r12"] == 0xAAAABBBBCCCCDDDD, f"valid entry runs stock and returns ({o})")
    for e, name in ((0, "null"), (0x0000FFFFEE29F247, "crash #260 non-canonical"), (0x8000, "low page"),
                    (0xFFFF800000001000, "kernel")):
        o = run(e)
        check(o.get("exit") == "skip" and o["r12"] == 0x1111222233334444, f"{name} entry skips, r12 = [rbp+C0h] ({o})")


if __name__ == "__main__":
    main()
    print(f"objn_cave_test: {'ALL PASS' if fails == 0 else str(fails) + ' FAIL'}")
    sys.exit(1 if fails else 0)
