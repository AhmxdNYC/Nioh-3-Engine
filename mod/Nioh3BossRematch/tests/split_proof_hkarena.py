"""Token identity proof for the #161755 BR split (HkArena, FightAgainDirect, Pump).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Helper alias lines (prelude) must be global aliases found
verbatim in the base caller; a caller alias dropped as unused must be declared once in base, moved into a prelude, and unused now. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_hkarena.py <repo> fdd9d840 HEAD [--mutate]  (base = claim commit fdd9d840)"""
import re, subprocess, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
SPEC = [{'name': 'HkArena',
  'file': 'mod/Nioh3BossRematch/src/rematch.cpp',
  'sig': 'void HkArena(uint64_t, uint64_t, uint64_t, uint64_t, const uint64_t*) {',
  'locals': ['p',
             'cur',
             'curOk',
             'beforeLoad',
             'ok',
             'src',
             'g',
             'ms',
             'mis',
             'rp',
             'pl',
             'fr',
             'ids',
             'k',
             'st',
             'line',
             'n',
             'path',
             'fresh',
             'h',
             'w'],
  'helpers': [{'name': 'HkArenaMission',
               'kind': 'stmt',
               'anchor': 'if (Rd(G_MS, g) && g && Rd(g + 8, ms) && ms) {\n        Rd(ms + 0x28, mis);',
               'params': 'uint64_t& g, uint64_t& ms, uint32_t& mis, uint32_t& rp',
               'args': ['g', 'ms', 'mis', 'rp']},
              {'name': 'HkArenaIds',
               'kind': 'stmt',
               'anchor': 'for (const char* q = pl; *q && k + 12 < sizeof(ids);) {',
               'params': 'const char (&pl)[256], char (&ids)[256], size_t& k',
               'args': ['pl', 'ids', 'k']},
              {'name': 'HkArenaHeader',
               'kind': 'stmt',
               'anchor': 'if (fresh) {\n        static const char kHdr[]',
               'params': 'bool fresh, HANDLE h, DWORD& w',
               'args': ['fresh', 'h', 'w']}]}]
_a = [a for a in sys.argv[1:4] if not a.startswith('--')]  # #163859: no arguments = the recorded claim + split commits
REPO, BASE, HEAD = _a if len(_a) == 3 else (__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)), '..', '..', '..'), 'fdd9d840', 'fb9adc52e')
MUT = '--mutate' in sys.argv
ONLY = [a for a in sys.argv[4:] if not a.startswith('--')]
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
MUTS = {'HkArena': ('k + 12 < sizeof(ids)', 'k + 13 < sizeof(ids)'),
        'FightAgainDirect': ('b11 == 0xC0;', 'b11 == 0xC1;'),
        'Pump': ('++next.sessionGeneration;', '--next.sessionGeneration;')}
ok = True
for P in sorted({fn['file'] for fn in SPEC if not ONLY or fn['name'] in ONLY}):
    o, n = show(BASE, P), show(HEAD, P)
    for fn in SPEC:
        if fn['file'] != P or (ONLY and fn['name'] not in ONLY): continue
        if MUT and n.count(MUTS[fn['name']][0]) == 1: n = n.replace(*MUTS[fn['name']]); print('mutated', fn['name'])
        t = func(n, fn['sig'])
        for h in reversed(fn['helpers']):
            hsig = f"static {'bool' if h['kind'] in ('spanret', 'blockret') else 'void'} {h['name']}({h['params']}) {{"
            hf = func(n, hsig); hb = body(hf)
            pre = h.get('prelude', [])
            if pre:  # each alias line: `auto& X = g_sealEndSt.X;` / `auto& X = tl.X;`-free global path, verbatim in the caller (HEAD and base)
                ptxt = '\n' + ''.join('    ' + l + '\n' for l in pre)
                if not hb.startswith(ptxt): print(f"{h['name']}: prelude not at helper start"); ok = False
                hb = '\n' + hb[len(ptxt):]
                for l in pre:
                    m = re.fullmatch(r'auto& (\w+) = (g_\w+\.\1|\w+);', l)
                    if not m or m.group(2) in fn['locals']: print(f"{h['name']}: prelude line not a global alias: {l}"); ok = False
                    if l not in func(o, fn['sig']): print(f"{h['name']}: prelude line not in the base caller: {l}"); ok = False
            pn = [re.findall(r'\w+', re.sub(r'\)?\s*(\[\d*\])*\s*$', '', p))[-1] for p in re.split(r',(?![^<]*>)', h['params'])] if h['params'] else []  # top-level commas only
            if pn != h['args']: print(f"{h['name']}: params {pn} != args {h['args']}"); ok = False
            declared = set(re.findall(r'\b(?:int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|ULONGLONG|WORD|BYTE|DWORD|FbState|FbUserSt)\s*[&*]?\s*(\w+)', hb))
            declared |= set(re.findall(r',\s*(\w+)\s*(?:[=;,\[])', hb))
            tk = toks(hb); used = {x for i, x in enumerate(tk) if not (i and tk[i - 1] in ('.', '->'))} & set(fn['locals'])  # member names are not locals
            bad = used - set(pn) - declared - {re.findall(r'\w+', l)[1] for l in pre}
            if bad: print(f"{h['name']}: uses caller locals not passed: {sorted(bad)}"); ok = False
            glue = f"{h['name']}({', '.join(h['args'])});"
            if h['kind'] == 'spanret':  # undo: drop the trailing `return false;`, return true -> return
                glue = 'if (' + glue[:-1] + ') return;'
                b = hb.rstrip(); assert b.endswith('return false;'); hb = b[:-len('return false;')].replace('return true;', 'return;')
            if h['kind'] == 'blockret':  # undo: drop the trailing `return false;`, return true -> return RV
                glue = 'if (' + glue[:-1] + ') return ' + h['retval'] + ';'
                b = hb.rstrip(); assert b.endswith('return false;'); hb = b[:-len('return false;')].replace('return true;', 'return ' + h['retval'] + ';')
            assert t.count(glue) == 1, glue
            t = t.replace(glue, hb)
        base_fn = func(o, fn['sig'])
        for x in fn.get('drop', []):  # dropped caller alias: declared once in base, re-declared verbatim in a helper prelude, unused by the caller now
            decl = re.findall(r'auto& ' + x + r' = [\w.]+;', base_fn)
            if len(decl) != 1 or not any(decl[0] in h.get('prelude', []) for h in fn['helpers']): print(f"drop {x}: not moved into a helper prelude"); ok = False; continue
            ht = toks(func(n, fn['sig']))
            if any(v == x and not (i and ht[i - 1] in ('.', '->')) for i, v in enumerate(ht)): print(f"drop {x}: still used by the caller"); ok = False
            base_fn = base_fn.replace(decl[0], '', 1)
        ok &= cmp(fn['name'], base_fn, t)
        hdr = f"// {fn['name']} helpers (split #161755)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED'); sys.exit(0 if ok else 1)
