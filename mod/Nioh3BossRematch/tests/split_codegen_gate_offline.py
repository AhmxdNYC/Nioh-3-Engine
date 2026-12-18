"""split_codegen_gate_offline.py - the codegen gate's compare() rules on synthetic disassembly (#184974, no compiler).
A static used with two addressing modes is still one static; a move between block and file scope with identical code is a
rename; a reviewed difference passes only while both sides hash to the pinned digests; real changes still fail."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "shared"))
import split_codegen as sc  # noqa: E402


def fmap(funcs):
    text = "".join(f"{name} (x):\n" + "".join(f"  0000000000001000: 00 {ins}\n" for ins in body) for name, body in funcs.items())
    return sc.dumpbin_funcs(text)


fails = []


def check(cond, what):
    print(("PASS " if cond else "FAIL ") + what)
    if not cond:
        fails.append(what)


SO = "?so@?7??FswHitRec@?A0x12345678@bosslog@addon@@YAXXZ@4QBHB"
base = fmap({"?FswVeh@@YAXXZ": [f"mov eax,dword ptr {SO}[r12+rdi*4]", "ret"]})
split = fmap({"?FswVeh@@YAXXZ": [f"mov eax,dword ptr {SO}[r12+rdi*4]", "ret"],
              "?FswHitRec@@YAXXZ": [f"mov eax,dword ptr {SO}[r15+rbx*4]", "ret"]})
r = sc.compare({"o": base}, {"o": split})
check(not r["differ"], f"one static, two addressing modes: same count (differ {r['differ']})")

two = fmap({"?FswVeh@@YAXXZ": [f"mov eax,dword ptr {SO}[r12+rdi*4]", f"mov eax,dword ptr {SO.replace('?so@', '?so2@')}", "ret"]})
r = sc.compare({"o": base}, {"o": two})
check(any("local statics" in d for d in r["differ"]), "a static split into two still fails")

TR_B, TR_N = "??0Tr@?1??Fast@?A0x#@bosslog@addon@@YAXXZ@QEAA@XZ", "??0Tr@?A0x#@bosslog@addon@@QEAA@XZ"
r = sc.compare({"o": fmap({TR_B: ["xor eax,eax", "ret"]})}, {"o": fmap({TR_N: ["xor eax,eax", "ret"]})})
check(r["renamed"] == ["o:Tr"] and not r["gone"], f"scope move with identical code is a rename ({r['renamed']}, gone {r['gone']})")
r = sc.compare({"o": fmap({TR_B: ["xor eax,eax", "ret"]})}, {"o": fmap({TR_N: ["mov eax,1", "ret"]})})
check(r["gone"] == ["o:" + sc._plain(TR_B)], f"scope move with changed code is still gone ({r['gone']})")

fb, fn = fmap({"?Tick@@YAXXZ": ["mov r14d,eax", "ret"]}), fmap({"?Tick@@YAXXZ": ["mov esi,eax", "ret"]})
pin = {"o:Tick": (sc.digest(fb["?Tick@@YAXXZ"]), sc.digest(fn["?Tick@@YAXXZ"]))}
check(sc.compare({"o": fb}, {"o": fn})["differ"], "an unreviewed difference fails")
r = sc.compare({"o": fb}, {"o": fn}, pin)
check(r["reviewed"] == ["o:Tick"] and not r["differ"], "a difference pinned to both digests passes as reviewed")
fn2 = fmap({"?Tick@@YAXXZ": ["mov edi,eax", "ret"]})
check(sc.compare({"o": fb}, {"o": fn2}, pin)["differ"], "the pin no longer matches after a further change: fails")

print("ALL PASSED" if not fails else f"{len(fails)} FAILED")
sys.exit(1 if fails else 0)
