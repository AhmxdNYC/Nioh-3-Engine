#!/usr/bin/env python3
"""Offline unit tests for tools/modder/nioh3_address_matcher.py."""
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import nioh3_address_matcher as am


def build_synthetic_pe64(text_bytes: bytes, data_bytes: bytes, timestamp: int = 0x6A000000) -> bytes:
    """Create a minimal valid PE32+ memory-layout image (.text @ 0x1000, .data @ 0x4000)."""
    text_va = 0x1000
    data_va = 0x4000
    total_size = 0x6000
    img = bytearray(total_size)

    # DOS header
    img[0:2] = b"MZ"
    pe_off = 0x80
    struct.pack_into("<I", img, 0x3C, pe_off)

    # PE signature + COFF header
    img[pe_off:pe_off + 4] = b"PE\0\0"
    struct.pack_into("<H", img, pe_off + 4, 0x8664)  # AMD64
    struct.pack_into("<H", img, pe_off + 6, 2)       # 2 sections
    struct.pack_into("<I", img, pe_off + 8, timestamp)
    struct.pack_into("<H", img, pe_off + 20, 0xF0)   # OptionalHeader64 size

    # OptionalHeader64
    opt = pe_off + 24
    struct.pack_into("<H", img, opt, 0x20B)          # PE32+
    struct.pack_into("<Q", img, opt + 24, 0x140000000)
    struct.pack_into("<I", img, opt + 56, total_size)

    # Section headers
    sec = opt + 0xF0
    # .text (exec)
    img[sec:sec + 5] = b".text"
    struct.pack_into("<IIII", img, sec + 8, 0x3000, text_va, 0x3000, text_va)
    struct.pack_into("<I", img, sec + 36, 0x60000020)
    # .data (non-exec)
    sec2 = sec + 40
    img[sec2:sec2 + 5] = b".data"
    struct.pack_into("<IIII", img, sec2 + 8, 0x2000, data_va, 0x2000, data_va)
    struct.pack_into("<I", img, sec2 + 36, 0xC0000040)

    img[text_va:text_va + len(text_bytes)] = text_bytes
    img[data_va:data_va + len(data_bytes)] = data_bytes
    return bytes(img)


class AddressMatcherTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

        # Build an old .text with:
        # 1) FuncA @ 0x1100: calls a rel32 helper and accesses global @ 0x4200
        # 2) FuncB @ 0x1300: unique prologue with a struct offset [rcx+0xB440]
        # 3) FuncDead @ 0x1500: unique code that disappears in the new build
        old_text = bytearray(0x2000)
        # FuncA @ 0x1100 (offset 0x100 in .text):
        # 48 89 5C 24 08       mov [rsp+8], rbx
        # 57                   push rdi
        # 48 83 EC 20          sub rsp, 0x20
        # 48 8B 05 <disp32>    mov rax, [rip + disp32]  -> target 0x4200 (next_rip = 0x110A + 7 = 0x1111, disp = 0x30EF)
        # E8 <rel32>           call 0x1200 (next_rip = 0x1111 + 5 = 0x1116, rel = 0xEA)
        # 48 8B 5C 24 30       mov rbx, [rsp+0x30]
        # 48 83 C4 20          add rsp, 0x20
        # 5F C3                pop rdi; ret
        func_a_old = (
            b"\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x20"
            + b"\x48\x8B\x05" + struct.pack("<i", 0x4200 - 0x1111)
            + b"\xE8" + struct.pack("<i", 0x1200 - 0x1116)
            + b"\x48\x8B\x5C\x24\x30\x48\x83\xC4\x20\x5F\xC3"
        )
        old_text[0x100:0x100 + len(func_a_old)] = func_a_old

        # FuncB @ 0x1300 (offset 0x300 in .text)
        func_b = (
            b"\x40\x53\x48\x83\xEC\x30\x8B\x81\x40\xB4\x00\x00"
            b"\x85\xC0\x74\x0A\xFF\xC0\x89\x81\x40\xB4\x00\x00"
            b"\x48\x83\xC4\x30\x5B\xC3"
        )
        old_text[0x300:0x300 + len(func_b)] = func_b

        # FuncDead @ 0x1500
        func_dead = b"\x41\x54\x41\x55\x48\x83\xEC\x48\xB8\xEF\xBE\xAD\xDE\x48\x83\xC4\x48\x41\x5D\x41\x5C\xC3"
        old_text[0x500:0x500 + len(func_dead)] = func_dead

        # New build:
        # - FuncA moved by +0x180 -> 0x1280, global moved 0x4200 -> 0x4580, callee moved too!
        # - FuncB stayed at 0x1300 (EXACT)
        # - FuncDead removed (MISSING)
        new_text = bytearray(0x2000)
        func_a_new = (
            b"\x48\x89\x5C\x24\x08\x57\x48\x83\xEC\x20"
            + b"\x48\x8B\x05" + struct.pack("<i", 0x4580 - 0x1291)
            + b"\xE8" + struct.pack("<i", 0x1900 - 0x1296)
            + b"\x48\x8B\x5C\x24\x30\x48\x83\xC4\x20\x5F\xC3"
        )
        new_text[0x280:0x280 + len(func_a_new)] = func_a_new
        new_text[0x300:0x300 + len(func_b)] = func_b

        self.old_dump = self.dir / "old.dump.exe"
        self.new_dump = self.dir / "new.dump.exe"
        self.old_dump.write_bytes(build_synthetic_pe64(bytes(old_text), b"\x00" * 0x1000, 0x6A000001))
        self.new_dump.write_bytes(build_synthetic_pe64(bytes(new_text), b"\x00" * 0x1000, 0x6B000002))

    def tearDown(self):
        self.tmp.cleanup()

    def test_match_code_and_global_and_export_header(self):
        rva_file = self.dir / "rvas.txt"
        rva_file.write_text(
            "# Sample mod RVA list\n"
            "FuncA = 0x1100\n"
            "FuncB = 0x1300\n"
            "GlobalMgr = 0x4200\n"
            "FuncDead = 0x1500\n",
            encoding="utf-8",
        )
        out_json = self.dir / "out.json"
        out_hdr = self.dir / "out.h"
        rc = am.main([
            "match", "--old", str(self.old_dump), "--new", str(self.new_dump),
            "--rvas", str(rva_file), "--json", str(out_json), "--header", str(out_hdr),
        ])
        self.assertEqual(rc, 1)  # 1 missing -> exit 1
        data = {r["name"]: r for r in json.loads(out_json.read_text(encoding="utf-8"))}
        self.assertEqual(data["FuncA"]["status"], "MOVED")
        self.assertEqual(data["FuncA"]["new_rva"], "0x1280")
        self.assertEqual(data["FuncB"]["status"], "EXACT")
        self.assertEqual(data["FuncB"]["new_rva"], "0x1300")
        self.assertEqual(data["GlobalMgr"]["kind"], "global")
        self.assertEqual(data["GlobalMgr"]["status"], "MOVED")
        self.assertEqual(data["GlobalMgr"]["new_rva"], "0x4580")
        self.assertEqual(data["FuncDead"]["status"], "MISSING")
        hdr = out_hdr.read_text(encoding="utf-8")
        self.assertIn("constexpr uint32_t kRva_FuncA = 0x1280;", hdr)
        self.assertIn("constexpr uint32_t kRva_GlobalMgr = 0x4580;", hdr)

    def test_aob_and_check_roundtrip(self):
        aob_json = self.dir / "aobs.json"
        rc = am.main(["aob", "--dump", str(self.old_dump), "--rva", "0x1100", "0x1300", "--json", str(aob_json)])
        self.assertEqual(rc, 0)
        rows = json.loads(aob_json.read_text(encoding="utf-8"))
        pats = self.dir / "pats.txt"
        pats.write_text("\n".join(f"{r['name']} = {r['pattern']}" for r in rows) + "\n", encoding="utf-8")
        rc2 = am.main(["check", "--dump", str(self.new_dump), "--patterns", str(pats)])
        self.assertEqual(rc2, 0)

    def test_inspect_runs_cleanly(self):
        rc = am.main([
            "inspect", "--old", str(self.old_dump), "--new", str(self.new_dump),
            "--old-rva", "0x1100", "--new-rva", "0x1280", "--bytes", "32",
        ])
        self.assertEqual(rc, 0)


if __name__ == "__main__":
    unittest.main()
