r"""split_proof_164562.py - offline token-identity proof for the performance-pc2 #164562 BR split (3 longest unclaimed BR functions):
bosslog.cpp SealEndSessionEdge 59 -> 41: SeLearnDur (attack-duration + last-hit learn, takes `complete`), SeResetState (session state
  reset, takes `on`); both re-declare the g_sealEndSt aliases they use (prelude, verbatim from the base caller); the caller drops the
  aliases only the reset used. Whole-learn (SeLearn) and burst-learn (SeLearnHits) cuts each changed MSVC code: left inline.
bosslog.cpp FormKeyCmd 59 -> 27: branch bodies FkcOn, FkcAppear, FkcSlot0 (take p), FkcOff.
rematch.cpp ExecDirectArmFight 58 -> 32: EdGateArm (boss gate arm), EdSpawnArm (spawn override / warp log).
Every helper static __forceinline. Codegen: see the claims row (split_codegen build.bat MSVC, pc2 cl).
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_164562.py [repo base head] [Fn...] [--mutate]   (default: this checkout, 2036793d7, 3cb9dfe30)"""
import re, subprocess, sys, os
BR='mod/Nioh3BossRematch/src/'
SPEC=[{'name': 'SealEndSessionEdge', 'file': 'mod/Nioh3BossRematch/src/bosslog.cpp', 'sig': 'void SealEndSessionEdge(bool on) {', 'locals': ['on', 'complete', 'ms', 'was', 'now1x', 'had', 'ts', 'sess', 'sxfSeal', 'seal', 'bursts', 'want', 'speedWant', 'liveTab', 'sdh', 'open', 'fired', 'countedOpen', 'previous', 'lastNew', 'clusterOwners', 'censusComplete', 'boundAt', 'appearance', 'prevRaw', 'prevMasked', 'censusLines', 'sid', 'boundId', 'sourceSince', 'sources', 'sourceCensus', 'shapeOk', 'lastClose', 'lastOpen', 'exitOpen', 'lastBurstOwner', 'ownerOrder', 'ownerLen', 'thrownHit', 'helperSpawns', 'efSeen', 'efMissed', 'efReachT', 'efState'], 'drop': ['sxfSeal', 'want', 'speedWant', 'liveTab', 'sdh', 'open', 'countedOpen', 'previous', 'lastNew', 'clusterOwners', 'appearance', 'prevRaw', 'prevMasked', 'censusLines', 'boundId', 'sourceSince', 'sources', 'sourceCensus', 'shapeOk', 'lastOpen', 'exitOpen', 'ownerLen', 'helperSpawns', 'efSeen', 'efMissed', 'efReachT', 'efState'], 'helpers': [{'name': 'SeLearnDur', 'kind': 'stmt', 'anchor': 'if (seal && sid && !fired && complete && censusComplete && boundAt > 0 && g_afterHitSpedSess', 'params': 'bool complete', 'args': ['complete'], 'prelude': ['auto& sess = g_sealEndSt.sess;', 'auto& seal = g_sealEndSt.seal;', 'auto& fired = g_sealEndSt.fired;', 'auto& censusComplete = g_sealEndSt.censusComplete;', 'auto& boundAt = g_sealEndSt.boundAt;', 'auto& sid = g_sealEndSt.sid;']}, {'name': 'SeResetState', 'kind': 'stmt', 'anchor': 'sdh.Reset();', 'params': 'bool on', 'args': ['on'], 'prelude': ['auto& sxfSeal = g_sealEndSt.sxfSeal;', 'auto& sess = g_sealEndSt.sess;', 'auto& seal = g_sealEndSt.seal;', 'auto& bursts = g_sealEndSt.bursts;', 'auto& want = g_sealEndSt.want;', 'auto& speedWant = g_sealEndSt.speedWant;', 'auto& liveTab = g_sealEndSt.liveTab;', 'auto& sdh = g_sealEndSt.sdh;', 'auto& open = g_sealEndSt.open;', 'auto& fired = g_sealEndSt.fired;', 'auto& countedOpen = g_sealEndSt.countedOpen;', 'auto& previous = g_sealEndSt.previous;', 'auto& lastNew = g_sealEndSt.lastNew;', 'auto& clusterOwners = g_sealEndSt.clusterOwners;', 'auto& censusComplete = g_sealEndSt.censusComplete;', 'auto& boundAt = g_sealEndSt.boundAt;', 'auto& appearance = g_sealEndSt.appearance;', 'auto& prevRaw = g_sealEndSt.prevRaw;', 'auto& prevMasked = g_sealEndSt.prevMasked;', 'auto& censusLines = g_sealEndSt.censusLines;', 'auto& sid = g_sealEndSt.sid;', 'auto& boundId = g_sealEndSt.boundId;', 'auto& sourceSince = g_sealEndSt.sourceSince;', 'auto& sources = g_sealEndSt.sources;', 'auto& sourceCensus = g_sealEndSt.sourceCensus;', 'auto& shapeOk = g_sealEndSt.shapeOk;', 'auto& lastClose = g_sealEndSt.lastClose;', 'auto& lastOpen = g_sealEndSt.lastOpen;', 'auto& exitOpen = g_sealEndSt.exitOpen;', 'auto& lastBurstOwner = g_sealEndSt.lastBurstOwner;', 'auto& ownerOrder = g_sealEndSt.ownerOrder;', 'auto& ownerLen = g_sealEndSt.ownerLen;', 'auto& thrownHit = g_sealEndSt.thrownHit;', 'auto& helperSpawns = g_sealEndSt.helperSpawns;', 'auto& efSeen = g_sealEndSt.efSeen;', 'auto& efMissed = g_sealEndSt.efMissed;', 'auto& efReachT = g_sealEndSt.efReachT;', 'auto& efState = g_sealEndSt.efState;']}]}, {'name': 'FormKeyCmd', 'file': 'mod/Nioh3BossRematch/src/bosslog.cpp', 'sig': 'void FormKeyCmd(const char* line, char* reply, size_t n) {', 'locals': ['line', 'reply', 'n', 'p', 'x', 'ok', 'q'], 'helpers': [{'name': 'FkcOn', 'kind': 'block', 'anchor': 'if (!strncmp(p, "on", 2)) {', 'params': 'const char* p', 'args': ['p']}, {'name': 'FkcAppear', 'kind': 'block', 'anchor': '} else if (!strncmp(p, "appear", 6)) {', 'params': 'const char* p', 'args': ['p']}, {'name': 'FkcSlot0', 'kind': 'block', 'anchor': '} else if (!strncmp(p, "slot0", 5)) {', 'params': 'const char* p', 'args': ['p']}, {'name': 'FkcOff', 'kind': 'block', 'anchor': '} else if (!strncmp(p, "off", 3)) {', 'params': '', 'args': []}]}, {'name': 'ExecDirectArmFight', 'file': 'mod/Nioh3BossRematch/src/rematch.cpp', 'sig': 'static void ExecDirectArmFight(int row, const Row& r, uint32_t start, bool warp, bool arenaOnly, int freeSlot, const uint8_t* q,', 'locals': ['row', 'r', 'start', 'warp', 'arenaOnly', 'freeSlot', 'q', 't', 'entryAdmission', 'sp', 'owns', 'pend'], 'helpers': [{'name': 'EdGateArm', 'kind': 'stmt', 'anchor': 'g_gateSeen.store(false);', 'params': 'const Row& r, bool warp, bool arenaOnly', 'args': ['r', 'warp', 'arenaOnly']}, {'name': 'EdSpawnArm', 'kind': 'stmt', 'anchor': 'SpawnRestore("new Fight now");', 'params': 'const Row& r, uint32_t start, bool warp', 'args': ['r', 'start', 'warp']}]}]
MUTS={'SealEndSessionEdge': ('boundId = 0; censusComplete = true;', 'boundId = 0; censusComplete = false;'), 'FormKeyCmd': ('g_fs0DoneChr.store(0);  // re-arm on the current seal chr', 'g_fs0DoneChr.store(1);  // re-arm on the current seal chr'), 'ExecDirectArmFight': ('SpawnRestore("new Fight now");', 'SpawnRestore("new Fight");')}
ARGS = [a for a in sys.argv[1:] if not a.startswith('--')]
if len(ARGS) >= 3: REPO, BASE, HEAD = ARGS[:3]; ARGS = ARGS[3:]
else: REPO, BASE, HEAD = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'), '2036793d7', '3cb9dfe30'  # split commit pinned (#182675: HEAD moves with every later commit; the proof is about this split)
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
        hdr = f"// {fn['name']} helpers (split #164562)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED')
if MUT: sys.exit(0 if ok else 1)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'shared'))
from split_bind import gated_exit  # noqa: E402  binding gate + MSVC codegen gate (build.bat flags)
gated_exit(0 if ok else 1, BASE, HEAD, ['mod/Nioh3BossRematch/src'], cwd=REPO)
