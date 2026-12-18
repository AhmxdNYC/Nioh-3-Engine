r"""split_proof_164681.py - offline token-identity proof for the ally/0 #164681 BR split, RE-CUT after pc2 real cl #164820 (1 function):
bosslog.cpp FastSummonTraceTick 53 -> 45: local struct Tr hoisted verbatim to file scope (unique in the TU) + FstGoneLog (gone-from-list log + reset),
  FstDataDump (one-time data dump log), FstColliderMsg (collider opens/closes Log; Tr by const&, cnt by const array reference).
Every helper static __forceinline; nothing reordered. clang /O2 whole-TU SAME CODE. pc2 cl 14.44 (#164820): FastSummonTraceTick body SAME,
FkSlot0Tick SAME, only Tr symbol renames (ctor local -> file scope, pool atexit name).
Released after #164820 (real cl changed code): SealEndPoolScan (SepCountHit, frame +0x20) and UiFillRowNavTools (Ur* helpers, IdleHoldStatus inliner flip).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Helper alias lines (prelude) must be global aliases found
verbatim in the base caller; a caller alias dropped as unused must be declared once in base, moved into a prelude, and unused now. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_164681.py [repo base head] [Fn...] [--mutate]   (default: this checkout, d830a9bd2, aeafd5c12)"""
import re, subprocess, sys, os
BR='mod/Nioh3BossRematch/src/'
_SEP_LOCALS=['tl','now','poolOk','bindWindow','spawnWindow','atkOnly','i','o','excluded','own','viaChain','raw8','res','mine',
 'n','body','raw','masked','direct','helper','fresh','current','actorRaw','freshActors','actorHit','actorBodyHit','actorFired','actorFiredLive','openObjs','fd','canHit','k']
SPEC=[
 {'name':'FastSummonTraceTick','file':BR+'bosslog.cpp','sig':'void FastSummonTraceTick() {',
  'hoist':'struct Tr { uint64_t chr = 0; double t0 = 0, segT = 0, last = 0; SieSample s; bool have = false, dumped = false; int open = 0, segs = 0, lines = 0; };',
  'hoist_after':'if (g_fastTrace.load(std::memory_order_relaxed) <= 0) return;',
  'locals':['c','n','now','press','core','chrs','i','a','x','quiet','old','anyOld','cnt','pool','ms','age','d','h','s','change'],
  'helpers':[
   {'name':'FstGoneLog','kind':'stmt','anchor':'if (x.chr && x.chr != a) {','params':'Tr& x, const uint64_t a, const uint32_t core, const double now','args':['x','a','core','now']},
   {'name':'FstDataDump','kind':'block','anchor':'if (!x.dumped) {','params':'Tr& x, const uint32_t core, const int age, const int ms','args':['x','core','age','ms']},
   {'name':'FstColliderMsg','kind':'span','anchor':'Log("FastSummon trace core %X chr %llX +%d ms collider','end':'cnt[i] > 0 ? "opens" : "closes", cnt[i], s.act, s.mot, s.f, now);',
    'params':'const Tr& x, const int (&cnt)[kFastMax], const int i, const SieSample& s, const uint32_t core, const int ms, const double now','args':['x','cnt','i','s','core','ms','now']}]},
]
MUTS={'FastSummonTraceTick':('"FastSummon trace core %X chr %llX data (%d ms old, +%d ms): %s -> %d"','"FastSummon trace core %X chr %llX data (%d ms old, +%d ms): %s => %d"'),
      'SealEndPoolScan':('"SealHitChain core %X +%.3f collider %llX owner %llX -> %s %llX (projectile/effect counted)"','"SealHitChain core %X +%.3f collider %llX owner %llX => %s %llX (projectile/effect counted)"'),
      'UiFillRowNavTools':('"%s Repeating move: none   A on a move starts a repeat"','"%s Repeating move: none   B on a move starts a repeat"')}
ARGS = [a for a in sys.argv[1:] if not a.startswith('--')]
if len(ARGS) >= 3: REPO, BASE, HEAD = ARGS[:3]; ARGS = ARGS[3:]
else: REPO, BASE, HEAD = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'), 'd830a9bd2', 'aeafd5c12'  # split commit pinned (#182675: HEAD moves with every later commit; the proof is about this split)
MUT = '--mutate' in sys.argv
ONLY = ARGS
def show(rev, P): return subprocess.run(['git', '-C', REPO, 'show', f'{rev}:{P}'], capture_output=True, text=True, check=True).stdout
def strip(s): return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', ' ', s, flags=re.S))
TOK = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||::|[-+*/%&|^]=|#\w+|\S')
def toks(s): return TOK.findall(strip(s))
def func(t, sig):
    assert t.count(sig) == 1, sig
    i = t.index(sig); j = t.index('{', i); d = 0
    for k in range(j, len(t)):
        d += {'{': 1, '}': -1}.get(t[k], 0)
        if d == 0: return t[i:k + 1]
def body(f): return f[f.index('{') + 1:f.rindex('}')]
def cmp(name, a, b):
    a, b = toks(a), toks(b)
    if a == b: print(f'{name}: IDENTICAL ({len(a)} tokens)'); return True
    n = next(i for i in range(min(len(a), len(b)) + 1) if i >= min(len(a), len(b)) or a[i] != b[i])
    print(f'{name}: DIFF at token {n}\n old: {" ".join(a[n-8:n+12])}\n new: {" ".join(b[n-8:n+12])}'); return False
ok = True
for P in sorted({fn['file'] for fn in SPEC if not ONLY or fn['name'] in ONLY}):
    o, n = show(BASE, P), show(HEAD, P)
    for fn in SPEC:
        if fn['file'] != P or (ONLY and fn['name'] not in ONLY): continue
        if MUT and n.count(MUTS[fn['name']][0]) == 1: n = n.replace(*MUTS[fn['name']]); print('mutated', fn['name'])
        t = func(n, fn['sig'])
        for h in reversed(fn['helpers']):
            hsig = f"static __forceinline {h['type'] if h['kind'] == 'retcall' else 'bool' if h['kind'] in ('spanret', 'blockret', 'chain', 'chaintail', 'chainhead') else 'void'} {h['name']}({h['params']}) {{"
            hf = func(n, hsig); hb = body(hf)
            pre = h.get('prelude', [])
            if pre:  # each alias line: `auto& X = g_sealEndSt.X;` / `auto& X = tl.X;`-free global path, verbatim in the caller (HEAD and base)
                ptxt = '\n' + ''.join('    ' + l + '\n' for l in pre)
                if not hb.startswith(ptxt): print(f"{h['name']}: prelude not at helper start"); ok = False
                hb = '\n' + hb[len(ptxt):]
                for l in pre:
                    m = re.fullmatch(r'auto& (\w+) = (g_\w+\.\1|\w+|(\w+)\.\1);', l)  # #164681: or a member alias of a helper PARAM struct (tl.X)
                    hp = [re.findall(r'\w+', re.sub(r'\)?\s*(\[[^]]*\])*\s*$', '', q))[-1] for q in re.split(r',(?![^<]*>)', h['params'])]
                    if not m or m.group(2) in fn['locals'] or (m.group(3) and not m.group(3).startswith('g_') and m.group(3) not in hp): print(f"{h['name']}: prelude line not a global alias: {l}"); ok = False
                    if l not in func(o, fn['sig']): print(f"{h['name']}: prelude line not in the base caller: {l}"); ok = False
            pn = [re.findall(r'\w+', re.sub(r'\)?\s*(\[[^]]*\])*\s*$', '', p))[-1] for p in re.split(r',(?![^<]*>)', h['params'])] if h['params'] else []  # top-level commas only
            if pn != h['args']: print(f"{h['name']}: params {pn} != args {h['args']}"); ok = False
            declared = set(re.findall(r'\b(?:int\d+_t|int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|ULONGLONG|WORD|BYTE|DWORD|int\d+_t|void|Row|FbState|FbUserSt|Pat|SdhHitObjDiag|N3Move)\s*[&*]?\s*(\w+)', hb))
            declared |= set(re.findall(r',\s*(\w+)\s*(?:[=;,\[])', hb))
            tk = toks(hb); used = {x for i, x in enumerate(tk) if not (i and tk[i - 1] in ('.', '->'))} & set(fn['locals'])  # member names are not locals
            bad = used - set(pn) - declared - {re.findall(r'\w+', l)[1] for l in pre}
            if bad: print(f"{h['name']}: uses caller locals not passed: {sorted(bad)}"); ok = False
            glue = f"{h['name']}({', '.join(h['args'])});"
            if h['kind'] in ('spanret', 'chain'):  # undo: drop the trailing `return false;`, return true -> return
                glue = 'if (' + glue[:-1] + ') return;'
                b = hb.rstrip(); assert b.endswith('return false;'); hb = b[:-len('return false;')].replace('return true;', 'return;')
            if h['kind'] == 'blockret':  # undo: drop the trailing `return false;`, return true -> return RV
                glue = 'if (' + glue[:-1] + ') return ' + h['retval'] + ';'
                b = hb.rstrip(); assert b.endswith('return false;'); hb = b[:-len('return false;')].replace('return true;', 'return ' + h['retval'] + ';')
            if h['kind'] == 'chaintail':  # #162643 undo: `return H(args);` -> the chain tail minus the helper's trailing `return true;`
                glue = 'return ' + glue
                b = hb.rstrip(); assert b.endswith('\n    return true;'); hb = b[:-len('return true;')].lstrip(); assert hb.startswith('if (')
                if len(re.findall(r'\breturn\b', re.sub(r'"(?:\\.|[^"\\])*"', '""', strip(hb)))) != 1: print(f"{h['name']}: tail has returns other than `else return false;`"); ok = False
            if h['kind'] == 'chainhead':  # #162669 undo: `if (H(args)) return true;\n    if (` -> the chain head + ` else if (`
                glue = 'if (' + glue[:-1] + ') return true;\n    if ('
                b = hb.rstrip(); tail = ' else return false;\n    return true;'; assert b.endswith(tail); hb = b[:-len(tail)].lstrip() + ' else if ('
                if re.search(r'\breturn\b', re.sub(r'"(?:\\.|[^"\\])*"', '""', strip(hb))): print(f"{h['name']}: head has a return"); ok = False
            if h['kind'] == 'retcall':  # undo: `return H(args);` -> the helper body (its last statement returns)
                glue = 'return ' + glue
                last = strip(hb).rstrip().split('\n')[-1]
                sw = re.fullmatch(r'\s*switch \([^\n]*\) \{.*\n    \}\s*', strip(hb), re.S) and re.search(r'\n\s*default: return\b', hb)  # #162643: a switch whose every case returns (-Wreturn-type checks it)
                if not re.match(r'    return\b', last) and not sw: print(f"{h['name']}: last top-level statement is not a return: {last!r}"); ok = False
                if not re.sub(r'^static (inline )?', '', fn['sig']).startswith(h['type'] + ' '): print(f"{h['name']}: type {h['type']} != caller's"); ok = False
            assert t.count(glue) == 1, glue
            t = t.replace(glue, hb)
        if fn.get('hoist'):  # #164681 undo: the hoisted struct goes back right after hoist_after; it must sit in the helper header block
            hdr0 = f"// {fn['name']} helpers (split #164681)\n" + fn['hoist'] + '\n'
            if n.count(hdr0) != 1: print(f"{fn['name']}: hoisted struct not first in the helper header"); ok = False
            assert t.count(fn['hoist_after']) == 1; t = t.replace(fn['hoist_after'], fn['hoist_after'] + '\n    ' + fn['hoist'], 1)
        base_fn = func(o, fn['sig'])
        for x in fn.get('drop', []):  # dropped caller alias: declared once in base, re-declared verbatim in a helper prelude, unused by the caller now
            decl = re.findall(r'auto& ' + x + r' = [\w.]+;', base_fn)
            if len(decl) != 1 or not any(decl[0] in h.get('prelude', []) for h in fn['helpers']): print(f"drop {x}: not moved into a helper prelude"); ok = False; continue
            ht = toks(func(n, fn['sig']))
            if any(v == x and not (i and ht[i - 1] in ('.', '->')) for i, v in enumerate(ht)): print(f"drop {x}: still used by the caller"); ok = False
            base_fn = base_fn.replace(decl[0], '', 1)
        ok &= cmp(fn['name'], base_fn, t)
        hdr = f"// {fn['name']} helpers (split #164681)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
if MUT: sys.exit(0 if ok else 1)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'shared'))
from split_bind import gated_exit  # noqa: E402  binding gate + MSVC codegen gate (build.bat flags)
gated_exit(0 if ok else 1, BASE, HEAD, ['mod/Nioh3BossRematch/src'], cwd=REPO)
