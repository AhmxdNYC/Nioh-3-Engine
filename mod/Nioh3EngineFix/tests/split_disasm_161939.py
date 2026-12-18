"""split_disasm_161939.py DIR - #162004 check: no out-of-line helper call left in the split functions.
DIR = build/split161939 after tests/split_proof_161939.py (it compiles obj_base/obj_new with build.bat's /O2 flags), with
'dumpbin /disasm' of obj_base|obj_new gpuopt.obj, dllmain.obj, extraperf.obj written to base.asm/new.asm, base_dm.asm/new_dm.asm,
base_ep.asm/new_ep.asm. Per function (RewriteBarriers, CensusAttempt, ApplyS) prints instruction and call counts base vs split
and every call to a split helper (Rbw*, Census*, Aps*). Ends "NO HELPER CALLS"."""
import re, sys
from collections import Counter
D = sys.argv[1]

def funcs(path):
    out, cur = {}, None
    for l in open(path, encoding='utf-8', errors='replace'):
        if re.match(r'^\?\S+ \(', l):
            cur = l.split(' (')[0]; out[cur] = []
        elif cur and re.match(r'^\s+[0-9A-F]{16}:', l):
            out[cur].append(l.rstrip())
    return out

def norm(i):  # mnemonic + operands, address and bytes dropped, local label offsets masked
    m = re.match(r'^\s+[0-9A-F]{16}: (?:[0-9A-F]{2} )+\s*(.*)$', i)
    s = m.group(1) if m else i
    return re.sub(r'\b[0-9A-F]{16}h\b', 'ADDR', re.sub(r'\s+', ' ', s).strip())

ok = True
for pair, name in [(('base.asm', 'new.asm'), 'RewriteBarriers@'), (('base_dm.asm', 'new_dm.asm'), 'CensusAttempt@'),
                   (('base_ep.asm', 'new_ep.asm'), 'ApplyS@')]:
    res = []
    for f in pair:
        fs = funcs(D + '/' + f)
        k = [x for x in fs if x.startswith('?' + name)]
        assert len(k) == 1, (f, k)
        ins = fs[k[0]]
        calls = Counter(re.sub(r'A0x[0-9a-f]{8}', 'A0x#', re.sub(r'.*call\s+', '', i)) for i in ins if re.search(r'\scall\s', i))
        res.append((len(ins), calls, [norm(i) for i in ins]))
    (nb, cb, ib), (nn, cn, inn) = res
    helper = [c for c in cn if re.match(r'\?(Census[A-Z]|Rbw|Aps[A-Z])', c)]
    print(f'{name[:-1]}: instrs base {nb} split {nn}; calls base {sum(cb.values())} split {sum(cn.values())}; '
          f'helper calls in split: {len(helper)} {helper}; call multiset equal: {cb == cn}; instr stream equal: {ib == inn}')
    if cb != cn:
        print('   only base :', dict(cb - cn)); print('   only split:', dict(cn - cb))
    ok &= not helper
print('NO HELPER CALLS' if ok else 'HELPER CALLS PRESENT')
