"""Token identity proof for the #162011 BR split (SctChange, ExecEmaki, ExecDirect; cx-ops).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Kinds: stmt (void helper, `H(args);`),
spanret (`if (H(args)) return;`, helper ends `return false;`), tail (`return H(args);` replaces a whole `{ ... }` block
whose last statement is a return, same return type). Also: every call passes exactly the helper's parameter names, and
no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_cxops162011.py <repo> 95a097de HEAD [--mutate]  (base = claim commit 95a097de)"""
if __name__ == "__main__":  # #163859: split recut in #163153, so this proof is its recut check (no arguments needed)
    import os as _o, sys as _s
    _s.path.insert(0, _o.path.join(_o.path.dirname(_o.path.abspath(__file__)), "..", "..", "shared"))
    from split_recut import proof_recut_auto as _pra
    _rc = _pra(__file__, "Nioh3BossRematch")
    if _rc is not None:
        _s.exit(_rc)
import re, subprocess, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
SPEC = [{'name': 'SctChange',
  'file': 'mod/Nioh3BossRematch/src/soul_cores/soul_core_tuning_menu.h',
  'sig': 'bool SctChange(int item, int dir) {',
  'locals': ['item', 'dir', 'id', 'd', 'cur', 'want', 'v', 'up', 'w', 'live', 't', 'bt'],
  'helpers': [{'name': 'SctCoreChange', 'kind': 'tail', 'params': 'int item, int dir', 'args': ['item', 'dir']},
              {'name': 'SctFormsChange', 'kind': 'tail', 'params': 'int dir', 'args': ['dir']}]},
 {'name': 'ExecDirect',
  'file': 'mod/Nioh3BossRematch/src/rematch.cpp',
  'sig': 'void ExecDirect(int row, const Snap& s, ULONGLONG t, bool fight, bool warp) {',
  'locals': ['row',
             's',
             't',
             'fight',
             'warp',
             'arenaOnly',
             'r',
             'entryAdmission',
             'why',
             'start',
             'ao',
             'swap',
             'g',
             'ms',
             'slot',
             'before',
             'after',
             'freeSlot',
             'i',
             'm',
             'callResult',
             'q',
             'qid',
             'mode',
             'rd',
             'hb'],
  'helpers': [{'name': 'ExecDirectSwap',
               'kind': 'spanret',
               'params': 'const Snap& s, ULONGLONG t, bool fight, bool warp, const Row& r',
               'args': ['s', 't', 'fight', 'warp', 'r']},
              {'name': 'ExecDirectFreeSlot',
               'kind': 'stmt',
               'params': 'const uint8_t (&before)[3 * 0x58], int& freeSlot',
               'args': ['before', 'freeSlot']},
              {'name': 'ExecDirectLogCall',
               'kind': 'stmt',
               'params': 'const Row& r, bool fight, uint8_t slot, uint32_t start, int freeSlot',
               'args': ['r', 'fight', 'slot', 'start', 'freeSlot']},
              {'name': 'ExecDirectStarted',
               'kind': 'stmt',
               'params': 'int row, const Snap& s, ULONGLONG t, bool fight, bool warp, bool arenaOnly, const Row& r, uint32_t start,\n'
                         '                              uint8_t slot, int freeSlot, const uint8_t* q, TrainingEntryAdmission& entryAdmission',
               'args': ['row', 's', 't', 'fight', 'warp', 'arenaOnly', 'r', 'start', 'slot', 'freeSlot', 'q', 'entryAdmission']}]},
 {'name': 'ExecEmaki',
  'file': 'mod/Nioh3BossRematch/src/rematch.cpp',
  'sig': 'void ExecEmaki(int row, ULONGLONG t, bool noWaves = false) {',
  'locals': ['row',
             't',
             'noWaves',
             'scrollMission',
             'sc',
             'tab',
             'before',
             'freeSlot',
             'i',
             'mission',
             'current',
             'why',
             'start',
             'seedPick',
             'kb',
             'rc',
             'after',
             'readable',
             'matched',
             'queuedRegion',
             'queuedStart'],
  'helpers': [{'name': 'ExecEmakiFreeSlot',
               'kind': 'stmt',
               'params': 'const uint8_t (&before)[3 * 0x58], int& freeSlot',
               'args': ['before', 'freeSlot']},
              {'name': 'ExecEmakiStarted',
               'kind': 'stmt',
               'params': 'int row, ULONGLONG t, bool noWaves, uint32_t scrollMission, const Scroll& sc, int freeSlot,\n'
                         '                             const uint8_t (&after)[3 * 0x58], uint32_t start, const char (&kb)[40]',
               'args': ['row', 't', 'noWaves', 'scrollMission', 'sc', 'freeSlot', 'after', 'start', 'kb']}]}]
REPO, BASE, HEAD = sys.argv[1:4]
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
MUTS = {'SctChange': ('sc_call_step(cur, dir < 0 ? -1 : 1)', 'sc_call_step(cur, dir < 0 ? -1 : 2)'),
        'ExecDirect': ('g_lvSyncSwapAt = t ? t : 1;', 'g_lvSyncSwapAt = t ? t : 2;'),
        'ExecEmaki': ('memcpy(&queuedStart, after + freeSlot * 0x58 + 0xC, 4);', 'memcpy(&queuedStart, after + freeSlot * 0x58 + 0x8, 4);')}
ok = True
for P in sorted({fn['file'] for fn in SPEC if not ONLY or fn['name'] in ONLY}):
    o, n = show(BASE, P), show(HEAD, P)
    for fn in SPEC:
        if fn['file'] != P or (ONLY and fn['name'] not in ONLY): continue
        if MUT and n.count(MUTS[fn['name']][0]) == 1: n = n.replace(*MUTS[fn['name']]); print('mutated', fn['name'])
        t = func(n, fn['sig'])
        for h in reversed(fn['helpers']):
            hsig = f"static {'bool' if h['kind'] in ('spanret', 'blockret', 'tail') else 'void'} {h['name']}({h['params']}) {{"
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
            pn = [re.findall(r'\w+', re.sub(r'\)?\s*(\[[^\]]*\])*\s*$', '', p))[-1] for p in re.split(r',(?![^<]*>)', h['params'])] if h['params'] else []  # top-level commas only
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
            if h['kind'] == 'tail':  # undo: `return H(args);` -> `{ body }`; the body's last top-level statement must be a return
                glue = 'return ' + glue
                lt = toks(hb)
                k = len(lt) - 2
                while k >= 0 and lt[k] not in (';', '{', '}'): k -= 1
                if lt[k + 1] != 'return' or lt[-1] != ';': print(f"{h['name']}: tail body does not end in a return statement"); ok = False
                hb = '{' + hb + '}'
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
        hdr = f"// {fn['name']} helpers (split #162011)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
_os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
