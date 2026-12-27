r"""run_unfocused_test.py - KeepRunningUnfocused offline tests (../input/unfocused.cpp). Not a game test.

    py -I tests/run_unfocused_test.py [dump ...]        (default: every dump _gamedump.py finds)

1. Builds tests/unfocused_harness.cpp + ../input/unfocused.cpp and runs the thunk natively.
2. Thunk disassembly (capstone): exactly call [IsAppActive] / test al / jne / cmp switch / je / mov al,1 / lock inc / ret; the only
   registers written are al (+ rax inside the original) and the flags; rip targets = +20h pointer, +28h switch, +2Ch count.
3. Each dump (3.00.02, 3.00.01, 2.02), places found by pattern: IsAppActive is a leaf that writes only rax + flags (every path
   disassembled); it reads GameMain's app-active byte; the three retargeted sites call it, with the bytes unfocused.cpp expects and al
   tested right after; no caller is new; the WndProc writes that byte on WM_ACTIVATEAPP.
4. Wiring: behind ControllerFeatures, group VP never applied by the patch loop, build files, ini key.
Must end ALL PASSED.
"""
import json
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); from _gamedump import dumps, matches  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
REPO = ROOT.parent.parent
OUT = ROOT / "build" / "unftest"
OUT.mkdir(parents=True, exist_ok=True)
fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
    return c


# ---- 1. harness ----
setup = REPO / "tools" / "msvc" / "setup_x64.bat"
pre = ('call "%s" >nul && ' % setup) if setup.exists() else ""
cmd = pre + (
    'cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE "{r}\\tests\\unfocused_harness.cpp" "{r}\\..\\input\\unfocused.cpp" '
    '/Fo"{o}\\\\" /Fe"{o}\\unfocused_harness.exe" /link kernel32.lib user32.lib'
).format(o=OUT, r=ROOT)
r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
if r.returncode:
    print(r.stdout[-4000:], r.stderr[-2000:])
    sys.exit("compile failed")
warn = [ln for ln in r.stdout.splitlines() if "warning" in ln]
check(not warn, "compiler warnings: %s" % warn[:3])
r = subprocess.run([str(OUT / "unfocused_harness.exe")], capture_output=True, text=True, timeout=60)
out = r.stdout.strip()
print("\n".join(ln for ln in out.splitlines() if not ln.startswith("THUNK")))
check(r.returncode == 0 and "ALL PASSED" in out, "harness failed")

# ---- 2. thunk disassembly ----
try:
    from capstone import CS_ARCH_X86, CS_MODE_64, Cs
    from capstone.x86 import X86_OP_IMM
except ImportError:
    Cs = None
check(Cs, "Python module 'capstone' is not installed, so the disassembly checks cannot run (py -m pip install capstone, without --user: "
      "py -I does not see user packages)")


def leaf_writes(d, at):
    """registers the function at `at` can write, over every path; a call or a jump to an unknown place = not a leaf, returned as its text"""
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    md.detail = True
    todo, seen, out = [at], set(), set()
    while todo:
        a = todo.pop()
        while a not in seen:
            seen.add(a)
            i = next(md.disasm(d[a:a + 16], a), None)
            if i is None or i.mnemonic == "call":
                out.add("%X %s" % (a, "%s %s" % (i.mnemonic, i.op_str) if i else "bad code"))
                break
            if i.mnemonic == "ret":
                break
            regs = {i.reg_name(r) for r in i.regs_access()[1]}
            out |= {"flags" if r in ("rflags", "eflags") else "rax" if r in ("eax", "ax", "al", "ah") else r for r in regs} - {"rip"}
            if i.mnemonic.startswith("j"):
                if i.operands[0].type != X86_OP_IMM:
                    out.add("%X %s %s" % (a, i.mnemonic, i.op_str))
                    break
                todo.append(i.operands[0].imm)
                if i.mnemonic == "jmp":
                    break
            a += i.size
    return out


m = re.search(r"^THUNK((?: [0-9A-F]{2})+)$", out, re.M)
if check(m is not None, "no THUNK line") and Cs:
    code = bytes(int(x, 16) for x in m.group(1).split())
    md = Cs(CS_ARCH_X86, CS_MODE_64)
    ins = list(md.disasm(code[:0x1D], 0))
    got = [(i.address, i.mnemonic, i.op_str) for i in ins]
    want = [(0x00, "call", "qword ptr [rip + 0x1a]"), (0x06, "test", "al, al"), (0x08, "jne", "0x1c"),
            (0x0A, "cmp", "byte ptr [rip + 0x17], 0"), (0x11, "je", "0x1c"), (0x13, "mov", "al, 1"),
            (0x15, "lock inc", "dword ptr [rip + 0x10]"), (0x1C, "ret", "")]
    check(got == want, "thunk disassembly %s" % got)
    rip = {i.address + i.size + int(re.search(r"0x([0-9a-f]+)", i.op_str).group(1), 16) for i in ins if "rip" in i.op_str}
    check(rip == {0x20, 0x28, 0x2C}, "thunk rip targets %s" % sorted(map(hex, rip)))
    print("thunk: call [IsAppActive]; test al; jne ret; cmp [switch],0; je ret; mov al,1; lock inc [count]; ret - al/flags only")

# ---- 3. dump facts ----
vp = (REPO / "mod" / "input" / "unfocused.cpp").read_text(encoding="utf-8")
hexes = lambda s: bytes(int(x, 16) for x in re.findall(r"0x(\w+)", s))  # noqa: E731
SITES3 = {int(m[1], 16): [b for b in (hexes(m[2]), hexes(m[3])) if b]  # unfocused.cpp kSites: place -> the bytes it accepts after the call
          for m in re.finditer(r'\{(0x\w+), "[^"]*", \{([^}]*)\}, \d+, \{([^}]*)\}, \d+\}', vp)}
check(list(SITES3) == [0x436758, 0x436A20, 0x89B2FD], "unfocused.cpp kSites: %s" % [hex(k) for k in SITES3])
IS_ACTIVE, GAME_MAIN = 0x436CF8, 0x4759910
check("kIsActive = 0x%X;" % IS_ACTIVE in vp and "kRvaGameMain = 0x%X;" % GAME_MAIN in vp, "unfocused.cpp kIsActive / kRvaGameMain")
# every E8 caller of IsAppActive: the 3 pad / pause sites retargeted + the ones left alone (mouse, keyboard, cursor, rumble)
DLC2 = [0x1E7FB4, 0x1E990A, 0x31EEEF, 0x31F2A4, 0x31F348, 0x31F374, 0x31FDB9, 0x31FFFC, 0x320009, 0x320BF8, 0x320EC4, 0x628C57, 0x63B1C4, 0x9EBEA6]
CALLERS = {"2.02": [0x4357F4, 0x4359EF, 0x435D68, 0x435D94, 0x435E69, 0x4360AC, 0x4360B9, 0x436758, 0x436A20, 0x4387FB, 0x89B2FD, 0x1FE63C5],
           "3.00.01": DLC2 + [0x1B58BC7, 0x226E831], "3.00.02": DLC2 + [0x1B59E47, 0x226FD5D],
           "3.01.01": [0x1E7FB4, 0x1E990A, 0x31EF8F, 0x31F344, 0x31F3E8, 0x31F414, 0x31FE59, 0x32009C, 0x3200A9, 0x320C98, 0x320F64, 0x629AF7, 0x63C064, 0x9ED576, 0x1B5E159, 0x2273939]}
for img in dumps(sys.argv[1:]):
    v = img.version
    off = "AB 01 00 00" if v == "2.02" else "B3 01 00 00"  # GameMain's app-active byte
    ia, sites = img.grva(IS_ACTIVE), [img.grva(k) for k in SITES3]
    if v != "2.02":  # patches.json has the DLC2 patterns
        vps = [img.site("VP%d" % i) for i in range(4)]
        check(vps == [ia, *sites], "%s: patches.json VP0-VP3 are %s, unfocused.cpp uses %s" % (v, [hex(x) for x in vps], [hex(x) for x in [ia, *sites]]))
    if Cs:
        wr = leaf_writes(img, ia)
        check(wr == {"flags", "rax"}, "%s: IsAppActive %X writes %s" % (v, ia, sorted(wr)))
    check(matches(img[ia:ia + 20], "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 07 8A 80 " + off + " C3 C3"), v + ": IsAppActive bytes")
    check(ia + 7 + img.i32(ia + 3) == img.grva(GAME_MAIN), v + ": IsAppActive does not read GameMain")
    for site, after in zip(sites, SITES3.values()):
        check(img[site] == 0xE8 and img.callee(site) == ia, "%s: site %X does not call IsAppActive" % (v, site))
        check(any(img[site + 5:site + 5 + len(b)] == b for b in after), "%s: site %X: not the bytes unfocused.cpp expects after the call" % (v, site))
        check(b"\x84\xC0" in (img[site + 5:site + 7], img[site + 8:site + 10]), "%s: site %X: al is not tested right after" % (v, site))
    callers = img.callers(ia)
    check(callers == CALLERS[v], "%s: IsAppActive callers %s" % (v, [hex(c) for c in callers]))
    check(set(sites) <= set(callers), v + ": a retargeted site is not a caller")
    # WndProc: cmp ebx,1Ch (WM_ACTIVATEAPP); jne; ... test wParam; setne cl; mov [GameMain+off],cl
    store = img.find("83 FB 1C 75 ?? 8D 53 CF 49 8B CF FF 15 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 85 ?? 0F 95 C1 88 88 " + off)
    check(len(store) == 1, "%s: WM_ACTIVATEAPP storing the app-active byte: %s, want one place" % (v, [hex(x) for x in store]))
    print("%s: IsAppActive %X writes rax+flags only; %d callers (3 retargeted: %s); WM_ACTIVATEAPP at %s -> GameMain+%s"
          % (v, ia, len(callers), " ".join("%X" % s for s in sites), " ".join("%X" % x for x in store), "1ABh" if v == "2.02" else "1B3h"))

# ---- 4. wiring ----
dm = (ROOT / "src" / "ef_guards.cpp").read_text(encoding="utf-8")
check("if (ControllerFeaturesOn()) unfocused::Start(ui);" in dm, "ef_guards.cpp does not start it")
pj = json.loads((ROOT / "patches.json").read_text(encoding="utf-8"))
check({g["group"]: g["resolve"] for g in pj["groups"]}.get("VP") == "false", "patches.json groups: VP group is check-only")
check({"VP0", "VP1", "VP2", "VP3"} <= {s["id"] for s in pj["sites"] if s["group"] == "VP"}, "patches.json VP0-VP3")
bb = (ROOT / "build.bat").read_text(encoding="utf-8")
check("..\\input\\unfocused.cpp" in bb and "build\\unfocused.obj" in bb.split("link /nologo")[1], "build.bat")
check("../input/unfocused.cpp" in (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"), "CMakeLists.txt")
check(re.search(r"^KeepRunningUnfocused = 0$", (ROOT / "Nioh3EngineFix.ini").read_text(encoding="utf-8"), re.M), "ini key")
print("wiring: ControllerFeatures, VP check-only, build files, ini key")

if fails:
    print("FAILED (%d):" % len(fails))
    for f in fails:
        print("  - " + f)
    sys.exit(1)
print("UNFOCUSED: ALL PASSED")
