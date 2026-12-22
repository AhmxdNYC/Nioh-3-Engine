#!/usr/bin/env python3
"""
Nioh 3 All-Mod Patch Audit Script (tools/patch_audit.py)

One-command verification of EVERY mod (EngineFix, Training, BossRematch, CamKiProbe)
against any Nioh3.dump.exe (v2.02 baseline, DLC2, or future patches):
  1. Runs tools/dlc2check/dlc2check.py across all 1,631+ RVAs, sites, patches, and deps.
  2. Verifies every critical struct-offset anchor directly from disassembly of the dump.
  3. Verifies every critical runtime byte-check / hook site against the dump.

Usage:
  py -3 tools/patch_audit.py --dump "D:\\nioh3-re\\exe-dlc2-day1\\Nioh3.dump.exe"
  py -3 tools/patch_audit.py --dump "D:\\nioh3-re\\exe-baseline-pre-dlc2-e22c4a63\\Nioh3.dump.exe"
"""
import argparse
import json
import pathlib
import re
import struct
import subprocess
import sys

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

ROOT = pathlib.Path(__file__).resolve().parent.parent


def load_rva_map(json_path: pathlib.Path) -> dict:
    raw = json.loads(json_path.read_text(encoding="utf-8"))
    out = {}
    items = raw if isinstance(raw, list) else raw.get("rvas", raw.get("entries", list(raw.values())))
    if isinstance(raw, dict) and all(isinstance(v, dict) for v in raw.values()):
        for k, v in raw.items():
            try:
                out[int(k, 16)] = v
            except Exception:
                pass
    else:
        for e in items:
            if isinstance(e, dict) and "rva" in e:
                r = e["rva"]
                out[int(r, 16) if isinstance(r, str) else int(r)] = e
    return out


class Dump:
    def __init__(self, path: pathlib.Path):
        self.path = path
        self.buf = path.read_bytes()
        self.pe = pefile.PE(data=self.buf, fast_load=True)
        self.ts = self.pe.FILE_HEADER.TimeDateStamp
        self.is_dlc2 = self.ts >= 0x6B1FC343
        sec = self.pe.sections[0]
        self.text_va = sec.VirtualAddress
        self.text_raw = sec.PointerToRawData
        self.text_sz = sec.SizeOfRawData
        self.text = self.buf[self.text_raw : self.text_raw + self.text_sz]
        self.md = Cs(CS_ARCH_X86, CS_MODE_64)

    def read_rva(self, rva: int, n: int) -> bytes:
        off = self.pe.get_offset_from_rva(rva)
        return self.buf[off : off + n]

    def disasm(self, rva: int, n: int = 128):
        return list(self.md.disasm(self.read_rva(rva, n), rva))

    def resolve_entry(self, entry: dict) -> list:
        pat = entry["pattern"].split()
        rx = b"".join(b"." if t in ("??", "?") else re.escape(bytes([int(t, 16)])) for t in pat)
        ms = [self.text_va + m.start() + entry.get("offset", 0) for m in re.finditer(rx, self.text, re.DOTALL)]
        return ms

    def resolve_rva(self, rva_map: dict, base_rva: int) -> int:
        if self.ts == 0x6AA7C106:
            return base_rva
        ms = self.resolve_entry(rva_map[base_rva])
        if len(ms) != 1:
            raise RuntimeError(f"Expected 1 match for 0x{base_rva:X}, got {len(ms)}")
        return ms[0]

    def find_binding_fn(self, name: bytes) -> int:
        idx = self.buf.find(name + b"\x00")
        if idx < 0:
            raise RuntimeError(f"String {name!r} not found")
        srva = self.pe.get_rva_from_offset(idx)
        sva = self.pe.OPTIONAL_HEADER.ImageBase + srva
        p = self.buf.find(struct.pack("<Q", sva))
        if p < 0:
            raise RuntimeError(f"Pointer to {name!r} not found")
        fn_va = struct.unpack("<Q", self.buf[p + 8 : p + 16])[0]
        return fn_va - self.pe.OPTIONAL_HEADER.ImageBase


def main() -> int:
    ap = argparse.ArgumentParser(description="Exhaustive 4-mod Nioh 3 patch audit")
    ap.add_argument("--dump", required=True, help="Path to Nioh3.dump.exe")
    ap.add_argument("--skip-dlc2check", action="store_true", help="Skip dlc2check.py RVA/pattern scan")
    args = ap.parse_args()

    dump_path = pathlib.Path(args.dump)
    if not dump_path.exists():
        print(f"ERROR: dump not found: {dump_path}", file=sys.stderr)
        return 2

    d = Dump(dump_path)
    tag = "DLC2+" if d.is_dlc2 else "v2.02"
    print(f"=== Nioh 3 Patch Audit: {dump_path.name} (TimeDateStamp=0x{d.ts:X}, build={tag}) ===")

    failures = []

    def check(name: str, ok: bool, detail: str = ""):
        status = "PASS" if ok else "FAIL"
        print(f"  [{status}] {name}" + (f" ({detail})" if detail else ""))
        if not ok:
            failures.append(f"{name}: {detail}")

    # 1. Run dlc2check.py across every mod with a table
    if not args.skip_dlc2check:
        cmd = [sys.executable, str(ROOT / "tools" / "dlc2check" / "dlc2check.py"), "--dump", str(dump_path), "--allow-moved"]
        r = subprocess.run(cmd, cwd=str(ROOT), capture_output=True, text=True)
        last_lines = [l for l in r.stdout.splitlines() if "PASS:" in l or "FAIL:" in l or "total" in l]
        check("dlc2check.py (all mods: RVAs/sites/patches/deps)", r.returncode == 0, "; ".join(last_lines[-3:]))
        if r.returncode != 0:
            print(r.stdout[-1500:])
            print(r.stderr[-800:])

    ef = load_rva_map(ROOT / "mod" / "Nioh3EngineFix" / "rvas.json")
    tr = load_rva_map(ROOT / "mod" / "Nioh3Training" / "rvas.json")
    br = load_rva_map(ROOT / "mod" / "Nioh3BossRematch" / "rvas.json")

    print("\n--- Struct Offset Anchors ---")

    # Anchor 1: ActionCtrl +0xEA0 / +0xEA4 & Status +0x2DC8 (pred1 0x2A3264)
    r_p1 = d.resolve_rva(tr, 0x2A3264)
    ins_p1 = [f"{i.mnemonic} {i.op_str}" for i in d.disasm(r_p1, 96)]
    want_ea0 = "0xea4" if d.is_dlc2 else "0xea0"
    check("ActionCtrl i-frame base (0xEA0/0xEA4)", any(want_ea0 in s for s in ins_p1), f"fn=0x{r_p1:X}")
    check("Status flags +0x2DC8 unchanged", any("0x2dc8" in s for s in ins_p1), f"fn=0x{r_p1:X}")

    # Anchor 2: Actor NoHit (+0xABC0/+0xABD0), IsNoDamage (+0xADB1/+0xADC1), ActionCtrl +0xEB1/+0xEB5 (IFRAMECT 0x117A6D0)
    r_ct = d.resolve_rva(tr, 0x117A6D0)
    ins_ct = [f"{i.mnemonic} {i.op_str}" for i in d.disasm(r_ct + 0xB0, 0x160)]
    check("Actor NoHit (+0xABC0/+0xABD0)", any(("0xabd0" if d.is_dlc2 else "0xabc0") in s for s in ins_ct), f"fn=0x{r_ct:X}")
    check("Actor IsNoDamage (+0xADB1/+0xADC1)", any(("0xadc1" if d.is_dlc2 else "0xadb1") in s for s in ins_ct), f"fn=0x{r_ct:X}")
    check("ActionCtrl NoHit (+0xEB1/+0xEB5)", any(("0xeb5" if d.is_dlc2 else "0xeb1") in s for s in ins_ct), f"fn=0x{r_ct:X}")

    # Anchor 3: Actor +0xAB84/+0xAB94 (FormSteerWallRay 0xB9E50)
    r_ws = d.resolve_rva(br, 0xB9E50)
    b_ws = d.read_rva(r_ws, 16)
    want_ab84 = b"\x94\xAB" if d.is_dlc2 else b"\x84\xAB"
    check("Actor kind (+0xAB84/+0xAB94)", b_ws[8:10] == want_ab84, f"fn=0x{r_ws:X} bytes={b_ws[6:12].hex(' ')}")

    # Anchor 4: Status Arts Proficiency (+0x3300/+0x3440) via 0x357818
    r_ap = d.resolve_rva(tr, 0x357818)
    b_ap = d.read_rva(r_ap, 24)
    want_ap = struct.pack("<I", 0x3440 if d.is_dlc2 else 0x3300)
    check("Status ArtsProficiency (+0x3300/+0x3440)", b_ap[15:19] == want_ap, f"fn=0x{r_ap:X}")

    # Anchor 5: Status Ninjutsu gauge (+0x3688/+0x37C8 & 3/6 slots) via Player::FullNinjutsuGauge
    r_nj = d.find_binding_fn(b"Player::FullNinjutsuGauge")
    ins_nj = [f"{i.mnemonic} {i.op_str}" for i in d.disasm(r_nj, 140)]
    want_nj_off = "0x37c8" if d.is_dlc2 else "0x3688"
    want_nj_cnt = "cmp r8d, 6" if d.is_dlc2 else "cmp r8d, 3"
    check("Status Ninjutsu base (+0x3688/+0x37C8)", any(want_nj_off in s for s in ins_nj), f"fn=0x{r_nj:X}")
    check("Status Ninjutsu slot count (3/6)", any(want_nj_cnt in s for s in ins_nj), f"fn=0x{r_nj:X}")

    # Anchor 6: Hit/Dmg +0x14C/+0x150 and +0x2A0/+0x2A1 (IFRAMEDM 0x78A7F0)
    r_dm = d.resolve_rva(tr, 0x78A7F0)
    ins_dm = [f"{i.mnemonic} {i.op_str}" for i in d.disasm(r_dm, 90)]
    check("Hit/Dmg +0x14C/+0x150", any(("0x150" if d.is_dlc2 else "0x14c") in s for s in ins_dm), f"fn=0x{r_dm:X}")
    check("Hit/Dmg +0x2A0/+0x2A1", any(("0x2a1" if d.is_dlc2 else "0x2a0") in s for s in ins_dm), f"fn=0x{r_dm:X}")

    # Anchor 7: PlayerTab LvSyncDirty (+0x140E/+0x1435) via 0x5507AB
    r_lv = d.resolve_rva(br, 0x5507AB)
    b_lv = d.read_rva(r_lv, 20)
    lv_off = struct.unpack_from("<I", b_lv, 14)[0]
    check("PlayerTab LvSyncDirty (+0x140E/+0x1435)", lv_off == (0x1435 if d.is_dlc2 else 0x140E), f"got=0x{lv_off:X}")

    # Anchor 8: TimeMgr +0x588/+0x590 (PracticeFreeze 0x5AD64A)
    r_fr = d.resolve_rva(tr, 0x5AD64A)
    b_fr = d.read_rva(r_fr - 7, 8)
    fr_off = struct.unpack_from("<I", b_fr, 3)[0]
    check("TimeMgr stop flags (+0x588/+0x590)", fr_off == (0x590 if d.is_dlc2 else 0x588), f"got=0x{fr_off:X}")

    # Anchor 9: AI Algo SetTimer (+0x1098/+0x10B0) via 0x8DCA20
    r_ai = d.resolve_rva(tr, 0x8DCA20)
    b_ai = d.read_rva(r_ai + 0x2C, 4)
    ai_off = struct.unpack_from("<I", b_ai, 0)[0]
    check("AI Algo timers (+0x1098/+0x10B0)", ai_off == (0x10B0 if d.is_dlc2 else 0x1098), f"got=0x{ai_off:X}")

    print("\n--- Critical Byte-Check Sites ---")

    # Check 1: STYLE PURIFY / KIFLAG (0x2362ED7)
    r_kf = d.resolve_rva(tr, 0x2362ED7)
    b_kf = d.read_rva(r_kf, 17)
    check("STYLE PURIFY / KIFLAG 2362ED7 (test +0x13C,0x2000; je)", b_kf[:13] == bytes.fromhex("41F7863C010000002000000F84"), f"rva=0x{r_kf:X}")

    # Check 2: KIOBJ (0x660B98)
    r_ko = d.resolve_rva(tr, 0x660B98)
    b_ko = d.read_rva(r_ko, 24)
    ok_ko = b_ko in (
        bytes.fromhex("48895C240848896C2410488974241857415641574883EC30"),
        bytes.fromhex("488BC448895808488968184889702057415641574883EC30"),
    )
    check("KIOBJ 660B98 prologue", ok_ko, f"rva=0x{r_ko:X}")

    # Check 3: SaveFiles TopMode (0x85960)
    r_sf = d.resolve_rva(load_rva_map(ROOT / "mod" / "saves" / "rvas.json"), 0x85960)
    b_sf = d.read_rva(r_sf, 14)
    check("SaveFiles TopMode 85960 head", b_sf[:3] == b"\x48\x8B\x15" and b_sf[7:14] == bytes.fromhex("33C04885D2741C"), f"rva=0x{r_sf:X}")

    # Check 4: Menu InputBlockProbe KeyGate (0x438617)
    r_kg = d.resolve_rva(ef, 0x438617)
    b_kg = d.read_rva(r_kg, 17)
    ok_kg = b_kg in (
        bytes.fromhex("488B81F8000000488BF9483981F0000000"),
        bytes.fromhex("488B81F80000004C8BC1483981F0000000"),
    )
    check("EngineFix Menu KeyGate 438617", ok_kg, f"rva=0x{r_kg:X}")

    # Check 5: DXB ComputeEnd7D (0x8988A8)
    r_ce = d.resolve_rva(ef, 0x8988A8)
    b_ce = d.read_rva(r_ce, 28)
    ok_ce = (
        b_ce[:16] == bytes.fromhex("40534883EC2048830204488BD933D2E8")
        and b_ce[20:28] == bytes.fromhex("838B240B000020C6")
    )
    check("EngineFix DXB ComputeEnd7D 8988A8", ok_ce, f"rva=0x{r_ce:X}")

    # Check 6: BossRematch ActorTableGlobal (0x2BF7E8)
    r_at = d.resolve_rva(br, 0x2BF7E8)
    b_at = d.read_rva(r_at, 36)
    ok_at = (
        b_at[:10] == bytes.fromhex("4883EC28488BD1488B0D")
        and b_at[14:36] == bytes.fromhex("4885C9740C4881C1980B0000E8110000004883C428C3")
    )
    check("BossRematch ActorTableGlobal 2BF7E8", ok_at, f"rva=0x{r_at:X}")

    # Check 7: Training MissionRequestById (0x2239600)
    r_mr = d.resolve_rva(tr, 0x2239600)
    b_mr = d.read_rva(r_mr, 4)
    check("Training MissionRequestById 2239600 prologue", b_mr == bytes.fromhex("488BC448"), f"rva=0x{r_mr:X}")

    # Check 8: Training NOFIN lethal cond 0x27 (0x329C9F)
    r_nf = d.resolve_rva(tr, 0x329C9F)
    b_nf = d.read_rva(r_nf - 12, 13)
    check("Training NOFIN lethal 329C9F (mov edx, 0x27; call)", b_nf[:5] == bytes.fromhex("BA27000000") and b_nf[12] == 0xE8, f"rva=0x{r_nf:X}")

    print(f"\n=== RESULT: {len(failures)} failure(s) ===")
    if failures:
        for f in failures:
            print("  FAIL:", f)
        return 1
    print("ALL PATCH AUDIT CHECKS PASSED!")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
