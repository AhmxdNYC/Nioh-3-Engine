#!/usr/bin/env python3
"""diff_evade_snaps.py <dir with Nioh3DeflectSnap_*.bin> [plain-indices evade-indices]   (deflect_snap.h 'ds evade', 2026-12-08)
TEV2 saves 6 PLAYER dodges (P0..P5; default: P0-P2 plain dodges with nobody attacking, P3-P5 dodges timed into an attack = Perfect Evade) and 3 ENEMY dodges (E0..E2, forced by the evade hook).
Each snapshot has 4 phases: 0 = the tick before the dodge act, 1 = the tick it appeared, 2 = +50 ms, 3 = +300 ms.
Prints (A) fields that change when the PLAYER starts a dodge (phase 0 -> 1 or 2) in ALL six dodges and never at the ENEMY's forced dodge = the dodge-window fields (the deflect analogue was ctrl+0xEC0 / +0xEC4),
(B) fields that are equal inside the plain group and inside the evade group at phase 1 / 2 but differ BETWEEN the groups = the PERFECT-EVADE property, (C) the acts each snapshot went through."""
import struct, sys, os
D = sys.argv[1] if len(sys.argv) > 1 else '.'; SZ = [0xB000, 0x200, 0x1000, 0x800, 0x800, 0x1000]; RN = ['chr', 'comp', 'ctrl', 'actst', 'status', 'brain']
OFF = [sum(SZ[:i]) for i in range(6)]
plain = [int(x) for x in sys.argv[2].split(',')] if len(sys.argv) > 2 else [0, 1, 2]
evade = [int(x) for x in sys.argv[3].split(',')] if len(sys.argv) > 3 else [3, 4, 5]
def load(w, n, k):
    p = f'{D}/Nioh3DeflectSnap_{w}{n}_{k}.bin'
    if not os.path.exists(p): return None
    b = open(p, 'rb').read(); hdr = struct.unpack_from('<6I2I', b, 0); p0 = 32
    for r in range(6): p0 += 12
    return dict(act=hdr[6], mo=hdr[7], data=b[p0:])
S = {(w, n, k): load(w, n, k) for w in 'PE' for n in range(6) for k in range(4)}
S = {k: v for k, v in S.items() if v}
def dw(s, r, o): return struct.unpack_from('<I', s['data'], OFF[r] + o)[0]
print('(C) acts per snapshot (phase 0..3):')
for w in 'PE':
    for n in range(6):
        row = [S.get((w, n, k)) for k in range(4)]
        if any(row): print(f' {w}{n}:', ' '.join(('0x%X/%d' % (s['act'], s['mo'])) if s else '-' for s in row))
P = [n for n in plain + evade if all((('P', n, k) in S) for k in range(4))]
Pp = [n for n in plain if n in P]; Pe = [n for n in evade if n in P]
E = [n for n in range(3) if all((('E', n, k) in S) for k in range(4))]
resA = []; resB = []
for r in range(6):
    for o in range(0, SZ[r], 4):
        v = lambda w, n, k: dw(S[(w, n, k)], r, o)
        if any(v('P', n, k) == 0xCDCDCDCD for n in P for k in range(4)): continue
        if P and all(v('P', n, 0) != v('P', n, 1) or v('P', n, 0) != v('P', n, 2) for n in P) and not any(v('E', n, 0) != v('E', n, 1) or v('E', n, 0) != v('E', n, 2) for n in E):
            resA.append((r, o))
        if Pp and Pe:
            for k in (1, 2):
                a = {v('P', n, k) for n in Pp}; b = {v('P', n, k) for n in Pe}
                if len(a) == 1 and len(b) == 1 and a != b: resB.append((r, o, k, a.pop(), b.pop())); break
print(f'(A) {len(resA)} fields change at a player dodge in every dodge and never on the enemy forced dodge:')
for r, o in resA[:200]: print(f' {RN[r]:6} +0x{o:04X}  ' + ' | '.join(' '.join('%08X' % dw(S[("P", n, k)], r, o) for k in range(4)) for n in P))
print(f'(B) {len(resB)} fields equal within plain / within evade but different between them:')
for r, o, k, a, b in resB[:200]: print(f' {RN[r]:6} +0x{o:04X}  phase {k}: plain {a:08X}  evade {b:08X}')
