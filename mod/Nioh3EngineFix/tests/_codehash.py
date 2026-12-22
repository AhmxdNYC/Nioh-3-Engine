"""_codehash.py - the codehash::Region constants of the sources (mod/shared/codehash_calc.h), read and hashed the way the mod does it."""
import re

REGION = re.compile(r"\bRegion\s+(\w+)\s*=\s*\{\s*(\w+)\s*,\s*(\w+)\s*,\s*(0x[0-9A-Fa-f]+)\s*(?:,\s*\{([^{}]*)\})?\s*\}\s*;")
CONST = re.compile(r"\b(k\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)\b")


def regions(text):
    """[(name, rva, length, hash, [offsets of the distances])] of one C++ source"""
    known = {k: int(v, 0) for k, v in CONST.findall(text)}

    def num(x):
        return known[x] if x in known else int(x, 0)
    return [(n, num(rva), num(ln), int(h, 0), [int(x, 0) for x in (mv or "").replace(",", " ").split()]) for n, rva, ln, h, mv in REGION.findall(text)]


def code_hash(code, moves):
    b = bytearray(code)
    for o in moves:
        b[o:o + 4] = bytes(4)
    h = 0x811C9DC5
    for x in b:
        h = ((h ^ x) * 0x01000193) & 0xFFFFFFFF
    return h
