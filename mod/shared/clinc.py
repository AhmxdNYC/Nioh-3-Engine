"""clinc.py (TASK #187093): incremental wrapper for the MSVC steps in the mod build.bat files.

    py -I -S ..\\shared\\clinc.py cl|ml64|rc|link <the tool's usual arguments>

Runs the tool only when its outputs are out of date; otherwise prints one 'up to date' line and exits 0. The tool gets the
SAME arguments (cl also gets /sourceDependencies, which only writes a JSON include list and does not change the .obj), so a
skipped step leaves exactly the bytes a fresh run of that step would have left (tools/featuremap/pecmp.py: SAME CODE).

Out of date = any of: no stamp file (<first output>.inc.json), an output missing or changed since the stamp (another step
overwrote it), the argument list / INCLUDE / LIB / CL / _CL_ / LINK / _LINK_ / tool binary changed, or any recorded input
(source, every #include the compiler opened, .asm include, .rc include / RCDATA file, link input) differs in size or
mtime from the stamp. Equality, not 'newer than', so a git checkout that moves a file back in time still rebuilds.
A failed step deletes its stamp. NIOH3_FULL_BUILD=1 runs every step (release builds may set it).
"""
import json
import os
import sys
# re / shutil / subprocess / tempfile / time are imported only on the compile path: a build runs this ~140 times and
# most calls are 'up to date' (python start-up is most of their cost).

ENV_KEYS = ('INCLUDE', 'LIB', 'CL', '_CL_', 'LINK', '_LINK_')
SRC_EXT = ('.c', '.cpp', '.cc', '.cxx')


def stat_of(p):
    try:
        s = os.stat(p)
        return [s.st_mtime_ns, s.st_size]
    except OSError:
        return None


def norm(p):
    return os.path.normcase(os.path.abspath(p))


def opt_value(args, *names):
    """Value of /Xvalue or -Xvalue (MSVC glued form) for any of names; last one wins, as in cl."""
    val = None
    for a in args:
        if a[:1] in '/-':
            for n in names:
                if a[1:1 + len(n)].lower() == n.lower() and len(a) > 1 + len(n):
                    val = a[1 + len(n):]
    return val


def is_dir_target(p):
    return p.endswith(('\\', '/')) or os.path.isdir(p)


def cl_plan(args):
    srcs = [a for a in args if a[:1] not in '/-' and a.lower().endswith(SRC_EXT)]
    compile_only = any(a.lower() in ('/c', '-c') for a in args)
    fo = opt_value(args, 'Fo')
    stems = [os.path.splitext(os.path.basename(s))[0] for s in srcs]
    if fo is None:
        objs = [s + '.obj' for s in stems]
    elif is_dir_target(fo):
        objs = [os.path.join(fo, s + '.obj') for s in stems]
    else:
        objs = [fo]
    outs = list(objs)
    if not compile_only:
        fe = opt_value(args, 'Fe')
        if fe is None:
            exe = stems[0] + '.exe'
        elif is_dir_target(fe):
            exe = os.path.join(fe, stems[0] + '.exe')
        else:
            exe = fe if os.path.splitext(fe)[1] else fe + '.exe'
        outs.insert(0, exe)
    return srcs, outs


def asm_plan(args):
    srcs = [a for a in args if a[:1] not in '/-' and a.lower().endswith('.asm')]
    fo = opt_value(args, 'Fo')
    return srcs, [fo if fo else os.path.splitext(os.path.basename(srcs[0]))[0] + '.obj']


def rc_plan(args):
    out, srcs = None, []
    i = 0
    while i < len(args):
        a = args[i]
        if a.lower() == '/fo' and i + 1 < len(args):
            out = args[i + 1]
            i += 2
            continue
        if a[:1] not in '/-' and a.lower().endswith('.rc'):
            srcs.append(a)
        i += 1
    return srcs, [out or os.path.splitext(srcs[0])[0] + '.res']


def link_plan(args):
    out, pdb = opt_value(args, 'OUT:'), opt_value(args, 'PDB:')
    ins = [a for a in args if a[:1] not in '/-' and a.lower().endswith(('.obj', '.res', '.lib')) and os.path.isfile(a)]
    return ins, [o for o in (out, pdb) if o]


def asm_deps(src):
    import re
    deps = [src]
    try:
        txt = open(src, 'r', encoding='latin-1').read()
    except OSError:
        return deps
    for m in re.finditer(r'(?im)^\s*include\s+([^\s;]+)', txt):
        for base in (os.path.dirname(src), '.'):
            p = os.path.join(base, m.group(1).strip('<>"'))
            if os.path.isfile(p):
                deps.append(p)
                break
    return deps


def rc_deps(src):
    import re
    """The .rc file plus every quoted name in it that is a file next to it (#include "x", 1650 RCDATA "file")."""
    deps = [src]
    try:
        txt = open(src, 'r', encoding='latin-1').read()
    except OSError:
        return deps
    for m in re.finditer(r'"([^"\r\n]+)"', txt):
        p = os.path.join(os.path.dirname(src), m.group(1).replace('\\\\', '\\'))
        if os.path.isfile(p):
            deps.append(p)
    return deps


MOD_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OPEN_GROUPS = ('common', 'shared')  # every feature may include these


def feature_of(p):
    """'perf' for mod/perf/x.h, '(root)' for mod/x.h, None outside mod/ (SDK, CRT)."""
    try:
        rel = os.path.relpath(os.path.abspath(p), MOD_ROOT)
    except ValueError:  # another drive
        return None
    if rel.startswith('..') or os.path.isabs(rel):
        return None
    parts = rel.replace('\\', '/').split('/')
    return '(root)' if len(parts) == 1 else parts[0].lower()  # the compiler reports include paths in lower case


def feature_check(baseline_path, srcs, deps):
    """Feature dependency gate (#187125). A feature TU (mod/<feature>/*.cpp) may include its own folder, mod/common and
    mod/shared. Any other mod header it opens must be listed for that feature in the baseline file (the edges that existed
    when the gate went in, mod/shared/feature_deps.json); a new one fails the compile. Test TUs (*/tests/*) are exempt.
    NIOH3_DEPCHECK_RECORD=1 adds new edges to the baseline instead of failing (only when a change is meant to add one)."""
    try:
        base = json.load(open(baseline_path, 'r', encoding='utf-8'))
    except (OSError, ValueError):
        base = {}
    allowed = base.setdefault('allowed', {})
    record = os.environ.get('NIOH3_DEPCHECK_RECORD') == '1'
    bad, added = [], False
    rels = [os.path.relpath(os.path.abspath(s), MOD_ROOT).replace('\\', '/') for s in srcs]
    if any('/tests/' in '/' + r for r in rels):  # a test job (its deps are the union over test + module sources)
        return bad
    for s, rel in zip(srcs, rels):
        feat = feature_of(s)
        if feat is None:
            continue
        ok = set(allowed.get(feat, []))
        for d in deps:
            df = feature_of(d)
            if df is None or df == feat or df in OPEN_GROUPS:
                continue
            hdr = os.path.relpath(os.path.abspath(d), MOD_ROOT).replace('\\', '/').lower()
            if hdr in ok:
                continue
            if record:
                allowed.setdefault(feat, []).append(hdr)
                ok.add(hdr)
                added = True
            else:
                bad.append((rel, hdr))
    if added:
        for k in allowed:
            allowed[k] = sorted(set(allowed[k]))
        with open(baseline_path, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(base, f, indent=1, sort_keys=True)
            f.write('\n')
    for rel, hdr in bad:
        print(f'error: feature dependency: {rel} includes {hdr} (another feature; only its own folder, mod/common and '
              f'mod/shared are open). Move the shared part to mod/shared, or list the edge in {baseline_path}.')
    return bad


def which(tool):
    """shutil.which for an .exe, without importing shutil."""
    for d in os.environ.get('PATH', '').split(os.pathsep):
        p = os.path.join(d.strip('"'), tool + '.exe')
        if d and os.path.isfile(p):
            return p
    return None


def main(argv):
    if len(argv) < 2 or argv[0].lower() not in ('cl', 'ml64', 'rc', 'link'):
        print('usage: clinc.py cl|ml64|rc|link <args>', file=sys.stderr)
        return 2
    tool, args = argv[0].lower(), argv[1:]
    exe = which(tool)
    if not exe:
        print(f'clinc: {tool} not on PATH', file=sys.stderr)
        return 1
    plan = {'cl': cl_plan, 'ml64': asm_plan, 'rc': rc_plan, 'link': link_plan}[tool]
    ins, outs = plan(args)
    stamp = outs[0] + '.inc.json'
    key = {'v': 1, 'tool': tool, 'args': args, 'env': {k: os.environ.get(k, '') for k in ENV_KEYS},
           'exe': [norm(exe)] + (stat_of(exe) or [])}

    if os.environ.get('NIOH3_FULL_BUILD') != '1':
        try:
            old = json.load(open(stamp, 'r', encoding='utf-8'))
        except (OSError, ValueError):
            old = None
        if (old and all(old.get(k) == v for k, v in key.items())
                and all(stat_of(p) == s for p, s in old['outs'].items())
                and all(stat_of(p) == s for p, s in old['deps'].items())):
            gate = os.environ.get('NIOH3_DEPCHECK') if tool == 'cl' else None
            if gate and feature_check(gate, ins, list(old['deps'])):  # the gate also holds for kept objs
                return 1
            print(f'up to date: {" ".join(outs)}')
            return 0
    try:
        os.remove(stamp)
    except OSError:
        pass

    import shutil
    import subprocess
    import tempfile
    import time
    t0 = time.time_ns()
    run = [exe] + args
    depdir = None
    if tool == 'cl':
        depdir = tempfile.mkdtemp(prefix='clinc_')
        run.append('/sourceDependencies' + depdir + os.sep)
    sys.stdout.flush()
    rc = subprocess.call(run)
    if rc != 0:
        if depdir:
            shutil.rmtree(depdir, ignore_errors=True)
        return rc

    deps = list(ins)
    if tool == 'cl':
        for f in os.listdir(depdir):
            try:
                deps += json.load(open(os.path.join(depdir, f), 'r', encoding='utf-8'))['Data']['Includes']
            except (OSError, ValueError, KeyError):
                print(f'clinc: unreadable dependency file {f}; no stamp (step reruns next build)')
                shutil.rmtree(depdir, ignore_errors=True)
                return 0
        shutil.rmtree(depdir, ignore_errors=True)
    elif tool == 'ml64':
        deps = [d for s in ins for d in asm_deps(s)]
    elif tool == 'rc':
        deps = [d for s in ins for d in rc_deps(s)]
    if tool == 'cl' and os.environ.get('NIOH3_DEPCHECK'):
        bad = feature_check(os.environ['NIOH3_DEPCHECK'], ins, deps)
        if bad:
            for o in outs:  # a rejected TU leaves no output, as if it had not compiled
                try:
                    os.remove(o)
                except OSError:
                    pass
            return 1
    rec_deps = {}
    for d in deps:
        st = stat_of(d)
        if st is None or st[0] > t0:  # vanished, or edited while the tool ran: no stamp, rerun next build
            print(f'clinc: {d} changed during the build; no stamp (step reruns next build)')
            return 0
        rec_deps[norm(d)] = st
    rec_outs = {}
    for o in outs:
        st = stat_of(o)
        if st is None:
            print(f'clinc: expected output {o} missing; no stamp')
            return 0
        rec_outs[norm(o)] = st
    key.update(deps=rec_deps, outs=rec_outs)
    with open(stamp, 'w', encoding='utf-8') as f:
        json.dump(key, f)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
