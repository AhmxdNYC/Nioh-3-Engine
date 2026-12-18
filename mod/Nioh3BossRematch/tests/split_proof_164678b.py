r"""split_proof_164678b.py - offline token-identity proof for the performance-pc2 #164678 BR split, second set (next 3 longest unclaimed):
bosslog.cpp FswVeh 54 -> 20: FswFlHit (Dr2 flag-writer record + stack walk), FswHitRec (Dr3 hit record + stack walk).
bosslog.cpp Fh4BeginGate 54 -> 25: Fh4DbgCut (DebugForceThrowCut despawn, kind blockret), Fh4SpawnCap (seal spawn hit as capture),
  Fh4FormsOff (forms OFF marks the game's own use, kind blockret), Fh4Adopt (keep the first fresh seal).
bosslog.cpp SealExitReplayQueue 53 -> 43: SerSnap (recorder snapshot under the lock), SerCover (template exit smoke inside the
  no-smoke branch). The queue loop (SerQueue), the push tail (SerPush), the whole template block and the three-way SerCover+SerSnap+
  retime combo each changed MSVC code: left inline.
Every helper static __forceinline, inputs by const reference. Codegen: split_codegen build.bat MSVC (pc2 cl), see claims row.
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_164678b.py [repo base head] [Fn...] [--mutate]   (default: this checkout, df8ea54a6, ea1c7bfd1)"""
import re, subprocess, sys, os
BR='mod/Nioh3BossRematch/src/'
SPEC=[{'name': 'FswVeh', 'file': 'mod/Nioh3BossRematch/src/bosslog.cpp', 'sig': 'static LONG CALLBACK FswVeh(EXCEPTION_POINTERS* e) {', 'locals': ['e', 'c', 'v', 'was', 'rip', 'n', 'i'], 'helpers': [{'name': 'FswFlHit', 'kind': 'stmt', 'params': 'CONTEXT* const& c, const uint32_t& v, const uint32_t& was, const uint64_t& rip', 'args': ['c', 'v', 'was', 'rip']}, {'name': 'FswHitRec', 'kind': 'stmt', 'params': 'CONTEXT* const& c, const LONG& i', 'args': ['c', 'i']}]}, {'name': 'Fh4BeginGate', 'file': 'mod/Nioh3BossRematch/src/bosslog.cpp', 'sig': 'static bool Fh4BeginGate(uint64_t player, double now, const double& leftT, bool padLeft, bool& edge, bool& keepArmed, bool& spawnBegin, double& pendAt, double& pendTrig, bool& pendEdge, uint64_t& pendPlayer, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT) {', 'locals': ['player', 'now', 'leftT', 'padLeft', 'edge', 'keepArmed', 'spawnBegin', 'pendAt', 'pendTrig', 'pendEdge', 'pendPlayer', 'pendCap', 'pendCapT', 'pendSpawn', 'attempted', 'attemptedT', 'spawnUsed', 'spawnUsedT', 'cap', 'capT', 'fresh', 'freshOk'], 'helpers': [{'name': 'Fh4DbgCut', 'kind': 'blockret', 'retval': 'false', 'params': 'const double& now, const bool& fresh, double& pendAt, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, const uint64_t& cap, const double& capT', 'args': ['now', 'fresh', 'pendAt', 'attempted', 'attemptedT', 'spawnUsed', 'spawnUsedT', 'cap', 'capT']}, {'name': 'Fh4SpawnCap', 'kind': 'stmt', 'params': 'const double& now, const bool& edge, bool& fresh, bool& spawnBegin, const uint64_t& spawnUsed, const double& spawnUsedT, uint64_t& cap, double& capT', 'args': ['now', 'edge', 'fresh', 'spawnBegin', 'spawnUsed', 'spawnUsedT', 'cap', 'capT']}, {'name': 'Fh4FormsOff', 'kind': 'blockret', 'retval': 'false', 'params': 'const bool& fresh, const bool& spawnBegin, double& pendAt, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, const uint64_t& cap, const double& capT', 'args': ['fresh', 'spawnBegin', 'pendAt', 'attempted', 'attemptedT', 'spawnUsed', 'spawnUsedT', 'cap', 'capT']}, {'name': 'Fh4Adopt', 'kind': 'stmt', 'params': 'const double& now, const bool& fresh, bool& keepArmed, bool& spawnBegin, double& pendTrig, uint64_t& pendCap, double& pendCapT, bool& pendSpawn, uint64_t& attempted, double& attemptedT, uint64_t& spawnUsed, double& spawnUsedT, uint64_t& cap, double& capT, bool& freshOk', 'args': ['now', 'fresh', 'keepArmed', 'spawnBegin', 'pendTrig', 'pendCap', 'pendCapT', 'pendSpawn', 'attempted', 'attemptedT', 'spawnUsed', 'spawnUsedT', 'cap', 'capT', 'freshOk']}]}, {'name': 'SealExitReplayQueue', 'file': 'mod/Nioh3BossRematch/src/bosslog.cpp', 'sig': 'int SealExitReplayQueue(uint64_t seal, uint64_t player, bool append = false) {', 'locals': ['seal', 'player', 'append', 'rec', 'n', 'pn', 'haveSmoke', 'now', 'begin', 't0'], 'helpers': [{'name': 'SerSnap', 'kind': 'stmt', 'params': 'FxRec (&rec)[kFxRecMax], int& n', 'args': ['rec', 'n']}, {'name': 'SerCover', 'kind': 'stmt', 'params': 'FxRec (&rec)[kFxRecMax], int& n, float (&pn)[4]', 'args': ['rec', 'n', 'pn']}]}]
MUTS={'FswVeh': ('h.cnt = 1; h.rbx', 'h.cnt = 2; h.rbx'), 'Fh4BeginGate': ('g_dbgCutSuppress = now + 0.5;', 'g_dbgCutSuppress = now + 0.6;'), 'SealExitReplayQueue': ('"SealCover: exit smoke %X from core', '"SealCover: exit smoke %X of core')}
ARGS = [a for a in sys.argv[1:] if not a.startswith('--')]
if len(ARGS) >= 3: REPO, BASE, HEAD = ARGS[:3]; ARGS = ARGS[3:]
else: REPO, BASE, HEAD = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'), 'df8ea54a6', 'ea1c7bfd1'  # split commit pinned (#182675: HEAD moves with every later commit; the proof is about this split)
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
                    m = re.fullmatch(r'auto& (\w+) = (g_\w+\.\1|\w+);', l)
                    if not m or m.group(2) in fn['locals']: print(f"{h['name']}: prelude line not a global alias: {l}"); ok = False
                    if l not in func(o, fn['sig']): print(f"{h['name']}: prelude line not in the base caller: {l}"); ok = False
            pn = [re.findall(r'\w+', re.sub(r'\)?\s*(\[[^]]*\])*\s*$', '', p))[-1] for p in re.split(r',(?![^<]*>)', h['params'])] if h['params'] else []  # top-level commas only
            if pn != h['args']: print(f"{h['name']}: params {pn} != args {h['args']}"); ok = False
            declared = set(re.findall(r'\b(?:int\d+_t|int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|ULONGLONG|WORD|BYTE|DWORD|int\d+_t|void|Row|FbState|FbUserSt|Pat|ScPairList|LONG|CONTEXT|FswFl|FswHit|PRUNTIME_FUNCTION|PVOID|DWORD64|FxRec)\s*[&*]?\s*(\w+)', hb))
            declared |= set(re.findall(r',\s*(\w+)\s*(?:[=;,\[])', hb))
            tk = toks(hb); used = {x for i, x in enumerate(tk) if not (i and tk[i - 1] in ('.', '->'))} & set(fn['locals'])  # member names are not locals
            bad = used - set(pn) - declared - {re.findall(r'\w+', l)[1] for l in pre}
            if bad: print(f"{h['name']}: uses caller locals not passed: {sorted(bad)}"); ok = False
            glue = f"{h['name']}({', '.join(h['args'])});"
            if h['kind'] == 'scope': hb = '{' + hb + '}'  # a bare { } scope block moved whole: the helper body is its inside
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
        base_fn = func(o, fn['sig'])
        for x in fn.get('drop', []):  # dropped caller alias: declared once in base, re-declared verbatim in a helper prelude, unused by the caller now
            decl = re.findall(r'auto& ' + x + r' = [\w.]+;', base_fn)
            if len(decl) != 1 or not any(decl[0] in h.get('prelude', []) for h in fn['helpers']): print(f"drop {x}: not moved into a helper prelude"); ok = False; continue
            ht = toks(func(n, fn['sig']))
            if any(v == x and not (i and ht[i - 1] in ('.', '->')) for i, v in enumerate(ht)): print(f"drop {x}: still used by the caller"); ok = False
            base_fn = base_fn.replace(decl[0], '', 1)
        ok &= cmp(fn['name'], base_fn, t)
        hdr = f"// {fn['name']} helpers (split #164678)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
if MUT: sys.exit(0 if ok else 1)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'shared'))
from split_bind import gated_exit  # noqa: E402  binding gate + MSVC codegen gate (build.bat flags)
gated_exit(0 if ok else 1, BASE, HEAD, ['mod/Nioh3BossRematch/src'], cwd=REPO)
