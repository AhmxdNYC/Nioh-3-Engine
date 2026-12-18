r"""split_proof_163783.py - offline token-identity proof for the cx-ally #163783 BR split (3 functions of the 81-100 tier, rematch.cpp + bosslog.cpp):
rematch.cpp NativeGateRetryTick 84->77 (NgrHomeUp: the "home is up" settle-window open block minus its return; statics clear/clearFor/clearSince/windows/
busySince/coolAt by reference, constexpr kSettleMs by const&, t by value),
bosslog.cpp SealEndLiveEnd 83->81 (SealLiveWhyLog: the live-end reason change store + log; liveWhy/liveAct (g_sealEndSt aliases) by reference,
sid/bursts/sess (g_sealEndSt) by const&, lq/lw locals by const&, ld/now by value),
rematch.cpp ExecDirect 95->91 (ExecQueueFreeSlot: the free mission-queue slot scan; local before[] by const array reference, freeSlot by reference).
All three re-cut functions were undone by recut #163153 (larger cuts changed MSVC code); this cut moves only Log/memcpy-only blocks.
ops rules: statics/globals by reference, register locals by value; nothing reordered, nothing crossing the call; every helper static __forceinline.
MSVC /O2 code identity is NOT proven here (Ally has no cl): split_codegen needs real cl on pc/pc2.
Rebuild each original function from its helpers by undoing only the call glue, compare C token streams with the base
revision, then compare the rest of the file with the helper blocks removed. Helper alias lines (prelude) must be global aliases found
verbatim in the base caller; a caller alias dropped as unused must be declared once in base, moved into a prelude, and unused now. Also: every call passes exactly the helper's
parameter names, and no helper body uses a caller local that is not one of its parameters.
--mutate plants a one-token change in a helper and must make the proof FAIL.
usage: split_proof_163783.py [repo base head] [Fn...] [--mutate]   (default: this checkout, f099868b8, HEAD)"""
import re, subprocess, sys, os
BR = 'mod/Nioh3BossRematch/src/'
SPEC = [
    {'name': 'NativeGateRetryTick', 'file': BR + 'rematch.cpp', 'sig': 'void NativeGateRetryTick(const Snap& s, ULONGLONG t) {',
     'locals': ['s', 't', 'kIdleMs', 'kHardCapMs', 'busyAt', 'busyFor', 'timedOut', 'kSettleMs', 'clearSince', 'clearFor', 'windowsFor', 'coolAt',
                'busySince', 'clear', 'windows', 'busy', 'open', 'rest', 'other', 'row'],
     'helpers': [
        {'name': 'NgrHomeUp', 'kind': 'ret', 'anchor': 'if (!open) {',
         'params': 'const ULONGLONG t, bool& clear, ULONGLONG& clearFor, ULONGLONG& clearSince, int& windows, ULONGLONG& busySince, ULONGLONG& coolAt, const ULONGLONG& kSettleMs',
         'args': ['t', 'clear', 'clearFor', 'clearSince', 'windows', 'busySince', 'coolAt', 'kSettleMs']},
     ]},
    {'name': 'SealEndLiveEnd', 'file': BR + 'bosslog.cpp',
     'sig': 'void SealEndLiveEnd(SealTickLocals& tl, double now, bool liveEnd, bool idleOnly, bool poolOk, int firedCanHit, bool lastThrown, bool& fire, bool& zeroFire) {',
     'locals': ['tl', 'now', 'liveEnd', 'idleOnly', 'poolOk', 'firedCanHit', 'lastThrown', 'fire', 'zeroFire', 'actorBodyHit', 'actorFired', 'actorFiredLive',
                'openObjs', 'actorFiredOut', 'sess', 'seal', 'bursts', 'liveTab', 'boundAt', 'sid', 'sources', 'lastOpen', 'srcAt', 'hitBorn', 'afterHitBursts',
                'zeroHit', 'readHitObj', 'liveSess', 'liveWhy', 'liveAct', 'lq', 'lw', 'ld', 'blocker', 'stateDone', 'me', 'mf', 'dumpSess', 'dumpAt', 'dumps',
                'dumpLines', 'dumpSaid', 'newObj', 'again', 'k', 'fw'],
     'helpers': [
        {'name': 'SealLiveWhyLog', 'kind': 'block', 'anchor': 'if (ld != liveWhy || (ld && lq.act != liveAct)) {',
         'params': 'const int ld, const SdhQueue& lq, const char (&lw)[200], int& liveWhy, uint32_t& liveAct, const uint32_t& sid, const int& bursts, const double now, const double& sess',
         'args': ['ld', 'lq', 'lw', 'liveWhy', 'liveAct', 'sid', 'bursts', 'now', 'sess']},
     ]},
    {'name': 'ExecDirect', 'file': BR + 'rematch.cpp', 'sig': 'void ExecDirect(int row, const Snap& s, ULONGLONG t, bool fight, bool warp) {',
     'locals': ['row', 's', 't', 'fight', 'warp', 'r', 'start', 'arenaOnly', 'why', 'ao', 'swap', 'g', 'ms', 'slot', 'before', 'after', 'freeSlot'],
     'helpers': [
        {'name': 'ExecQueueFreeSlot', 'kind': 'stmt', 'anchor': 'for (int i = 0; i < 3 && freeSlot < 0; ++i) {',
         'params': 'const uint8_t (&before)[3 * 0x58], int& freeSlot', 'args': ['before', 'freeSlot']},
     ]},
]
MUTS = {'NativeGateRetryTick': ('home is up, waiting %llu ms for it to settle before the boss request (window %d, %llu ms after the press)"',
                                'home is up, waiting %llu ms for it to settle before the boss request (window %d, %llu ms since the press)"'),
        'SealEndLiveEnd': ('"SealLiveEnd core %X: %s | act %X f%.1f, reserved', '"SealLiveEnd core %X: %s | act %X f%.1f, reserve'),
        'ExecDirect': ('"Rematch: F %s: calling MissionRequestById', '"Rematch: F %s: calling MissionRequestByID')}
ARGS = [a for a in sys.argv[1:] if not a.startswith('--')]
if len(ARGS) >= 3: REPO, BASE, HEAD = ARGS[:3]; ARGS = ARGS[3:]
else: REPO, BASE, HEAD = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'), 'f099868b8', '5ace73f99'  # #163859: recorded split commit, not HEAD (later commits on the branch change these files)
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
        hdr = f"// {fn['name']} helpers (split #163783)\n"
        assert n.count(hdr) == 1
        i = n.index(hdr); f = func(n, fn['sig']); n = n[:i] + n[n.index(f) + len(f):]
        f = func(o, fn['sig']); o = o.replace(f, '')
    ok &= cmp(f'rest of {P}', o, n)
print('ALL IDENTICAL' if ok else 'PROOF FAILED'); sys.exit(0 if ok else 1)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "shared"))  # binding + MSVC codegen gate; codegen needs real cl (pc/pc2)
from split_bind import gated_exit  # noqa: E402
gated_exit(0 if ok else 1, BASE, HEAD, ["mod/Nioh3BossRematch/src"], cwd=REPO)
