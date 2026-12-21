#!/usr/bin/env python3
r"""Nioh 3 Modder Address Matcher & AOB Generator (tools/modder/nioh3_address_matcher.py)

A standalone, zero-dependency Python 3 tool for Nioh 3 modders to:
  1. Port RVAs (code functions, hook sites, AND .data/.rdata globals) from an old
     decrypted Nioh3.dump.exe to a new patch's Nioh3.dump.exe (`match`).
  2. Generate minimal, unique, patch-proof AOB byte patterns (wildcarding RIP-relative
     displacements and rel32 call/jmp targets) from a single dump (`aob`).
  3. Audit an existing list of AOB patterns against a new patch dump to immediately see
     what still matches uniquely, what moved, what went missing, or what became ambiguous (`check`).
  4. Inspect old vs. new bytes / instructions side-by-side to catch changed struct offsets (`inspect`).

Why a decrypted dump?
  Steam's on-disk Nioh3.exe encrypts .text; static scanning on disk matches nothing.
  Dump the running game cleanly first (with mods disabled) using:
      py -3 tools/progress/dump_nioh3.py old_Nioh3.dump.exe

Optional speedup/accuracy:
  Works out of the box with Python 3.9+ standard library only.
  If `capstone` is installed (`py -3 -m pip install capstone`), it is used automatically
  for full x86-64 disassembly and struct-offset inspection.

Quick examples:
  # 1. Port RVAs from an old patch to a new patch (code + globals!)
  py -3 tools/modder/nioh3_address_matcher.py match --old old.dump.exe --new new.dump.exe --rvas my_rvas.txt
  py -3 tools/modder/nioh3_address_matcher.py match --old old.dump.exe --new new.dump.exe --rva 0x3AA368 0x4B5A7C8 --header ported_rvas.h

  # 2. Generate unique patch-proof AOB patterns from one dump
  py -3 tools/modder/nioh3_address_matcher.py aob --dump Nioh3.dump.exe --rvas my_rvas.txt

  # 3. Check your existing AOB signatures against a new patch
  py -3 tools/modder/nioh3_address_matcher.py check --dump new.dump.exe --patterns my_patterns.txt

  # 4. Compare instructions/bytes at an old RVA vs a matched new RVA (spot struct-offset shifts!)
  py -3 tools/modder/nioh3_address_matcher.py inspect --old old.dump.exe --new new.dump.exe --old-rva 0x3AA368 --new-rva 0x3AB120
"""
from __future__ import annotations

import argparse
import csv
import json
from pathlib import Path
import re
import struct
import sys
from typing import Dict, List, Optional, Sequence, Tuple

try:
    import capstone  # type: ignore
    _HAS_CAPSTONE = True
except ImportError:
    capstone = None
    _HAS_CAPSTONE = False


# ---- PE image loader (supports both memory-layout dumps and standard PE files) -------------------------------------------

class PEImage:
    def __init__(self, path: Path):
        self.path = path
        self.data = path.read_bytes()
        if len(self.data) < 0x100 or self.data[:2] != b"MZ":
            raise ValueError(f"{path}: not a valid PE file (missing MZ header)")
        pe_off = struct.unpack_from("<I", self.data, 0x3C)[0]
        if pe_off + 24 > len(self.data) or self.data[pe_off:pe_off + 4] != b"PE\0\0":
            raise ValueError(f"{path}: missing PE signature")
        self.num_sections = struct.unpack_from("<H", self.data, pe_off + 6)[0]
        self.timestamp = struct.unpack_from("<I", self.data, pe_off + 8)[0]
        opt_size = struct.unpack_from("<H", self.data, pe_off + 20)[0]
        opt_off = pe_off + 24
        magic = struct.unpack_from("<H", self.data, opt_off)[0]
        if magic != 0x20B:
            raise ValueError(f"{path}: expected PE32+ (x64), got magic 0x{magic:X}")
        self.image_base = struct.unpack_from("<Q", self.data, opt_off + 24)[0]
        self.size_of_image = struct.unpack_from("<I", self.data, opt_off + 56)[0]

        sec_off = opt_off + opt_size
        self.sections: List[Dict[str, object]] = []
        for i in range(self.num_sections):
            off = sec_off + i * 40
            raw_name = self.data[off:off + 8].split(b"\0", 1)[0].decode("ascii", "replace")
            vsize, va, rsize, rptr = struct.unpack_from("<IIII", self.data, off + 8)
            chars = struct.unpack_from("<I", self.data, off + 36)[0]
            self.sections.append({
                "name": raw_name,
                "va": va,
                "vsize": vsize,
                "rptr": rptr,
                "rsize": rsize,
                "chars": chars,
                "exec": bool(chars & 0x20000000),
            })

        # Build executable slices: list of (va, bytes_view, file_off)
        self.exec_ranges: List[Tuple[int, int, int]] = []
        for s in self.sections:
            if s["exec"] and int(s["rsize"]) > 0:
                rptr = int(s["rptr"])
                rsize = min(int(s["rsize"]), max(0, len(self.data) - rptr))
                if rsize > 0:
                    self.exec_ranges.append((int(s["va"]), rptr, rsize))

    def rva_to_offset(self, rva: int) -> Optional[int]:
        for s in self.sections:
            va = int(s["va"])
            span = max(int(s["vsize"]), int(s["rsize"]))
            if va <= rva < va + span:
                off = int(s["rptr"]) + (rva - va)
                if 0 <= off < len(self.data):
                    return off
        if 0 <= rva < len(self.data):
            return rva
        return None

    def section_of_rva(self, rva: int) -> Optional[Dict[str, object]]:
        for s in self.sections:
            va = int(s["va"])
            span = max(int(s["vsize"]), int(s["rsize"]))
            if va <= rva < va + span:
                return s
        return None

    def is_exec_rva(self, rva: int) -> bool:
        sec = self.section_of_rva(rva)
        return bool(sec and sec["exec"])

    def read_rva(self, rva: int, length: int) -> bytes:
        off = self.rva_to_offset(rva)
        if off is None or off + length > len(self.data):
            return b""
        return self.data[off:off + length]


# ---- x86-64 instruction decoder (Capstone when installed, stdlib fallback otherwise) -------------------------------------

_LEGACY_PREFIXES = frozenset({0xF0, 0xF2, 0xF3, 0x2E, 0x36, 0x3E, 0x26, 0x64, 0x65, 0x66, 0x67})


def _stdlib_decode_one(buf: bytes, pos: int) -> Tuple[int, List[int], Optional[Tuple[int, int]]]:
    """Minimal x86-64 instruction decoder returning (length, reloc_byte_offsets, rip_ref).

    reloc_byte_offsets: byte indices inside [0..length-1] that hold a rel32 branch target
                        or RIP-relative disp32 (and should be wildcarded for patch resilience).
    rip_ref: (disp_offset_in_insn, disp32_signed) if the instruction uses [rip + disp32].
    """
    n = len(buf)
    start = pos
    if pos >= n:
        return (1, [], None)

    has_66 = False
    rex = 0
    while pos < n and buf[pos] in _LEGACY_PREFIXES:
        if buf[pos] == 0x66:
            has_66 = True
        pos += 1
    if pos < n and 0x40 <= buf[pos] <= 0x4F:
        rex = buf[pos]
        pos += 1
    if pos >= n:
        return (max(1, pos - start), [], None)

    op = buf[pos]
    pos += 1

    # Direct rel32 call / jmp: E8 rel32, E9 rel32
    if op in (0xE8, 0xE9):
        if pos + 4 <= n:
            d = pos - start
            return (d + 4, [d, d + 1, d + 2, d + 3], None)
        return (n - start, [], None)

    # Short branches / loops: EB, 70..7F, E0..E3
    if op == 0xEB or (0x70 <= op <= 0x7F) or (0xE0 <= op <= 0xE3):
        return (min(n - start, (pos - start) + 1), [], None)

    # Simple 1-byte opcodes with no ModRM and no imm
    if op in (0x90, 0xC3, 0xCC, 0xC9, 0xF4, 0xF8, 0xF9, 0xFC, 0xFD) or (0x50 <= op <= 0x5F):
        return (pos - start, [], None)

    # B0..B7 mov r8, imm8; B8..BF mov r32/r64, imm32/imm64
    if 0xB0 <= op <= 0xB7:
        return (min(n - start, (pos - start) + 1), [], None)
    if 0xB8 <= op <= 0xBF:
        imm = 8 if (rex & 0x08) else (2 if has_66 else 4)
        return (min(n - start, (pos - start) + imm), [], None)

    # C2 ret imm16
    if op == 0xC2:
        return (min(n - start, (pos - start) + 2), [], None)

    # A8 test al, imm8; A9 test eax, imm32; 04/0C/14/1C/24/2C/34/3C imm8; 05/0D/15/1D/25/2D/35/3D imm32
    if op in (0xA8, 0x04, 0x0C, 0x14, 0x1C, 0x24, 0x2C, 0x34, 0x3C, 0x6A):
        return (min(n - start, (pos - start) + 1), [], None)
    if op in (0xA9, 0x05, 0x0D, 0x15, 0x1D, 0x25, 0x2D, 0x35, 0x3D, 0x68):
        imm = 2 if has_66 else 4
        return (min(n - start, (pos - start) + imm), [], None)

    # VEX 2-byte (C5) / 3-byte (C4) prefixes
    is_vex = False
    op2 = -1
    if op == 0xC5 and pos + 2 <= n:
        is_vex = True
        pos += 1  # vex byte 1
        op = buf[pos]
        pos += 1
    elif op == 0xC4 and pos + 3 <= n:
        is_vex = True
        m_map = buf[pos] & 0x1F
        pos += 2  # vex byte 1 & 2
        op = buf[pos]
        pos += 1
        if m_map in (2, 3):
            op2 = op
    elif op == 0x0F:
        if pos >= n:
            return (pos - start, [], None)
        op2 = buf[pos]
        pos += 1
        # 0F 80..8F: Jcc rel32
        if 0x80 <= op2 <= 0x8F:
            if pos + 4 <= n:
                d = pos - start
                return (d + 4, [d, d + 1, d + 2, d + 3], None)
            return (n - start, [], None)
        # 0F 38 xx / 0F 3A xx (3-byte opcodes)
        if op2 in (0x38, 0x3A):
            if pos >= n:
                return (pos - start, [], None)
            op3 = buf[pos]
            pos += 1
            extra_imm = 1 if op2 == 0x3A else 0
            return _decode_modrm(buf, start, pos, extra_imm, has_66, rex)
        # 0F 05 syscall, 0F 31 rdtsc, 0F A2 cpuid, 0F 0B ud2, 0F 77 emms, 0F C8..CF bswap
        if op2 in (0x05, 0x0B, 0x31, 0x77, 0xA2) or (0xC8 <= op2 <= 0xCF):
            return (pos - start, [], None)
        # 0F BA / 0F 70..73 / 0F A4 / 0F AC / 0F C2 / 0F C4 / 0F C5 / 0F C6 have imm8
        extra_imm = 1 if op2 in (0x70, 0x71, 0x72, 0x73, 0xA4, 0xAC, 0xBA, 0xC2, 0xC4, 0xC5, 0xC6) else 0
        return _decode_modrm(buf, start, pos, extra_imm, has_66, rex)

    if is_vex:
        # VEX instructions nearly all use ModRM; a few (vshufps, vperm*, vcmp*, vblend*, vinsert*, vextract*) take imm8
        imm_ops = {0x04, 0x05, 0x06, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
                   0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1D, 0x20, 0x21, 0x22, 0x40, 0x41,
                   0x42, 0x44, 0x46, 0x4A, 0x4B, 0x4C, 0x60, 0x61, 0x62, 0x63, 0x70, 0xC2, 0xC4, 0xC6}
        extra_imm = 1 if op in imm_ops else 0
        return _decode_modrm(buf, start, pos, extra_imm, has_66, rex)

    # Standard 1-byte ModRM opcodes
    imm = 0
    if op in (0x80, 0x82, 0x83, 0xC0, 0xC1, 0xC6, 0x6B):
        imm = 1
    elif op in (0x81, 0xC7, 0x69):
        imm = 2 if has_66 else 4
    elif op == 0xF6:
        if pos < n and ((buf[pos] >> 3) & 7) in (0, 1):
            imm = 1
    elif op == 0xF7:
        if pos < n and ((buf[pos] >> 3) & 7) in (0, 1):
            imm = 2 if has_66 else 4
    return _decode_modrm(buf, start, pos, imm, has_66, rex)


def _decode_modrm(buf: bytes, start: int, pos: int, imm: int, has_66: bool, rex: int) -> Tuple[int, List[int], Optional[Tuple[int, int]]]:
    n = len(buf)
    if pos >= n:
        return (max(1, pos - start), [], None)
    modrm = buf[pos]
    pos += 1
    mod = (modrm >> 6) & 3
    rm = modrm & 7
    relocs: List[int] = []
    rip_ref: Optional[Tuple[int, int]] = None

    if mod != 3 and rm == 4:  # SIB byte
        if pos >= n:
            return (n - start, [], None)
        sib = buf[pos]
        pos += 1
        base = sib & 7
        if mod == 0 and base == 5:
            pos += 4
    if mod == 0 and rm == 5:  # RIP-relative disp32!
        if pos + 4 <= n:
            d = pos - start
            disp = struct.unpack_from("<i", buf, pos)[0]
            relocs.extend([d, d + 1, d + 2, d + 3])
            rip_ref = (d, disp)
        pos += 4
    elif mod == 1:
        pos += 1
    elif mod == 2:
        pos += 4

    pos += imm
    return (min(n - start, max(1, pos - start)), relocs, rip_ref)


def decode_window(data: bytes, base_rva: int, max_bytes: int) -> List[Tuple[int, int, List[int], Optional[int], str]]:
    """Decode instructions from `data[:max_bytes]`.

    Returns list of (rel_offset, length, wildcard_rel_offsets, rip_target_rva_or_None, disasm_text).
    """
    chunk = data[:max_bytes]
    out: List[Tuple[int, int, List[int], Optional[int], str]] = []
    if _HAS_CAPSTONE:
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
        md.detail = True
        for insn in md.disasm(chunk, base_rva):
            rel_off = insn.address - base_rva
            wc: List[int] = []
            rip_target: Optional[int] = None
            # Wildcard RIP-relative disp32
            for op in insn.operands:
                if op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP:
                    doff = insn.disp_offset
                    dsize = insn.disp_size
                    if doff and dsize:
                        wc.extend(range(doff, doff + dsize))
                    rip_target = insn.address + insn.size + op.mem.disp
            # Wildcard rel32 branch/call targets (E8, E9, 0F 8x)
            if insn.group(capstone.CS_GRP_CALL) or insn.group(capstone.CS_GRP_JUMP):
                if insn.imm_offset and insn.imm_size == 4:
                    wc.extend(range(insn.imm_offset, insn.imm_offset + 4))
            text = f"{insn.mnemonic} {insn.op_str}".strip()
            out.append((rel_off, insn.size, sorted(set(wc)), rip_target, text))
        return out

    pos = 0
    while pos < len(chunk):
        ln, relocs, rip_ref = _stdlib_decode_one(chunk, pos)
        rip_target = None
        if rip_ref is not None:
            rip_target = base_rva + pos + ln + rip_ref[1]
        hex_b = " ".join(f"{b:02X}" for b in chunk[pos:pos + ln])
        out.append((pos, ln, relocs, rip_target, hex_b))
        pos += ln
    return out


# ---- Pattern compilation & fast scanning ---------------------------------------------------------------------------------

def parse_aob(pattern: str) -> Tuple[bytes, bytes]:
    """Parse '48 89 ?? 24 ?' into (needle_bytes, mask_bytes) where mask=0xFF means literal, 0x00 means wildcard."""
    toks = pattern.strip().split()
    if not toks:
        raise ValueError("Empty AOB pattern")
    vals = bytearray()
    mask = bytearray()
    for t in toks:
        if t in ("?", "??", "**"):
            vals.append(0)
            mask.append(0)
        elif len(t) == 2 and all(c in "0123456789abcdefABCDEF" for c in t):
            vals.append(int(t, 16))
            mask.append(0xFF)
        else:
            raise ValueError(f"Invalid AOB byte token: {t!r}")
    return bytes(vals), bytes(mask)


def format_aob(vals: bytes, mask: bytes) -> str:
    return " ".join(f"{b:02X}" if m else "??" for b, m in zip(vals, mask))


def _longest_literal_run(vals: bytes, mask: bytes) -> Tuple[int, bytes]:
    best_off, best_len = 0, 0
    cur_off, cur_len = 0, 0
    for i, m in enumerate(mask):
        if m:
            if cur_len == 0:
                cur_off = i
            cur_len += 1
            if cur_len > best_len:
                best_off, best_len = cur_off, cur_len
        else:
            cur_len = 0
    return best_off, vals[best_off:best_off + best_len]


def scan_pattern(img: PEImage, vals: bytes, mask: bytes, max_hits: int = 8) -> List[int]:
    """Scan all executable sections of `img` for (vals, mask). Returns list of matching RVAs (up to max_hits)."""
    plen = len(vals)
    if plen == 0:
        return []
    anchor_off, anchor = _longest_literal_run(vals, mask)
    if not anchor:
        return []
    checks = [(i, vals[i]) for i in range(plen) if mask[i] and not (anchor_off <= i < anchor_off + len(anchor))]
    data = img.data
    hits: List[int] = []
    for va, rptr, rsize in img.exec_ranges:
        end = rptr + rsize
        start = rptr + anchor_off
        limit = end - (plen - anchor_off) + 1
        pos = start
        while pos < limit:
            idx = data.find(anchor, pos, limit)
            if idx < 0:
                break
            cand = idx - anchor_off
            ok = True
            for off, b in checks:
                if data[cand + off] != b:
                    ok = False
                    break
            if ok:
                hits.append(va + (cand - rptr))
                if len(hits) >= max_hits:
                    return hits
            pos = idx + 1
    return hits


def build_pattern_at(img: PEImage, start_rva: int, min_len: int) -> Optional[Tuple[bytes, bytes]]:
    raw = img.read_rva(start_rva, min_len + 24)
    if len(raw) < min_len:
        return None
    insns = decode_window(raw, start_rva, min_len + 16)
    vals = bytearray()
    mask = bytearray()
    for rel, ln, wc, _, _ in insns:
        seg = raw[rel:rel + ln]
        wc_set = set(wc)
        for i, b in enumerate(seg):
            if i in wc_set:
                vals.append(0)
                mask.append(0)
            else:
                vals.append(b)
                mask.append(0xFF)
        if len(vals) >= min_len:
            break
    if len(vals) < min_len or sum(1 for m in mask if m) < 6:
        return None
    return bytes(vals), bytes(mask)


def derive_unique_code_pattern(img: PEImage, rva: int) -> Optional[Tuple[int, bytes, bytes]]:
    """Find the smallest unique wildcarded pattern anchored at or shortly before `rva`.

    Returns (offset_from_pattern_start_to_rva, vals, mask) or None.
    """
    for back in (0, 8, 16, 24):
        cand_rva = rva - back
        if cand_rva < 0 or not img.is_exec_rva(cand_rva):
            continue
        for length in (16, 24, 32, 48, 64, 80, 96):
            pat = build_pattern_at(img, cand_rva, length)
            if pat is None:
                continue
            vals, mask = pat
            hits = scan_pattern(img, vals, mask, max_hits=2)
            if len(hits) == 1 and hits[0] == cand_rva:
                return (back, vals, mask)
    return None


def find_rip_anchors_for_global(img: PEImage, target_rva: int, max_anchors: int = 12) -> List[Tuple[int, int, int]]:
    """Find RIP-relative instructions in executable sections that reference `target_rva`.

    Returns list of (insn_rva, insn_len, disp_offset_in_insn).
    """
    anchors: List[Tuple[int, int, int]] = []
    data = img.data
    # Fast byte-scan for RIP-relative ModRM (xx000101 -> (b & 0xC7) == 0x05) followed by matching disp32!
    # An instruction referencing target_rva via [rip + disp32] has disp32 = target_rva - (next_rip),
    # where next_rip = disp_rva + 4 (+ optional imm 0..4). We verify with the decoder!
    for va, rptr, rsize in img.exec_ranges:
        # Check common 7-byte RIP-relative instructions (REX + op + ModRM(mod=0,rm=5) + disp32):
        # 48 8B / 48 8D / 4C 8B / 4C 8D / 48 89 / 48 39 / 48 3B / 8B / 89 / 80 3D / C6 05 / C7 05 / F3 0F / F2 0F
        end = rptr + rsize - 8
        # Compute candidate disp32 for every ModRM=xx000101 would be slow in pure Python if scanning 50 MB byte-by-byte.
        # Instead, use struct / regex over RIP-relative opcode pairs (C-accelerated inside Python's re engine!).
        sec_bytes = data[rptr:rptr + rsize]
        # Match common x64 RIP-relative prefixes: (REX? + op + ModRM with mod=00, rm=101)
        for m in _RIP_CANDIDATE_RE.finditer(sec_bytes):
            off = m.start()
            # Decode 1 instruction starting at off
            ln, _, rip_ref = _stdlib_decode_one(sec_bytes, off)
            if rip_ref is None:
                continue
            disp_off, disp = rip_ref
            insn_rva = va + off
            if insn_rva + ln + disp == target_rva:
                # Double-check with capstone if available so we never land mid-instruction
                if _HAS_CAPSTONE:
                    dec = decode_window(sec_bytes[off:off + 16], insn_rva, 16)
                    if not dec or dec[0][3] != target_rva:
                        continue
                    ln = dec[0][1]
                anchors.append((insn_rva, ln, disp_off))
                if len(anchors) >= max_anchors:
                    return anchors
    return anchors


# Fast C-engine regex matching common x86-64 RIP-relative instructions:
# - [40..4F]? + (8B|8D|89|88|8A|39|3B|85|03|2B|0B|23|33|01|29|63) + ModRM(mod=0, rm=5: 05,0D,15,1D,25,2D,35,3D)
# - (80|83|C6|C7|F6|F7|FE|FF) + ModRM(mod=0, rm=5)
# - (0F (28|29|10|11|2E|2F|B6|B7|BE|BF)) + ModRM(mod=0, rm=5)
_MODRM_RIP = rb"[\x05\x0D\x15\x1D\x25\x2D\x35\x3D]"
_RIP_CANDIDATE_RE = re.compile(
    rb"(?:[\x40-\x4F][\x8B\x8D\x89\x88\x8A\x39\x3B\x85\x03\x2B\x0B\x23\x33\x01\x29\x63]" + _MODRM_RIP
    + rb"|[\x8B\x8D\x89\x88\x8A\x39\x3B\x85\x80\x83\xC6\xC7\xFF]" + _MODRM_RIP
    + rb"|\x0F[\x10\x11\x28\x29\x2E\x2F\xB6\xB7\xBE\xBF]" + _MODRM_RIP + rb")"
)


def derive_unique_global_pattern(img: PEImage, target_rva: int) -> Optional[Tuple[int, int, int, bytes, bytes]]:
    """Derive a unique pattern around a RIP-relative anchor referencing global `target_rva`.

    Returns (offset_from_pattern_start_to_anchor, anchor_insn_len, disp_offset_in_anchor, vals, mask) or None.
    """
    anchors = find_rip_anchors_for_global(img, target_rva)
    for insn_rva, insn_len, disp_off in anchors:
        res = derive_unique_code_pattern(img, insn_rva)
        if res is not None:
            back, vals, mask = res
            return (back, insn_len, disp_off, vals, mask)
    return None


def resolve_global_from_anchor(img: PEImage, anchor_rva: int, expected_len: int, disp_off: int) -> Optional[int]:
    raw = img.read_rva(anchor_rva, max(16, expected_len))
    if len(raw) < disp_off + 4:
        return None
    insns = decode_window(raw, anchor_rva, 16)
    if insns and insns[0][3] is not None:
        return insns[0][3]
    disp = struct.unpack_from("<i", raw, disp_off)[0]
    return anchor_rva + expected_len + disp


# ---- Input parsers -------------------------------------------------------------------------------------------------------

def parse_rva_inputs(rva_args: Sequence[str], rva_file: Optional[Path]) -> List[Tuple[str, int]]:
    entries: List[Tuple[str, int]] = []

    def add_line(line: str, idx: int) -> None:
        # Strip comments
        for c in ("//", "#", ";"):
            if c in line:
                line = line.split(c, 1)[0]
        line = line.strip()
        if not line:
            return
        # Match forms: "Name = 0x1234", "Name,0x1234", "0x1234 Name", "0x1234"
        m_hex = re.search(r"0[xX][0-9a-fA-F]+|\b[0-9a-fA-F]{5,8}\b", line)
        if not m_hex:
            raise ValueError(f"Line {idx}: no hex RVA found in {line!r}")
        rva_tok = m_hex.group(0)
        rva = int(rva_tok, 16)
        rest = (line[:m_hex.start()] + " " + line[m_hex.end():]).strip(" =:,;\t")
        name = re.sub(r"\s+", "_", rest) if rest else f"RVA_{rva:X}"
        entries.append((name, rva))

    if rva_file:
        for i, ln in enumerate(rva_file.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            add_line(ln, i)
    for i, tok in enumerate(rva_args, 1):
        add_line(tok, i)
    return entries


def parse_pattern_file(path: Path) -> List[Tuple[str, str]]:
    out: List[Tuple[str, str]] = []
    for i, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        for c in ("//", "#", ";"):
            if c in line:
                line = line.split(c, 1)[0]
        line = line.strip()
        if not line:
            continue
        if "=" in line:
            name, pat = line.split("=", 1)
            out.append((name.strip(), pat.strip().strip('"')))
        elif ":" in line:
            name, pat = line.split(":", 1)
            out.append((name.strip(), pat.strip().strip('"')))
        else:
            out.append((f"Pattern_{i}", line.strip('"')))
    return out


# ---- Subcommands ---------------------------------------------------------------------------------------------------------

def cmd_match(args: argparse.Namespace) -> int:
    old_img = PEImage(Path(args.old))
    new_img = PEImage(Path(args.new))
    rvas = parse_rva_inputs(args.rva or [], Path(args.rvas) if args.rvas else None)
    if not rvas:
        print("No RVAs provided. Pass --rvas <file> or --rva 0x123456 ...", file=sys.stderr)
        return 2

    print(f"Old dump: {old_img.path.name} (TimeDateStamp=0x{old_img.timestamp:08X}, SizeOfImage=0x{old_img.size_of_image:X})")
    print(f"New dump: {new_img.path.name} (TimeDateStamp=0x{new_img.timestamp:08X}, SizeOfImage=0x{new_img.size_of_image:X})")
    print(f"Decoder : {'Capstone x86-64' if _HAS_CAPSTONE else 'built-in stdlib x86-64 (tip: pip install capstone for full disasm)'}")
    print("-" * 108)
    print(f"{'NAME':<24} {'KIND':<6} {'OLD_RVA':<11} {'NEW_RVA':<11} {'DELTA':<10} {'STATUS':<15} NOTE")
    print("-" * 108)

    results: List[Dict[str, object]] = []
    counts = {"EXACT": 0, "MOVED": 0, "BYTES_CHANGED": 0, "AMBIG": 0, "MISSING": 0, "NO_PATTERN": 0}

    for name, old_rva in rvas:
        is_code = old_img.is_exec_rva(old_rva)
        kind = "code" if is_code else "global"
        rec: Dict[str, object] = {
            "name": name,
            "kind": kind,
            "old_rva": f"0x{old_rva:X}",
            "new_rva": None,
            "delta": None,
            "status": "NO_PATTERN",
            "pattern": "",
            "pattern_offset": 0,
            "note": "",
        }
        if is_code:
            derived = derive_unique_code_pattern(old_img, old_rva)
            if derived is None:
                rec["note"] = "Could not derive unique AOB in old dump"
                counts["NO_PATTERN"] += 1
            else:
                back, vals, mask = derived
                rec["pattern"] = format_aob(vals, mask)
                rec["pattern_offset"] = back
                hits = scan_pattern(new_img, vals, mask, max_hits=5)
                if len(hits) == 1:
                    new_rva = hits[0] + back
                    delta = new_rva - old_rva
                    old_head = old_img.read_rva(old_rva, 8)
                    new_head = new_img.read_rva(new_rva, 8)
                    rec["new_rva"] = f"0x{new_rva:X}"
                    rec["delta"] = delta
                    if old_head != new_head:
                        rec["status"] = "BYTES_CHANGED"
                        rec["note"] = "Matched uniquely, but first 8 bytes at site changed — inspect hook!"
                        counts["BYTES_CHANGED"] += 1
                    elif delta == 0:
                        rec["status"] = "EXACT"
                        rec["note"] = "Unchanged"
                        counts["EXACT"] += 1
                    else:
                        rec["status"] = "MOVED"
                        rec["note"] = "Unique AOB match"
                        counts["MOVED"] += 1
                elif len(hits) > 1:
                    rec["status"] = "AMBIG"
                    rec["note"] = f"{len(hits)}+ matches in new dump: " + ", ".join(f"0x{h + back:X}" for h in hits[:3])
                    counts["AMBIG"] += 1
                else:
                    rec["status"] = "MISSING"
                    rec["note"] = "0 matches in new dump (function rewritten or offsets changed)"
                    counts["MISSING"] += 1
        else:
            anchors = find_rip_anchors_for_global(old_img, old_rva, max_anchors=20)
            if not anchors:
                rec["note"] = "No RIP-relative anchor found in old dump"
                counts["NO_PATTERN"] += 1
            else:
                matched_targets: List[Tuple[int, int, int, bytes, bytes]] = []
                first_pat: Optional[Tuple[int, bytes, bytes]] = None
                ambig_count = 0
                for insn_rva, insn_len, disp_off in anchors:
                    res = derive_unique_code_pattern(old_img, insn_rva)
                    if res is None:
                        continue
                    back, vals, mask = res
                    if first_pat is None:
                        first_pat = (back, vals, mask)
                    hits = scan_pattern(new_img, vals, mask, max_hits=3)
                    if len(hits) == 1:
                        new_anchor = hits[0] + back
                        cand = resolve_global_from_anchor(new_img, new_anchor, insn_len, disp_off)
                        if cand is not None:
                            matched_targets.append((cand, new_anchor, back, vals, mask))
                            if len(matched_targets) >= 3:
                                break
                    elif len(hits) > 1:
                        ambig_count += 1
                if matched_targets:
                    # Pick consensus target if multiple anchors matched
                    freq: Dict[int, int] = {}
                    for cand, *_ in matched_targets:
                        freq[cand] = freq.get(cand, 0) + 1
                    best_rva = max(freq, key=lambda k: freq[k])
                    chosen = next(m for m in matched_targets if m[0] == best_rva)
                    new_rva, new_anchor, back, vals, mask = chosen
                    delta = new_rva - old_rva
                    rec["new_rva"] = f"0x{new_rva:X}"
                    rec["delta"] = delta
                    rec["pattern"] = format_aob(vals, mask)
                    rec["pattern_offset"] = back
                    rec["status"] = "EXACT" if delta == 0 else "MOVED"
                    votes = freq[best_rva]
                    rec["note"] = f"Resolved via RIP anchor @ 0x{new_anchor:X} ({votes}/{len(matched_targets)} anchors agree)"
                    counts[str(rec["status"])] += 1
                elif first_pat is None:
                    rec["note"] = "No unique RIP-relative anchor found in old dump"
                    counts["NO_PATTERN"] += 1
                elif ambig_count:
                    rec["pattern"] = format_aob(first_pat[1], first_pat[2])
                    rec["pattern_offset"] = first_pat[0]
                    rec["status"] = "AMBIG"
                    rec["note"] = f"RIP anchors ambiguous in new dump"
                    counts["AMBIG"] += 1
                else:
                    rec["pattern"] = format_aob(first_pat[1], first_pat[2])
                    rec["pattern_offset"] = first_pat[0]
                    rec["status"] = "MISSING"
                    rec["note"] = f"Tested {len(anchors)} RIP anchor(s); none matched in new dump"
                    counts["MISSING"] += 1

        results.append(rec)
        new_s = str(rec["new_rva"]) if rec["new_rva"] else "-"
        delta_s = f"{int(rec['delta']):+#X}" if rec["delta"] is not None else "-"
        print(f"{name[:24]:<24} {kind:<6} {rec['old_rva']:<11} {new_s:<11} {delta_s:<10} {rec['status']:<15} {rec['note']}")

    print("-" * 108)
    print(f"Summary: {counts['EXACT']} exact, {counts['MOVED']} moved, {counts['BYTES_CHANGED']} bytes-changed, "
          f"{counts['AMBIG']} ambiguous, {counts['MISSING']} missing, {counts['NO_PATTERN']} no-pattern")

    if args.json:
        Path(args.json).write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
        print(f"Wrote JSON report: {args.json}")
    if args.csv:
        with Path(args.csv).open("w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=["name", "kind", "old_rva", "new_rva", "delta", "status", "pattern_offset", "pattern", "note"])
            w.writeheader()
            w.writerows(results)
        print(f"Wrote CSV report: {args.csv}")
    if args.header:
        lines = [
            "// Auto-generated by nioh3_address_matcher.py",
            f"// Old: {old_img.path.name} (0x{old_img.timestamp:08X}) -> New: {new_img.path.name} (0x{new_img.timestamp:08X})",
            "#pragma once",
            "#include <cstdint>",
            "",
        ]
        for r in results:
            ident = re.sub(r"[^A-Za-z0-9_]", "_", str(r["name"]))
            if r["new_rva"]:
                lines.append(f"constexpr uint32_t kRva_{ident} = {r['new_rva']};  // {r['status']} (was {r['old_rva']})")
            else:
                lines.append(f"// UNRESOLVED: {ident} (was {r['old_rva']}, {r['status']}: {r['note']})")
            if r["pattern"]:
                lines.append(f'// AOB (+{r["pattern_offset"]}): "{r["pattern"]}"')
        Path(args.header).write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(f"Wrote C++ header: {args.header}")

    return 0 if (counts["MISSING"] == 0 and counts["AMBIG"] == 0 and counts["NO_PATTERN"] == 0) else 1


def cmd_aob(args: argparse.Namespace) -> int:
    img = PEImage(Path(args.dump))
    rvas = parse_rva_inputs(args.rva or [], Path(args.rvas) if args.rvas else None)
    if not rvas:
        print("No RVAs provided. Pass --rvas <file> or --rva 0x123456 ...", file=sys.stderr)
        return 2

    out: List[Dict[str, object]] = []
    ok = 0
    for name, rva in rvas:
        if img.is_exec_rva(rva):
            res = derive_unique_code_pattern(img, rva)
            if res:
                back, vals, mask = res
                pat = format_aob(vals, mask)
                print(f"[CODE  ] {name:<24} 0x{rva:08X}  (+{back:<2d})  {pat}")
                out.append({"name": name, "kind": "code", "rva": f"0x{rva:X}", "offset": back, "pattern": pat})
                ok += 1
            else:
                print(f"[FAIL  ] {name:<24} 0x{rva:08X}  could not derive unique code pattern")
                out.append({"name": name, "kind": "code", "rva": f"0x{rva:X}", "pattern": None})
        else:
            res_g = derive_unique_global_pattern(img, rva)
            if res_g:
                back, insn_len, disp_off, vals, mask = res_g
                pat = format_aob(vals, mask)
                print(f"[GLOBAL] {name:<24} 0x{rva:08X}  (anchor +{back}, insn={insn_len}, disp@{disp_off})  {pat}")
                out.append({"name": name, "kind": "global", "rva": f"0x{rva:X}", "offset": back,
                            "insn_len": insn_len, "disp_offset": disp_off, "pattern": pat})
                ok += 1
            else:
                print(f"[FAIL  ] {name:<24} 0x{rva:08X}  no unique RIP-relative anchor found")
                out.append({"name": name, "kind": "global", "rva": f"0x{rva:X}", "pattern": None})

    if args.json:
        Path(args.json).write_text(json.dumps(out, indent=2) + "\n", encoding="utf-8")
    print(f"Derived {ok}/{len(rvas)} unique patterns.")
    return 0 if ok == len(rvas) else 1


def cmd_check(args: argparse.Namespace) -> int:
    img = PEImage(Path(args.dump))
    pats = parse_pattern_file(Path(args.patterns))
    if not pats:
        print("No patterns found in file.", file=sys.stderr)
        return 2

    bad = 0
    for name, pat in pats:
        vals, mask = parse_aob(pat)
        hits = scan_pattern(img, vals, mask, max_hits=6)
        if len(hits) == 1:
            print(f"[FOUND  ] {name:<28} 0x{hits[0]:08X}")
        elif len(hits) == 0:
            print(f"[MISSING] {name:<28} 0 matches")
            bad += 1
        else:
            print(f"[AMBIG  ] {name:<28} {len(hits)}+ matches: " + ", ".join(f"0x{h:X}" for h in hits[:4]))
            bad += 1
    print(f"Checked {len(pats)} patterns: {len(pats) - bad} unique, {bad} broken/ambiguous.")
    return 0 if bad == 0 else 1


def cmd_inspect(args: argparse.Namespace) -> int:
    old_img = PEImage(Path(args.old))
    new_img = PEImage(Path(args.new))
    old_rva = int(args.old_rva, 16)
    new_rva = int(args.new_rva, 16)
    nbytes = args.bytes

    old_insns = decode_window(old_img.read_rva(old_rva, nbytes), old_rva, nbytes)
    new_insns = decode_window(new_img.read_rva(new_rva, nbytes), new_rva, nbytes)
    print(f"Side-by-side comparison ({nbytes} bytes): OLD 0x{old_rva:X} vs NEW 0x{new_rva:X}")
    print("-" * 100)
    rows = max(len(old_insns), len(new_insns))
    for i in range(rows):
        lo = f"+{old_insns[i][0]:02X}  {old_insns[i][4]}" if i < len(old_insns) else ""
        rn = f"+{new_insns[i][0]:02X}  {new_insns[i][4]}" if i < len(new_insns) else ""
        mark = " " if (i < len(old_insns) and i < len(new_insns) and old_insns[i][4] == new_insns[i][4]) else "*"
        print(f"{mark} {lo:<46} | {rn}")
    return 0


def main(argv: Optional[Sequence[str]] = None) -> int:
    ap = argparse.ArgumentParser(description="Nioh 3 Modder Address Matcher & AOB Generator")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_m = sub.add_parser("match", help="Port RVAs (code & globals) from an old dump to a new dump")
    p_m.add_argument("--old", required=True, help="Old decrypted Nioh3.dump.exe")
    p_m.add_argument("--new", required=True, help="New decrypted Nioh3.dump.exe")
    p_m.add_argument("--rvas", help="Text file of RVAs (one per line: 'Name = 0x123456' or '0x123456')")
    p_m.add_argument("--rva", nargs="*", help="Inline hex RVA(s), e.g. --rva 0x3AA368 0x4B5A7C8")
    p_m.add_argument("--json", help="Write detailed JSON report")
    p_m.add_argument("--csv", help="Write CSV report")
    p_m.add_argument("--header", help="Write C++ constexpr header with matched RVAs & AOB comments")
    p_m.set_defaults(func=cmd_match)

    p_a = sub.add_parser("aob", help="Generate unique patch-proof AOB patterns from a single dump")
    p_a.add_argument("--dump", required=True, help="Decrypted Nioh3.dump.exe")
    p_a.add_argument("--rvas", help="Text file of RVAs")
    p_a.add_argument("--rva", nargs="*", help="Inline hex RVA(s)")
    p_a.add_argument("--json", help="Write JSON output")
    p_a.set_defaults(func=cmd_aob)

    p_c = sub.add_parser("check", help="Verify a file of AOB patterns against a new dump")
    p_c.add_argument("--dump", required=True, help="Decrypted Nioh3.dump.exe")
    p_c.add_argument("--patterns", required=True, help="Text file of 'Name = 48 89 ?? ...' patterns")
    p_c.set_defaults(func=cmd_check)

    p_i = sub.add_parser("inspect", help="Compare instructions side-by-side to spot changed struct offsets")
    p_i.add_argument("--old", required=True, help="Old dump")
    p_i.add_argument("--new", required=True, help="New dump")
    p_i.add_argument("--old-rva", required=True, help="Old hex RVA")
    p_i.add_argument("--new-rva", required=True, help="New hex RVA")
    p_i.add_argument("--bytes", type=int, default=64, help="Bytes to inspect (default 64)")
    p_i.set_defaults(func=cmd_inspect)

    args = ap.parse_args(argv)
    return int(args.func(args))


if __name__ == "__main__":
    sys.exit(main())
