"""The game's object registry lookup behind the seal hit counter (forms_face.inc ObjRegGlobal / ObjRegPresent, TASK #148163), against a
fake game image: present = 1, gone = 0, another object at the same address = 0. From 1349b156b (12-18) the address was never set (the
statement sat behind a // comment), so every lookup answered -1 'unread'. Production code, no game."""
from pathlib import Path
import sys as _sys; _sys.path.insert(0, str(Path(__file__).resolve().parent)); from sc_src import forms_src
import subprocess
import sys
import tempfile

src = forms_src()
code = src[src.index("uint64_t ObjRegGlobal() {"):]
code = code[:code.index("\n}\n", code.index("int ObjRegPresent(")) + 3]
pre = r"""
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint8_t img[0x4000];
static int offs;
static uint32_t Grva(uint32_t r) { return r == 0x1182199 ? 0x100 : r == 0x118219D ? 0x104 : 0; }  // disp32, then the next instruction
static uint32_t GrvaRel(uint32_t, uint32_t) { return 1; }
static uint64_t GameAt(uint32_t r) { return r ? (uint64_t)img + r : 0; }
static bool FormHideCodeMatches(uint32_t, const uint8_t*, size_t) { return true; }
static void PSkip_Off(const char*, const char*, const char*) { ++offs; }
template <class T> static bool Rd(uint64_t a, T& v) { if (a < 0x10000) return false; memcpy(&v, (const void*)a, sizeof v); return true; }
"""
main = r"""
static uint64_t reg[4], tbl[0x1000], obj[64], other[64];
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main() {
    const uint64_t key = 0x00012345000000A1ull;
    const int32_t disp = 0x200; memcpy(img + 0x100, &disp, 4);
    const uint64_t rp = (uint64_t)reg; memcpy(img + 0x104 + 0x200, &rp, 8);
    reg[2] = (uint64_t)tbl;
    obj[0] = key;
    for (int i = 0; i < 0x1000; ++i) tbl[i] = (uint64_t)obj + 0xE0;  // every bucket: this test is about the address, not the hash
    CHECK(ObjRegGlobal() == (uint64_t)img + 0x304);
    CHECK(ObjRegPresent((uint64_t)obj, key) == 1);
    CHECK(ObjRegPresent((uint64_t)other, key) != 1);
    memset(tbl, 0, sizeof tbl);
    CHECK(ObjRegPresent((uint64_t)obj, key) == 0);
    CHECK(ObjRegPresent(0, key) == -1);
    CHECK(offs == 0);
    puts("PASS object registry: present, gone, address found");
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    p = Path(d) / "t.cpp"
    p.write_text(pre + code + main, encoding="utf-8")
    subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-std=c++17", "-O0", str(p), "-o", str(p.with_suffix(".exe"))], check=True)
    sys.exit(subprocess.run([str(p.with_suffix(".exe"))]).returncode)
