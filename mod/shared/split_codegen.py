r"""split_codegen.py - #162956 codegen gate for the MSVC-built DLLs (EngineFix, BossRematch, CamKiProbe).

A split proof's token identity says the C++ is the same; this says the shipped machine code is the same. Both trees
(base rev, split rev) are compiled with the DLL's OWN build.bat compile lines (flags read from build.bat itself:
`set CF=...`, `for %%f in (...) do cl %CF% ...`, `^` continuations; nothing added, nothing dropped), every object is
disassembled with `dumpbin /disasm`, and every function's instruction stream is compared with addresses, $LN labels,
anonymous-namespace ids and relocation targets masked. FAILS when a function differs, vanishes or appears (a new split
helper may exist as an uncalled COMDAT copy, nothing may CALL it: a call means MSVC did not inline it).

Training is built with zig from its build.bat and has its own gate (split_proof_lib.tr_codegen, #162762): not here.
Needs MSVC: N3_MSVC_SETUP / MSVC_SETUP (setup_x64.bat or vcvars64.bat), else C:/Users/User/pmsvc/msvc/setup_x64.bat,
else the repo's tools/msvc/setup_x64.bat, else cl already on PATH. Without MSVC the gate reports NOT RUN and fails:
an unproven codegen is not a pass.

    py -I mod/shared/split_codegen.py BASE SPLIT MOD      (MOD = Nioh3EngineFix | Nioh3BossRematch | Nioh3CamKiProbe)
"""
import hashlib
import io
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def _git(*a, cwd=None, binary=False):
    r = subprocess.run(["git", *a], cwd=cwd, check=True, capture_output=True)
    return r.stdout if binary else r.stdout.decode("utf-8", "replace")


# ---------------------------------------------------------------- build.bat -> compile commands
def _logical_lines(text):
    """build.bat lines with `^` continuations joined and rem/:: comments dropped"""
    out, cur = [], ""
    for raw in text.splitlines():
        line = raw.rstrip()
        if line.endswith("^"):
            cur += line[:-1] + " "
            continue
        cur += line
        s = cur.strip()
        cur = ""
        if s and not re.match(r"(?i)^(rem\b|::|@echo)", s):
            out.append(s)
    return out


def build_bat_compiles(text):
    """every `cl ... /c ...` line of build.bat that compiles DLL sources (src\\*.cpp; tests\\ lines are test exes):
    [(flags, sources)], `set NAME=` variables and `for %%v in (a b) do ( ... )` loops expanded; /Fo is dropped (the gate
    picks its own output dir). Raises when the file has no such line (the gate never guesses flags)."""
    env, res = {}, []
    lines = _logical_lines(text)
    i = 0
    while i < len(lines):
        s = lines[i]
        m = re.match(r'(?i)^set\s+"?([A-Za-z_]\w*)=(.*?)"?$', s)
        if m:
            env[m.group(1).upper()] = m.group(2)
            i += 1
            continue
        m = re.match(r"(?i)^for\s+%%(\w)\s+in\s+\(([^)]*)\)\s+do\s+\(?\s*(.*)$", s)
        if m:
            var, items = m.group(1), m.group(2).split()
            if s.rstrip().endswith("("):  # `do (` + body lines + `)`
                body = []
                i += 1
                while i < len(lines) and lines[i] != ")":
                    body.append(lines[i])
                    i += 1
            else:
                body = [m.group(3)]
            for it in items:
                for b in body:
                    _cl(b.replace(f"%%{var}", it), env, res)
            i += 1
            continue
        _cl(s, env, res)
        i += 1
    if not res:
        raise SystemExit("build.bat: no `cl ... /c ... src\\*.cpp` compile line")
    return res


def _cl(s, env, res):
    s = re.sub(r"%(\w+)%", lambda m: env.get(m.group(1).upper(), m.group(0)), s)
    s = re.split(r"\s*(?:\|\||&&|\s&\s)", s)[0].strip()
    a = s.split()
    if not a or a[0].lower() not in ("cl", "cl.exe") or "/c" not in a:
        return
    srcs = [x for x in a[1:] if re.search(r"(?i)\.(c|cpp|cc|cxx)$", x)]
    if not srcs or not all(re.match(r"(?i)src[\\/]", x) for x in srcs):
        return
    flags = [x for x in a[1:] if x not in srcs and not re.match(r"(?i)/Fo", x)]
    res.append((flags, [x.replace("\\", "/") for x in srcs]))


def uses_msvc(mod_dir):
    p = Path(mod_dir) / "build.bat"
    if not p.exists():
        return False
    try:
        build_bat_compiles(p.read_text(encoding="utf-8", errors="replace"))
        return True
    except SystemExit:
        return False


# ---------------------------------------------------------------- MSVC environment
def msvc_setup(repo=None):
    """the batch file that puts cl/dumpbin on PATH, "" when cl already is, None when this machine has no MSVC"""
    for c in (os.environ.get("N3_MSVC_SETUP"), os.environ.get("MSVC_SETUP"), "C:/Users/User/pmsvc/msvc/setup_x64.bat",
              str(Path(repo) / "tools/msvc/setup_x64.bat") if repo else None):
        if c and os.path.exists(c):
            return c
    if os.name == "nt" and shutil.which("cl"):
        return ""
    return None


def _run(cmd, setup, cwd=None):
    if os.name != "nt":
        raise RuntimeError("MSVC gate runs on Windows only")
    pre = f'call "{setup}" >nul && ' if setup else ""
    return subprocess.run(f'cmd /s /c "{pre}{cmd}"', cwd=cwd, capture_output=True, text=True, errors="replace")


# ---------------------------------------------------------------- trees, objects, disassembly
def tree(rev, dest, cwd):
    """mod/ of rev (and the repo's top-level headers) extracted under dest; rev '.' = the working tree itself"""
    if rev == ".":
        return Path(_git("rev-parse", "--show-toplevel", cwd=cwd).strip())
    tops = [t for t in _git("ls-tree", "--name-only", rev, cwd=cwd).split() if t == "mod" or t.endswith(".h")]
    tar = _git("archive", rev, *tops, cwd=cwd, binary=True)
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(dest, filter="data")
    return Path(dest)


def includes(root, mod, src):
    """src (relative to mod/<mod>) and every quoted #include it reaches, as repo-relative paths"""
    seen, todo = set(), [(root / "mod" / mod / src).resolve()]
    while todo:
        f = todo.pop()
        if f in seen or not f.exists():
            continue
        seen.add(f)
        for inc in re.findall(r'^\s*#\s*include\s+"([^"]+)"', f.read_text(encoding="utf-8", errors="replace"), re.M):
            todo.append((f.parent / inc).resolve())
    return {str(f.relative_to(root.resolve())).replace("\\", "/") for f in seen if root.resolve() in f.parents}


def compile_objs(root, mod, compiles, out, setup, only=None):
    """build.bat's compile lines, one cl per source (same flags), in root/mod/<mod> with /Fo<out>\\; only = the source
    set to build (None = all); returns {obj stem: path}"""
    out.mkdir(parents=True, exist_ok=True)
    jobs = [(flags, src) for flags, srcs in compiles for src in srcs if only is None or src in only]

    def one(job):
        flags, src = job
        r = _run(f'cl {" ".join(flags)} /Fo"{out}\\\\" {src.replace("/", chr(92))}', setup, cwd=root / "mod" / mod)
        if r.returncode:
            raise RuntimeError(f"cl failed on {src} in {root}: {(r.stdout + r.stderr)[-2000:]}")
        return Path(src).stem, out / (Path(src).stem + ".obj")
    with ThreadPoolExecutor(6) as ex:
        return dict(ex.map(one, jobs))


_ADDR = re.compile(r"^\s+[0-9A-F]{16}:\s+(?:[0-9A-F]{2} )+\s*")


# A function-local static `?name@?N??Owner@...` (and its `?$TSS` guard) is named after the function that declares it:
# moving the static into an inlined split helper renames it with no code change (#162989: 385a344e4 TrackEmaki).
# masked() hides the owner; FuncMap.statics keeps the real names so compare() still fails when statics merge or split.
_LSTATIC = re.compile(r"(\?[\w$]+@)\?[0-9A-P]+@?\?\?[^\[\]\s,+]*")  # stops before [reg+idx*8] / +10h (#184974)


def masked(ins):
    """addresses / relocated targets (6+ hex digits), $LN labels, anon-namespace ids and local-static owners masked"""
    return [re.sub(r"\b[0-9A-F]{6,}h?\b", "X", _LSTATIC.sub(r"\1LOCALSTATIC", re.sub(r"\$LN\d+", "$LN", i))) for i in ins]


class FuncMap(dict):
    """{function: masked instructions}; .statics = {function: real local-static symbols it references}"""
    statics = None


def dumpbin_funcs(text):
    """dumpbin /disasm listing -> {function: masked instructions} ($LN labels fold into the enclosing function)"""
    d, cur = {}, None
    for line in text.splitlines():
        m = re.match(r"^(\?\S+|\w[\w@$?]*) \(|^(\S+):\s*$", line)
        if m and not line.startswith(" ") and not re.match(r"^\$LN\d+:", line):
            cur = re.sub(r"A0x[0-9a-f]{8}", "A0x#", m.group(1) or m.group(2))
            d.setdefault(cur, [])
            continue
        if cur and _ADDR.match(line):
            d[cur].append(re.sub(r"A0x[0-9a-f]{8}", "A0x#", _ADDR.sub("", line).strip()))
    fm = FuncMap({k: masked(v) for k, v in d.items() if v})
    fm.statics = {k: {m.group(0) for i in v for m in _LSTATIC.finditer(i)} for k, v in d.items() if v}
    return fm


def disasm(obj, setup):
    r = _run(f'dumpbin /nologo /disasm "{obj}"', setup)
    if r.returncode:
        raise RuntimeError(f"dumpbin failed on {obj}: {r.stderr[-500:]}")
    return dumpbin_funcs(r.stdout)


def _plain(sym):
    """`?OnTail@@YAXPEAX@Z` -> OnTail, `?Fn@?A0x#@@...` -> Fn, `Fn` -> Fn"""
    return re.match(r"\??([A-Za-z_]\w*)", sym).group(1) if re.match(r"\??[A-Za-z_]", sym) else sym


def _scope_key(sym):
    """the same entity across a move between block and file scope: `??0Tr@?1??Fn@?A0x#@m@@YAXXZ@QEAA@XZ` and
    `??0Tr@?A0x#@m@@QEAA@XZ` -> ('??0', 'Tr'); `??__Fpool@?BB@??Fn...` and `??__Fpool@?O@??Fn...` -> ('??__F', 'pool')"""
    m = re.match(r"(\?\?(?:\d|__[A-Z])|\?)([A-Za-z_]\w*)@", sym)
    return (m.group(1), m.group(2)) if m else None


def digest(ins):
    """hash of a function's masked instructions, for a split proof's CODEGEN_REVIEWED pins"""
    return hashlib.sha256("\n".join(ins).encode()).hexdigest()[:16]


def compare(fb, fn, reviewed=None):
    """per-object function maps -> report: differ / gone / new (non-helper) / helper calls / renamed / reviewed.
    reviewed = {"obj:Fn": (base digest, split digest)}: a difference a human read instruction by instruction and found
    behavior-preserving; it passes only while both sides still hash to exactly those values."""
    rep = {"fns": 0, "differ": [], "gone": [], "new": [], "helpers": [], "calls": [], "renamed": [], "reviewed": []}
    reviewed = reviewed or {}
    allb = {k for o in fb.values() for k in o}
    for o in sorted(set(fb) | set(fn)):
        b, n = fb.get(o, {}), fn.get(o, {})
        rep["fns"] += len(b)
        for k in b:
            if k not in n or b[k] == n[k]:
                continue
            name = f"{o}:{_plain(k)}"
            if reviewed.get(name) == (digest(b[k]), digest(n[k])):
                rep["reviewed"].append(name)
            else:
                rep["differ"].append(f"{name} [{digest(b[k])}->{digest(n[k])}]")
        # owners are masked, so each function must still use as many distinct local statics, and the object as many
        sb, sn = getattr(b, "statics", None) or {}, getattr(n, "statics", None) or {}
        rep["differ"] += [f"{o}:{_plain(k)} (local statics {len(sb.get(k, ()))}->{len(sn.get(k, ()))})"
                          for k in b if k in n and b[k] == n[k] and len(sb.get(k, ())) != len(sn.get(k, ()))]
        tb, tn = set().union(set(), *sb.values()), set().union(set(), *sn.values())
        if len(tb) != len(tn):
            rep["differ"].append(f"{o}: distinct local statics {len(tb)}->{len(tn)}")
        # a function that only moved between block and file scope (same kind + name, identical code) is a rename, not gone
        fresh = [k for k in n if k not in b]
        for k in [k for k in b if k not in n]:
            twins = [x for x in fresh if _scope_key(x) and _scope_key(x) == _scope_key(k) and n[x] == b[k]]
            if len(twins) == 1:
                rep["renamed"].append(f"{o}:{_scope_key(k)[1]}"); fresh.remove(twins[0])
            else:
                rep["gone"].append(f"{o}:{_plain(k)}")
        rep["helpers"] += [k for k in fresh if k not in allb]
    helpers = {_plain(h) for h in rep["helpers"]}
    for o, n in fn.items():
        for k, ins in n.items():
            for i in ins:
                m = re.match(r"(?:call|jmp)\s+(\S+)", i)
                if m and _plain(m.group(1).lstrip("*")) in helpers and _plain(k) not in helpers:
                    rep["calls"].append(f"{o}:{_plain(k)} -> {_plain(m.group(1))}")
    return rep


# ---------------------------------------------------------------- the gate
def codegen_gate(base, split, mod, cwd=None, keep=False, reviewed=None):
    """compile base and split with build.bat's own flags; 0 = same code, 1 = differs / not run. Prints one line."""
    top = Path(_git("rev-parse", "--show-toplevel", cwd=cwd).strip())
    setup = msvc_setup(top)
    label = f"({base[:9]}..{split[:9] if split != '.' else 'working tree'})"
    if setup is None or os.name != "nt":
        print(f"codegen ({mod}, build.bat flags): NOT RUN, no MSVC on this machine (set N3_MSVC_SETUP): FAILED {label}")
        return 1
    work = Path(tempfile.mkdtemp(prefix="cg-"))
    try:
        res, roots = {}, {}
        changed = set(_git("diff", "--name-only", base, *([split] if split != "." else []), "--", "mod", cwd=top).split())
        for side, rev in (("base", base), ("split", split)):
            roots[side] = tree(rev, work / side, top)
        # a TU whose source and quoted-include closure are byte-identical in both trees compiles to the same object
        cs = build_bat_compiles((roots["split"] / "mod" / mod / "build.bat").read_text(encoding="utf-8", errors="replace"))
        cb = build_bat_compiles((roots["base"] / "mod" / mod / "build.bat").read_text(encoding="utf-8", errors="replace"))
        if cs != cb:
            print(f"codegen ({mod}): build.bat compile lines differ between base and split: FAILED {label}")
            return 1
        only = {src for _, srcs in cs for src in srcs
                if any(f in changed for f in includes(roots["base"], mod, src) | includes(roots["split"], mod, src))}
        for side in ("base", "split"):
            objs = compile_objs(roots[side], mod, cs, work / f"obj_{side}", setup, only)
            with ThreadPoolExecutor(6) as ex:
                res[side] = dict(zip(objs, ex.map(lambda p: disasm(p, setup), objs.values())))
        rep = compare(res["base"], res["split"], reviewed)
    except RuntimeError as e:
        print(f"codegen ({mod}, build.bat flags): ERROR {e}: FAILED {label}")
        return 1
    finally:
        if not keep:
            shutil.rmtree(work, ignore_errors=True)
    bad = rep["differ"] or rep["gone"] or rep["calls"]
    print(f"codegen ({mod}, build.bat flags): {len(only)} TUs touched, {rep['fns']} functions, differ {rep['differ'][:6]}, gone {rep['gone'][:6]}, "
          f"helper calls {rep['calls'][:6]}, renamed {rep['renamed'][:6]}, reviewed {rep['reviewed'][:6]}: {'SAME CODE' if not bad else 'CHANGED'} {label}")
    return 1 if bad else 0


def gate_mod(paths, cwd=None):
    """the MSVC-built DLL a proof's src paths name (mod/<Mod>/src), or None (Training / other: not this gate)"""
    top = Path(_git("rev-parse", "--show-toplevel", cwd=cwd).strip())
    for p in paths or ():
        m = re.match(r"mod/([^/]+)", str(p).replace("\\", "/"))
        if m and uses_msvc(top / "mod" / m.group(1)):
            return m.group(1)
    return None


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    sys.exit(codegen_gate(sys.argv[1], sys.argv[2], sys.argv[3]))
