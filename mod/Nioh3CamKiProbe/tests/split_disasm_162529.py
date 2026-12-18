"""split_disasm_162529.py [DIR] - #162529 check: diag.obj and camera.obj compile to the base's code, instruction for
instruction, and no split helper survives as a symbol or a call. DIR = mod/Nioh3CamKiProbe/build/split162529 after
tests/split_proof_162529.py (obj_base/obj_new built with build.bat's /O2 flags). The split functions are static, so
/O2 may inline them into their callers: the WHOLE object is compared (every function, in order), not one symbol.
Masked before comparing: anon-namespace ids (A0x...), code addresses and $LN labels. Ends "SAME CODE, NO HELPER CALLS"."""
import os
import re
import subprocess
import sys
from pathlib import Path

D = sys.argv[1] if len(sys.argv) > 1 else str(Path(__file__).resolve().parents[1] / "build" / "split162529")
SETUP = os.environ.get("N3_MSVC_SETUP") or r"C:\Users\User\pmsvc\msvc\setup_x64.bat"
CHECKS = [("diag", ["LogCam", "HookView"], r"LogCam(Read|Dirs)|ViewEmit(First|Rest)"),
          ("camera", ["LogBoom"], r"Boom(ReadMgr|CamFloats)")]


def disasm(obj):
    r = subprocess.run(f'cmd /s /c "call "{SETUP}" >nul && dumpbin /nologo /disasm "{obj}""', capture_output=True, text=True,
                       errors="replace")
    if r.returncode:
        sys.exit(f"dumpbin failed: {obj}\n{r.stdout[-2000:]}{r.stderr[-2000:]}")
    return r.stdout


def parse(text):
    """[(symbol, [instructions])] in object order; address and code bytes dropped"""
    out = []
    for line in text.splitlines():
        if re.match(r"^\S.*:\s*$", line) or re.match(r"^\?\S+ \(", line):
            out.append((line.strip(), []))
        elif out and re.match(r"^\s+[0-9A-F]{16}:", line):
            ins = re.sub(r"^\s+[0-9A-F]{16}:\s+(?:[0-9A-F]{2} )+\s*", "", line).strip()
            if ins:
                out[-1][1].append(ins)
    return out


def text_section(dll):
    """raw bytes of the PE's .text section"""
    import struct
    b = Path(dll).read_bytes()
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    nsec, opt = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
    for k in range(nsec):
        o = pe + 24 + opt + 40 * k
        if b[o:o + 8].rstrip(b"\0") == b".text":
            vsize, _, rsize, roff = struct.unpack_from("<IIII", b, o + 8)
            return b[roff:roff + min(vsize, rsize)]
    raise ValueError(dll)


def dll_text_same():
    """build.bat's full cl + link of Nioh3CamKiProbe.asi from the base tree and from the split tree. The linked DLL's
    disassembly (every instruction at its address, operands resolved to symbol names, raw bytes dropped) must be
    identical: same code at the same addresses, the helpers inlined and their unreferenced COMDAT copies dropped by
    /OPT:REF. Raw .text bytes may differ only in rip-relative displacements to the same named data (LogCam's string
    literals sit at other .rdata offsets because they are now first met in the helper copies); those are counted."""
    tus = "main rt game hook screen camera diag gamerva".split()
    cl = "cl /nologo /c /O2 /MT /EHa /GS /W4 /permissive- /std:c++17 /D_CRT_SECURE_NO_WARNINGS /DNDEBUG"
    dis, texts = [], []
    for side, src in (("base", Path(D) / "base" / "mod" / "Nioh3CamKiProbe" / "src"),
                      ("new", Path(__file__).resolve().parents[1] / "src")):
        o = Path(D) / ("dll_" + side)
        o.mkdir(parents=True, exist_ok=True)
        objs = " ".join(f'"{o / (t + ".obj")}"' for t in tus)
        cmd = (f'call "{SETUP}" >nul && {cl} /Fo"{o}\\\\" ' + " ".join(f"{t}.cpp" for t in tus)
               + f' && link /nologo /DLL /OUT:"{o / "ck.asi"}" /PDB:"{o / "ck.pdb"}" /DEBUG:FULL /OPT:REF /OPT:ICF /DYNAMICBASE'
               + f" /NXCOMPAT /MACHINE:X64 {objs} kernel32.lib user32.lib")
        r = subprocess.run(f'cmd /s /c "{cmd}"', cwd=src, capture_output=True, text=True, errors="replace")
        if r.returncode:
            sys.exit(f"DLL build failed ({side})\n{r.stdout[-3000:]}{r.stderr[-2000:]}")
        texts.append(text_section(o / "ck.asi"))
        lines = disasm(o / "ck.asi").splitlines()
        dis.append([re.sub(r"^(\s+[0-9A-F]{16}:)\s+(?:[0-9A-F]{2} )+\s*", r"\1 ", l).rstrip() for l in lines
                    if re.match(r"^\s+[0-9A-F]{16}:", l) or re.match(r"^\S.*:\s*$", l)])
    raw = sum(x != y for x, y in zip(*texts)) + abs(len(texts[0]) - len(texts[1]))
    helpers = sum(bool(re.search(r"LogCam(Read|Dirs)|ViewEmit(First|Rest)|Boom(ReadMgr|CamFloats)", l)) for l in dis[1])
    same = dis[0] == dis[1] and len(texts[0]) == len(texts[1]) and not helpers
    print(f"linked Nioh3CamKiProbe.asi: .text base {len(texts[0])} split {len(texts[1])} bytes; disassembly lines "
          f"{len(dis[0])} vs {len(dis[1])}, symbol-resolved disassembly {'IDENTICAL' if dis[0] == dis[1] else 'DIFFERS'}; "
          f"helper names in the DLL code: {helpers}; raw .text bytes differing (rip displacements): {raw}")
    if dis[0] != dis[1]:
        for x, y in zip(*dis):
            if x != y:
                print("   base :", x, "\n   split:", y)
                break
    return same


def masked(ins):
    return [re.sub(r"\b[0-9A-F]{6,}h?\b", "X", re.sub(r"\$LN\d+", "$LN", re.sub(r"A0x[0-9a-f]{8}", "A0x#", i))) for i in ins]


ok = True
for tu, names, hre in CHECKS:
    b, n = (parse(disasm(os.path.join(D, side, tu + ".obj"))) for side in ("obj_base", "obj_new"))
    helper_syms = [s for s, _ in n if re.search(hre, s)]
    n = [(s, i) for s, i in n if not re.search(hre, s)]  # unreferenced inline (COMDAT) copies; the DLL step below proves /OPT:REF drops them
    nb, nn = sum(len(i) for _, i in b), sum(len(i) for _, i in n)
    helper_calls = [i for _, ins in n for i in ins if i.startswith("call") and re.search(hre, i)]
    syms_same = [masked([s])[0] for s, _ in b] == [masked([s])[0] for s, _ in n]
    same = [masked(i) for _, i in b] == [masked(i) for _, i in n]
    where = {nm: [s for s, _ in n if s.startswith("?" + nm + "@")] for nm in names}
    print(f"{tu}.obj: functions base {len(b)} split {len(n)}; instrs base {nb} split {nn}; symbols same: {syms_same}; "
          f"unreferenced helper copies {len(helper_syms)}; helper calls {len(helper_calls)}; whole-object instruction stream identical: {same}")
    for nm, s in where.items():
        print(f"   {nm}: {'own symbol' if s else 'inlined into its caller (no own symbol)'}")
    if not same:
        for (sb, ib), (sn, inn) in zip(b, n):
            if masked(ib) != masked(inn):
                print(f"   first difference in {sb} / {sn}: {len(ib)} vs {len(inn)} instrs")
                break
    ok &= not helper_calls and same and syms_same
ok &= dll_text_same()
print("SAME CODE, NO HELPER CALLS" if ok else "CODE DIFFERS OR HELPER CALLS PRESENT")
sys.exit(0 if ok else 1)
