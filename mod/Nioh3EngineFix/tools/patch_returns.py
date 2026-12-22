"""patch_returns.py - may these bytes be replaced while other threads run? The rule for calls inside a patch.

A patch is written while every other thread is stopped outside the replaced bytes. But a thread can stand inside a function that
the OLD bytes called: it comes back later, to the address after that call. If that address lies inside the replaced bytes, the new
bytes must be the same as the old ones from there on. Otherwise the thread runs something else, or lands in the middle of an
instruction and the game crashes (RWb, 1.7.2 to 2.0.28). gen_header.py refuses such a patch. The way out: replace fewer bytes
(one instruction that jumps to a cave) and leave the call where it is.

stdlib only: a length decoder for the 64-bit code the game has. An instruction it does not know is an error, never a guess.
"""

PREFIXES = {0x66, 0x67, 0xF0, 0xF2, 0xF3, 0x2E, 0x36, 0x3E, 0x26, 0x64, 0x65}
NO_OPERAND = (set(range(0x50, 0x60)) | set(range(0x90, 0xA0)) - {0x9A} | set(range(0xA4, 0xA8)) | set(range(0xAA, 0xB0))
              | {0x6C, 0x6D, 0x6E, 0x6F, 0xC3, 0xC9, 0xCB, 0xCC, 0xCF, 0xF4, 0xF5} | set(range(0xF8, 0xFE)))
IMM8 = set(range(0x70, 0x80)) | set(range(0xB0, 0xB8)) | {0x6A, 0xA8, 0xCD, 0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xEB}
MODRM = {0x63} | set(range(0x84, 0x90)) | {0xD0, 0xD1, 0xD2, 0xD3} | set(range(0xD8, 0xE0)) | {0xFE, 0xFF}
MODRM_IMM8 = {0x6B, 0x80, 0x83, 0xC0, 0xC1, 0xC6}
MODRM_IMM32 = {0x69, 0x81, 0xC7}
NO_OPERAND_0F = {0x05, 0x06, 0x08, 0x09, 0x0B, 0x30, 0x31, 0x32, 0x33, 0x77, 0xA0, 0xA1, 0xA2, 0xA8, 0xA9} | set(range(0xC8, 0xD0))
MODRM_IMM8_0F = {0x70, 0x71, 0x72, 0x73, 0xA4, 0xAC, 0xBA, 0xC2, 0xC4, 0xC5, 0xC6}
MODRM_0F = (set(range(0x10, 0x18)) | {0x0D} | set(range(0x18, 0x20)) | set(range(0x28, 0x30)) | set(range(0x40, 0x70)) | set(range(0x74, 0x77))
            | {0x7C, 0x7D, 0x7E, 0x7F} | set(range(0x90, 0xA0)) | {0xA3, 0xA5, 0xAB, 0xAD, 0xAE, 0xAF} | set(range(0xB0, 0xC2)) - {0xBA}
            | {0xC3, 0xC7} | set(range(0xD0, 0x100)) - {0xFF})


class Unknown(Exception):
    pass


def modrm(b, i):
    """length of modrm + SIB + displacement at i"""
    mod, rm = b[i] >> 6, b[i] & 7
    n = 1
    if mod != 3 and rm == 4:
        n += 1
        if mod == 0 and b[i + 1] & 7 == 5:
            n += 4
    if mod == 1:
        n += 1
    elif mod == 2 or (mod == 0 and rm == 5):
        n += 4
    return n


def decode(b, i=0):
    """(length, is it a call) of the instruction at b[i]; IndexError when b ends inside it"""
    s, wide, op16 = i, False, False
    while b[i] in PREFIXES:
        op16 |= b[i] == 0x66
        i += 1
    if b[i] in (0xC4, 0xC5, 0x62):  # VEX / EVEX
        kind = b[i]
        table = 1 if kind == 0xC5 else b[i + 1] & (7 if kind == 0x62 else 0x1F)
        i += {0xC5: 2, 0xC4: 3, 0x62: 4}[kind]
        op = b[i]
        i += 1
        if table == 1 and op == 0x77:
            return i - s, False
        if table not in (1, 2, 3):
            raise Unknown("VEX table %d" % table)
        i += modrm(b, i) + (1 if table == 3 or (table == 1 and op in MODRM_IMM8_0F) else 0)
        return i - s, False
    if 0x40 <= b[i] <= 0x4F:
        wide = bool(b[i] & 8)
        i += 1
    immz = 2 if op16 and not wide else 4
    op = b[i]
    i += 1
    if op == 0x0F:
        op = b[i]
        i += 1
        if op in (0x38, 0x3A):
            i += 1
            i += modrm(b, i) + (op == 0x3A)
        elif 0x80 <= op <= 0x8F:
            i += 4
        elif op in MODRM_IMM8_0F:
            i += modrm(b, i) + 1
        elif op in MODRM_0F:
            i += modrm(b, i)
        elif op not in NO_OPERAND_0F:
            raise Unknown("0F %02X" % op)
        return i - s, False
    if op < 0x40 and op & 7 < 6:
        i += modrm(b, i) if op & 7 < 4 else 1 if op & 7 == 4 else immz
    elif op in NO_OPERAND:
        pass
    elif op in IMM8:
        i += 1
    elif op in MODRM:
        reg = b[i] >> 3 & 7
        i += modrm(b, i)
        return i - s, op == 0xFF and reg in (2, 3)
    elif op in MODRM_IMM8:
        i += modrm(b, i) + 1
    elif op in MODRM_IMM32:
        i += modrm(b, i) + immz
    elif op in (0xF6, 0xF7):
        reg = b[i] >> 3 & 7
        i += modrm(b, i) + ((1 if op == 0xF6 else immz) if reg < 2 else 0)
    elif op in (0xE8, 0xE9):
        i += 4
        return i - s, op == 0xE8
    elif op in (0x68, 0xA9):
        i += immz
    elif 0xB8 <= op <= 0xBF:
        i += 8 if wide else immz
    elif 0xA0 <= op <= 0xA3:
        i += 8
    elif op in (0xC2, 0xCA):
        i += 2
    elif op == 0xC8:
        i += 3
    else:
        raise Unknown("%02X" % op)
    return i - s, False


def returns_inside(old):
    """offsets inside `old` (code that starts on an instruction) that a call in it returns to"""
    out, i = [], 0
    while i < len(old):
        try:
            n, call = decode(old + b"\0" * 16, i)  # the last instruction may reach past the replaced bytes
        except Unknown as e:
            raise Unknown("%s at +%X of %s" % (e, i, old.hex(" ").upper()))
        i += n
        if call and i < len(old):
            out.append(i)
    return out


def problem(old, new):
    """why `new` must not replace `old` in place, or None. new = None: the bytes are only known at run time."""
    if len(old) < 2:
        return None
    for at in returns_inside(old):
        if new is None or list(new[at:]) != list(old[at:]):
            return ("the old bytes call a function that returns to +%X, inside the %d replaced bytes, and the new bytes are not the same from "
                    "there: a thread in that function would come back into the wrong code" % (at, len(old)))
    return None


def new_bytes(site):
    """what a patches.json site writes, None in the place of an address known only at run time; None = never written"""
    kind, old = site["kind"], bytes.fromhex(site["orig"].replace(" ", "")) if "orig" in site else b""
    if kind in ("check", "vptr"):
        return None
    if kind == "bytes":
        return list(bytes.fromhex(site["new"].replace(" ", "")))
    if kind == "call":
        at = int(site.get("call_at", 0))
        head = [0x90] * at + [0xE8] + [None] * 4
    elif kind == "jmp":
        head = [0xE9] + [None] * 4
    elif kind == "ripload":
        head = list(bytes.fromhex(site["opcode"].replace(" ", ""))) + [None] * 4
    else:
        raise ValueError("%s: unknown kind %s" % (site["id"], kind))
    return head + [0x90] * (len(old) - len(head))


def check_sites(sites):
    """one line per patches.json site that breaks the rule"""
    out = []
    for s in sites:
        new = new_bytes(s)
        if new is None:
            continue
        why = problem(bytes.fromhex(s["orig"].replace(" ", "")), new)
        if why:
            out.append("%s: %s" % (s["id"], why))
    return out
