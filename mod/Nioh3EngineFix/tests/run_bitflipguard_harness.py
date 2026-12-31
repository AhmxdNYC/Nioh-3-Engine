r"""run_bitflipguard_harness.py - BitFlipGuard offline test (src/bitflipguard.cpp). Not a game test.

    py -I tests/run_bitflipguard_harness.py [dump ...]

Builds the harness and runs its parts side by side: the rules (every walk shape, one and more wrong bits, broken trees, two possible answers,
the cap, ini 0), random walks of real std::map trees, many threads on one tree, and on every game dump the game's own iterator function and
the number of end checks the guard recognises. With capstone each of those is confirmed to be an instruction, and it is counted how many
still have the node they came from in a register. Must end ALL PASSED.
"""
import bisect
import concurrent.futures
import pathlib
import struct
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from _gamedump import dumps  # noqa: E402
from _harness import ROOT, msvc_prefix  # noqa: E402

LEAST = 8000  # end checks confirmed as instructions; every version has over 8400


def build():
    od = ROOT / "build" / "bitflipguardtest"
    od.mkdir(parents=True, exist_ok=True)
    exe, t = od / "bitflipguard_harness.exe", ROOT / "tests"
    cmd = msvc_prefix() + (
        f'ml64 /nologo /c /W3 /Fo"{od}\\walks.obj" "{t}\\bitflipguard_walks.asm" && cl /nologo /O2 /MT /EHsc /std:c++17 /W4 /permissive- /DUNICODE /D_UNICODE '
        f'"{t}\\bitflipguard_harness.cpp" "{ROOT}\\src\\bitflipguard.cpp" "{od}\\walks.obj" /Fo"{od}\\\\" /Fe"{exe}" /link kernel32.lib')
    r = subprocess.run('cmd /s /c "' + cmd + '"', capture_output=True, text=True)
    if r.returncode or "warning" in r.stdout.lower():
        print(r.stdout[-6000:], r.stderr[-2000:])
        sys.exit("FAILED: compile failed or warned")
    return exe


def sites(img, line):
    """what the guard's decoder found in this dump, checked against the real instruction borders"""
    found = {int(a, 16): int(b) for a, b in (w.split(":") for w in line.split()[1:])}
    out = [f"  the guard recognises {len(found)} byte places"]
    try:
        import capstone
    except ImportError:
        return out + ["  (no capstone: which of them are instructions was not checked)"], len(found)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    rva, size = struct.unpack_from("<II", img.data, img.pe + 24 + 112 + 24)
    fns = sorted({struct.unpack_from("<II", img.data, a) for a in range(rva, rva + size, 12)} - {(0, 0)})
    starts = [f[0] for f in fns]
    want, by_fn = set(found), {}
    for a in found:
        i = bisect.bisect_right(starts, a) - 1
        # leaf functions have no entry: from the end of the one before, over the int3 filling
        lo, hi = fns[i] if i >= 0 and fns[i][0] <= a < fns[i][1] else (fns[i][1] if i >= 0 else a, a + 8)
        by_fn.setdefault((lo, hi), []).append(a)
    seen, kept, lost = set(), 0, 0  # the ranges of leaf functions overlap
    names = "rax rcx rdx rbx rsp rbp rsi rdi r8 r9 r10 r11 r12 r13 r14 r15".split()
    for (lo, hi), at in by_fn.items():
        while img.data[lo] == 0xCC:
            lo += 1
        prev = ""
        for a, _, m, op in md.disasm_lite(img.data[lo:hi], lo):
            if a in want and m == "cmp" and a not in seen:
                seen.add(a)
                reg = names[found[a]]
                if prev.startswith("mov " + reg + ", qword ptr ["):
                    src = prev.split("[")[1].split("]")[0].split(" ")[0]
                    kept, lost = kept + (src != reg), lost + (src == reg)
            prev = m + " " + op
    real = len(seen)
    out.append(f"  {real} of them are instructions in functions that disassemble; {len(found) - real} are not or could not be checked")
    out.append(f"  right before the check the pointer is loaded: {kept} times from a register that stays, {lost} times over its own register")
    return out, real


def main():
    imgs = dumps(sys.argv[1:])
    exe = build()
    jobs = {"rules": ["rules"], "fuzz 1": ["fuzz", "1"], "fuzz 2": ["fuzz", "2"], "threads": ["threads"]}
    jobs.update({"dump " + i.version: ["dump", str(i.path)] for i in imgs})
    by = {"dump " + i.version: i for i in imgs}
    fails = []
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        runs = {n: ex.submit(subprocess.run, [str(exe)] + a, capture_output=True, text=True, errors="replace", timeout=180) for n, a in jobs.items()}
        for n, fut in runs.items():
            r = fut.result()
            lines = r.stdout.splitlines()
            line = next((x for x in lines if x.startswith("SITES")), None)
            print(f"== {n}\n" + "\n".join(x for x in lines if x is not line)[-6000:] + r.stderr[-1000:])
            if r.returncode or "ALL OK" not in r.stdout:
                fails.append(f"{n}: exit {r.returncode & 0xFFFFFFFF:X}")
            if n in by and line:
                text, real = sites(by[n], line)
                print("\n".join(text))
                if real < LEAST:
                    fails.append(f"{n}: only {real} end checks recognised")
            elif n in by:
                fails.append(f"{n}: no list of sites")
    if fails:
        print("FAILED:")
        print("\n".join("  - " + f for f in fails))
        sys.exit(1)
    print("ALL PASSED")


main()
