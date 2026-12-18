r"""split_proof_164464.py - offline token-identity proof for the performance-pc2 #164464 BR split (3 longest BR functions with no
claims row; none over 100 lines was unclaimed):
rematch.cpp UiFillFooterList 60 -> 46: UfArenaTrain (Train-in-arena footer), UfRowList (boss list footer, takes n). The Teleport,
  Train here, Shrine and Fight branches stay inline: as helpers each one alone changed UiFillFooterList's MSVC code.
rematch.cpp TfTick 60 -> 35: TfWorldLog, TfLoadEdge (load begin/end edge; `return;` -> `return true;`, caller `if (..) return;`),
  TfReadyLog, TfLsEnd. The __try COVER block stays in TfTick.
bosslog.cpp FormHide4Install 60 -> 28: Fh4LayoutGuards, Fh4ShellGuards (static guard byte arrays move with their checks),
  Fh4CallGuards (calls by const array reference). All three are chain helpers (`return;` -> `return true;`, trailing `return false;`).
Every helper static __forceinline. MSVC /O2 build.bat flags (split_codegen, pc2 cl): SAME CODE, 4436 functions, no helper calls.
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_164464.py [repo base head] [Fn...] [--mutate]   (default: this checkout, e755819fe, 2f43e09bd)"""
import re, subprocess, sys, os
BR='mod/Nioh3BossRematch/src/'
SPEC=[{'name': 'UiFillFooterList', 'file': 'mod/Nioh3BossRematch/src/rematch.cpp', 'sig': 'static void UiFillFooterList(char* footer, size_t nf, int item, int n) {', 'locals': ['footer', 'nf', 'item', 'n', 'row', 'why', 'r'], 'helpers': [{'name': 'UfArenaTrain', 'kind': 'block', 'anchor': 'if (item >= kItArenaTrain && item < kItArenaTrain + kMaxRows) {', 'params': 'char* footer, size_t nf, int item', 'args': ['footer', 'nf', 'item']}, {'name': 'UfRowList', 'kind': 'block', 'anchor': '} else if (item >= 0) {', 'params': 'char* footer, size_t nf, int item, int n', 'args': ['footer', 'nf', 'item', 'n']}]}, {'name': 'TfTick', 'file': 'mod/Nioh3BossRematch/src/rematch.cpp', 'sig': 'void TfTick(const Snap& s, ULONGLONG t) {', 'locals': ['s', 't', 'end', 'stage', 'w', 'ready', 'rc', 'gm'], 'helpers': [{'name': 'TfWorldLog', 'kind': 'stmt', 'anchor': 'if (w != g_tf.lastWorld || stage != g_tf.lastStage) {', 'params': 'const Snap& s, ULONGLONG t, int w, int stage', 'args': ['s', 't', 'w', 'stage']}, {'name': 'TfLoadEdge', 'kind': 'chain', 'anchor': 'if (s.st[2] && !g_tf.inLoad) {', 'params': 'const Snap& s, ULONGLONG t', 'args': ['s', 't']}, {'name': 'TfReadyLog', 'kind': 'stmt', 'anchor': 'if (ready && !g_tf.readyAt) {', 'params': 'ULONGLONG t, bool ready, int w', 'args': ['t', 'ready', 'w']}, {'name': 'TfLsEnd', 'kind': 'stmt', 'anchor': 'if (g_tf.lsMs >= 0 && !g_tf.lsDone', 'params': 'ULONGLONG t', 'args': ['t']}]}, {'name': 'FormHide4Install', 'file': 'mod/Nioh3BossRematch/src/bosslog.cpp', 'sig': 'void FormHide4Install() {', 'locals': ['attempted', 'g0', 'g1', 'g2', 'g3', 'g4', 'g5', 'g6', 'g7', 'g8', 'g9', 'shellWriter', 'shellCall', 'shellOwner', 'calls', 'rva', 'target', 'b', 'rel', 'n', 'mult', 'alpha', 'why', 'original'], 'helpers': [{'name': 'Fh4LayoutGuards', 'kind': 'chain', 'anchor': 'static const uint8_t g0[]', 'params': '', 'args': []}, {'name': 'Fh4ShellGuards', 'kind': 'chain', 'anchor': 'static const uint8_t shellWriter[]', 'params': '', 'args': []}, {'name': 'Fh4CallGuards', 'kind': 'chain', 'anchor': 'for (uint32_t rva : calls) {', 'params': 'const uint32_t (&calls)[8]', 'args': ['calls']}]}]
MUTS={'UiFillFooterList': ('snprintf(footer, nf, "No route: %s", r.reason);', 'snprintf(footer, nf, "No route %s", r.reason);'), 'TfTick': ('if (ready && !g_tf.readyAt) {', 'if (ready && g_tf.readyAt) {'), 'FormHide4Install': ('Log("FormHide=4 call guard +%X failed", rva); return true;', 'Log("FormHide=4 call guard +%X failed", rva); return false;')}
ARGS = [a for a in sys.argv[1:] if not a.startswith('--')]
if len(ARGS) >= 3: REPO, BASE, HEAD = ARGS[:3]; ARGS = ARGS[3:]
else: REPO, BASE, HEAD = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'), 'e755819fe', '2f43e09bd'  # split commit pinned (#182675: HEAD moves with every later commit; the proof is about this split)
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
            declared = set(re.findall(r'\b(?:int\d+_t|int|bool|char|float|double|uint\d+_t|uint64_t|size_t|auto|unsigned|unsigned long long|ULONGLONG|WORD|BYTE|DWORD|int\d+_t|void|Row|FbState|FbUserSt|Pat)\s*[&*]?\s*(\w+)', hb))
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
        base_fn = func(o, fn['sig'])
        for x in fn.get('drop', []):  # dropped caller alias: declared once in base, re-declared verbatim in a helper prelude, unused by the caller now
            decl = re.findall(r'auto& ' + x + r' = [\w.]+;', base_fn)
            if len(decl) != 1 or not any(decl[0] in h.get('prelude', []) for h in fn['helpers']): print(f"drop {x}: not moved into a helper prelude"); ok = False; continue
            ht = toks(func(n, fn['sig']))
            if any(v == x and not (i and ht[i - 1] in ('.', '->')) for i, v in enumerate(ht)): print(f"drop {x}: still used by the caller"); ok = False
            base_fn = base_fn.replace(decl[0], '', 1)
        ok &= cmp(fn['name'], base_fn, t)
        hdr = f"// {fn['name']} helpers (split #164464)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
if MUT: sys.exit(0 if ok else 1)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'shared'))
from split_bind import gated_exit  # noqa: E402  binding gate + MSVC codegen gate (build.bat flags)
# #184974 reviewed on Main PC's cl (instruction diffs D:/nioh3-wt/rw-logs/cg184974): TfTick swaps esi<->r14d only; UiFillFooterList renames rbp->r14 and picks row+(flag?0x58:0x18) with the cmove operands swapped.
# Any other change to these functions changes the hash and fails again.
CODEGEN_REVIEWED = {'rematch:TfTick': ('f8d6806e821490e3', 'f10c6fb573ac94b8'), 'rematch:UiFillFooterList': ('f53fd1e11c4cd22a', '90518ba1b5db8e60')}
gated_exit(0 if ok else 1, BASE, HEAD, ['mod/Nioh3BossRematch/src'], cwd=REPO, reviewed=CODEGEN_REVIEWED)
