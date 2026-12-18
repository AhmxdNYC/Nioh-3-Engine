"""Build the stale-ini flip list (#155425 / rule #155562) from the git history of the packaged Nioh3EngineFix.ini.

A [Patches] key joins the list only when some committed packaged ini shipped it as 0 and the current packaged ini ships it
nonzero: an upgraded user's explicit 0 for such a key is a stale shipped value, not their choice. Keys that never shipped 0
keep the user's 0. Keys an older one-time migration already flips (an `if (I(L"Patches", L"<X>DefaultV", 0) < N) { ... }`
block in src that writes the [Patches] key) are left to that block: its stamp promises a later manual 0 sticks (#155817).
No hand list (#87625). For each key the comment names the commit where it went 0 -> nonzero (the last such change; no
release tag, so --check is the same on a tagless clone and after a release). Writes src/cpufix_flip_keys.h; --check fails
when the committed header is stale (skipped with a note when git history is unavailable, e.g. a source export).
The committed header is also an input: 'once shipped as 0' never stops being true, so every key it already lists is kept
(with its recorded commit) even when this clone's history is shorter. A release tree built on the public repo carries
only the public history of the ini (18 revisions, not the private 230), and regenerating there dropped 31 migrate keys
(v1.8.98 RC, TASK #187501)."""
from pathlib import Path
import configparser, re, subprocess, sys

root = Path(__file__).resolve().parents[1]
repo_rel = 'mod/Nioh3EngineFix/Nioh3EngineFix.ini'
out = root / 'src/cpufix_flip_keys.h'


def git(*a):
    return subprocess.run(['git', '-C', str(root), *a], capture_output=True, text=True, encoding='utf-8', errors='replace')


def patches(text):
    c = configparser.ConfigParser(interpolation=None, strict=False, inline_comment_prefixes=(';',))
    c.optionxform = str
    try:
        c.read_string(text.lstrip('﻿'))
    except configparser.Error:
        return {}
    return {k.lower(): (k, v.strip()) for k, v in c.items('Patches')} if c.has_section('Patches') else {}


def as_int(v):
    m = re.match(r'^-?\d+', v or '')
    return int(m.group(0)) if m else None


STAMP_IF = re.compile(r'L"Patches"\s*,\s*L"(\w+DefaultV)"\s*,\s*0\s*\)\s*<\s*\d+\s*\)\s*\{')
# 059f03a5 (#174048) routes migrate writes through patchdef::MigrateWrite; both forms write the key
PATCH_WRITE = re.compile(r'(?:WritePrivateProfileStringW|MigrateWrite)\(\s*L"Patches"\s*,\s*L"(\w+)"')


def older_migrations():
    """lower key -> (key, stamp) for every [Patches] key written inside another one-time *DefaultV block in src."""
    found = {}
    # EF source = src/ plus its top-level feature folders (TASK #186944); same file-name order as the old flat src/
    dirs = [root / 'src'] + [root.parent / d for d in ('perf', 'fps120', 'overlay', 'crash_guards', 'loading', 'input')]
    for f in sorted((p for d in dirs for p in d.glob('*.*')), key=lambda p: p.name):
        if f.suffix not in ('.cpp', '.h') or f.name == out.name:
            continue
        t = f.read_text(encoding='utf-8', errors='replace')
        for m in STAMP_IF.finditer(t):
            stamp = m.group(1)
            if stamp == 'CpuFixDefaultV':
                continue
            depth, i = 1, m.end()
            while depth and i < len(t):
                depth += {'{': 1, '}': -1}.get(t[i], 0)
                i += 1
            for w in PATCH_WRITE.finditer(t, m.end(), i):
                if w.group(1) == stamp:
                    continue
                # a write guarded by `KEY ... == N` with N != 0 changes another value, not a stale 0: WaitsDefaultV moves
                # LW 1 -> 2 only, so an old shipped LW = 0 still needs the CpuFix flip (TASK #187501)
                line = t[t.rfind('\n', 0, w.start()) + 1:w.start()]
                g = re.search(r'L"' + w.group(1) + r'"[^)]*\)\s*==\s*(-?\d+)', line)
                if g and int(g.group(1)) != 0:
                    continue
                found.setdefault(w.group(1).lower(), (w.group(1), stamp))
    return found


MIGRATE_ROW = re.compile(r'^\s*L"(\w+)",\s*//\s*ships\s+\S+;\s*0\s*->\s*\S+\s+in\s+(\S+)\s*$', re.M)
OLDER_ROW = re.compile(r'^\s*\{L"(\w+)",\s*L"\w+"\},\s*$', re.M)


def recorded():
    """lower key -> recorded flip commit ('' for keys left to an older migration) from the committed header."""
    if not out.exists():
        return {}
    t = out.read_text(encoding='utf-8', errors='replace')
    rec = {m.group(1).lower(): '' for m in OLDER_ROW.finditer(t)}
    rec.update({m.group(1).lower(): m.group(2) for m in MIGRATE_ROW.finditer(t)})
    return rec


def build():
    log = git('log', '--reverse', '--format=%H', '--', ':/' + repo_rel)
    shas = log.stdout.split()
    if log.returncode or not shas:
        return None
    current = patches((root / 'Nioh3EngineFix.ini').read_text(encoding='utf-8-sig'))
    prev, flipped = {}, {}   # lower key -> (sha of last 0 -> nonzero change)
    shipped0 = set()
    blobs = subprocess.run(['git', '-C', str(root), 'cat-file', '--batch'], capture_output=True,
                           input=''.join(f'{sha}:{repo_rel}\n' for sha in shas).encode()).stdout
    texts, pos = [], 0
    for sha in shas:   # one process for all revisions (183 x git show took 110 s)
        nl = blobs.index(b'\n', pos)
        head = blobs[pos:nl].split()
        pos = nl + 1
        if len(head) < 3 or head[1] != b'blob':
            texts.append((sha, None))
            continue
        n = int(head[2])
        texts.append((sha, blobs[pos:pos + n].decode('utf-8', 'replace')))
        pos += n + 1
    for sha, body in texts:
        if body is None:
            continue
        cur = patches(body)
        for lk, (_, v) in cur.items():
            iv = as_int(v)
            if iv == 0:
                shipped0.add(lk)
            elif iv and as_int(prev.get(lk, (None, None))[1]) == 0:
                flipped[lk] = sha
        prev = cur
    for lk, sha in recorded().items():   # keys the header already records shipped 0 somewhere in the full history
        shipped0.add(lk)
        if sha:
            flipped[lk] = sha
    older = older_migrations()
    keys, left = [], []
    for lk in sorted(shipped0):
        if lk not in current or not as_int(current[lk][1]) or lk == 'cpufixdefaultv':
            continue
        if lk in older:   # its own stamp already flipped it once; a later manual 0 must stick (#155817)
            left.append(older[lk])
            continue
        sha = flipped.get(lk)
        keys.append((current[lk][0], current[lk][1], sha[:8] if sha else '?'))
    text = ('// Generated by tools/generate_flip_keys.py from the git history of the packaged Nioh3EngineFix.ini (rule #155562).\n'
            '// A [Patches] key is here only if a packaged ini once shipped it as 0, the current one ships it nonzero, and no\n'
            '// older one-time *DefaultV migration in src already flips it (#155817: that stamp keeps a later manual 0).\n'
            '#pragma once\nnamespace patchdef {\ninline const wchar_t* const kCpuFixMigrateKeys[] = {\n')
    for k, v, sha in keys:
        text += f'    L"{k}",  // ships {v}; 0 -> {v} in {sha}\n'
    text += ('};\n// Shipped-0 keys left to their own older migration: {key, stamp} (stale_ini_migrate_test checks they stay 0).\n'
             'inline const wchar_t* const kOlderMigrationKeys[][2] = {\n')
    for k, stamp in sorted(left, key=lambda x: x[0].lower()):
        text += f'    {{L"{k}", L"{stamp}"}},\n'
    text += '};\n}  // namespace patchdef\n'
    return text, keys


res = build()
if res is None:
    print('SKIP flip-key header: no git history of the packaged ini here; committed header kept')
    sys.exit(0)
text, keys = res
if '--check' in sys.argv:
    assert out.exists() and out.read_text() == text, 'flip-key header differs from packaged-ini history (run tools/generate_flip_keys.py)'
    print('PASS flip-key header: ' + str(len(keys)) + ' keys')
else:
    out.write_text(text)
    for k in keys:
        print(*k)
