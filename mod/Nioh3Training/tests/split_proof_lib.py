"""Shared helpers for the rw/tr-*-160251 function-split proofs (offline, no game).

Each tests/split_proof_<name>.py rebuilds the original long function from the split helpers (undoing only the
call / parameter glue) and checks that its C token stream equals the base revision's function exactly.
Comments and whitespace are ignored; every statement, expression and their order must match.
"""
import atexit
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

TRAINING = Path(__file__).resolve().parents[1]
REPO = TRAINING.parents[1]

import sys as _sys  # noqa: E402
_sys.path.insert(0, str(REPO / "mod" / "shared"))
from split_bind import bind, recheck, binding_gate as _binding_gate  # noqa: E402,F401  arg-binding: helper body with parameters bound to the call's arguments


_QG_DONE = []


def quiet_gate():
    """#162294: before the first compile of this process, wait while a live fps measurement holds a *_measuring.lock
    (uo tools/harness/quiet.py wait-lock: waits, exit 11 after QG_LOCK_WAIT_MIN, default 120). QG_BUILD_NOWAIT=1 skips;
    no uo checkout = no wait. Exit 11 stops the proof instead of compiling into a measurement. MSVC proofs are gated by
    the PC's tools/msvc/setup_x64.bat wrapper; zig proofs come through zig_cc, so they are gated here."""
    import os
    if _QG_DONE or os.environ.get("QG_BUILD_NOWAIT") == "1":
        return
    uo = Path(os.environ.get("UO_ROOT") or Path.home() / "universal-optimizer")
    q = uo / "tools" / "harness" / "quiet.py"
    if q.exists():
        rc = subprocess.run([sys.executable, "-I", str(q), "wait-lock"]).returncode
        if rc == 11:
            sys.exit("quiet gate: an fps measurement still holds the measuring lock - not compiling (QG_BUILD_NOWAIT=1 overrides)")
    _QG_DONE.append(1)


def zig_cc(args, cwd):
    """`python -m ziglang cc ARGS` in cwd with a fresh zig cache for this call only. On a cache hit zig replays the object
    and prints no warnings at all, so a reused cache made the split side count 0 warnings against the base's 2
    (#162119, #162128, #162155). Every warnings compile of a split proof goes through here."""
    import os
    quiet_gate()
    cache = tempfile.mkdtemp(prefix="zigcache-")
    try:
        return subprocess.run([sys.executable, "-m", "ziglang", "cc"] + list(args), cwd=cwd, capture_output=True, text=True,
                              errors="replace", env=dict(os.environ, ZIG_LOCAL_CACHE_DIR=cache, ZIG_GLOBAL_CACHE_DIR=cache))
    finally:
        shutil.rmtree(cache, ignore_errors=True)


def build_bat_flags():
    """#162762: the zig cc flags of build.bat's training.c line, read from build.bat itself so every proof compiles exactly
    as the shipped .asi (no -g0 or other extras: -g0 hid an SEH nop that the real debug-info build has, #162682).
    -shared is dropped (a proof compiles one TU with -c / -S); the link inputs after the output are not compile flags."""
    for line in (TRAINING / "build.bat").read_text(encoding="utf-8", errors="replace").splitlines():
        a = line.split()
        if "ziglang" in a and "src/training.c" in a:
            return [f for f in a[a.index("cc") + 1:a.index("src/training.c")] if f != "-shared"]
    raise SystemExit("build.bat: no 'ziglang cc ... src/training.c' line")


TR_CFLAGS = build_bat_flags()


def tr_warnings(tree, obj, tag):
    """sorted, line-number-free warnings of compiling src/training.c in tree (fresh zig cache); exits on a compile error"""
    r = zig_cc(TR_CFLAGS + ["-c", "src/training.c", "-o", str(obj)], tree)
    out = r.stdout + r.stderr
    if r.returncode:
        sys.exit(f"compile failed ({tag})\n{out[-3000:]}")
    return sorted(re.sub(r":\d+:\d+:", ":L:", re.sub(r"^.*?src[\\/]", "", l)).strip() for l in out.splitlines() if "warning:" in l)


def bound_body(src, helper, call):
    """helper body for an inlining rebuild, each parameter replaced by its call-site argument (split_bind.bind), so a
    call whose arguments reach the wrong parameters no longer rebuilds the base function."""
    return bind(func_text(src, helper), call)


def strip_comments(s):
    out, i, n = [], 0, len(s)
    while i < n:
        if s.startswith("//", i):
            j = s.find("\n", i)
            i = n if j < 0 else j
        elif s.startswith("/*", i):
            j = s.find("*/", i + 2)
            out.append(" ")
            i = n if j < 0 else j + 2
        elif s[i] in "\"'":
            q, j = s[i], i + 1
            while j < n and s[j] != q:
                j += 2 if s[j] == "\\" else 1
            out.append(s[i:j + 1])
            i = j + 1
        else:
            out.append(s[i])
            i += 1
    return "".join(out)


_TOK = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|\S')


def tokens(s):
    return _TOK.findall(strip_comments(s))


def functions(text):
    """[(name, first line, last line)] of top-level function definitions (1-based, inclusive)."""
    lines = strip_comments(text).split("\n")
    # strip_comments keeps line count for // comments but /* */ blocks collapse: map with the raw text instead
    if len(lines) != text.count("\n") + 1:
        lines = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
        lines = re.sub(r"//[^\n]*", "", lines).split("\n")
    res, depth, name, start = [], 0, None, 0
    for ln, l in enumerate(lines, 1):
        if depth == 0 and l.strip().startswith("#"):
            continue
        for ch in re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '""', l):
            if ch == "{":
                if depth == 0:
                    back = " ".join(lines[max(0, ln - 6):ln])
                    pre = back[:back.rfind("{")]
                    m = None
                    for m in re.finditer(r"([A-Za-z_]\w*)\s*\(", pre):
                        pass
                    ok = m and re.search(r"\)\s*$", pre.rstrip()) and m.group(1) not in ("if", "for", "while", "switch", "sizeof", "return")
                    name, start = (m.group(1), ln) if ok else (None, 0)
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0 and name:
                    res.append((name, start, ln))
                    name = None
    return res


def func_text(text, name):
    lines = text.split("\n")
    for nm, a, b in functions(text):
        if nm == name:
            return "\n".join(lines[a - 1:b])
    raise KeyError(name)


def base_text(rev, rel):
    return subprocess.run(["git", "show", f"{rev}:{rel}"], cwd=REPO, check=True, capture_output=True, text=True, encoding="utf-8").stdout


def compare(label, base_fn, rebuilt):
    tb, tr = tokens(base_fn), tokens(rebuilt)
    if tb == tr:
        print(f"{label}: IDENTICAL ({len(tb)} tokens)")
        return 0
    i = next((k for k, (x, y) in enumerate(zip(tb, tr)) if x != y), min(len(tb), len(tr)))
    print(f"{label}: DIFFER at token {i} (base {len(tb)}, rebuilt {len(tr)})\n  base   : {' '.join(tb[max(0, i - 8):i + 8])}\n  rebuilt: {' '.join(tr[max(0, i - 8):i + 8])}")
    return 1


_CACHE = {}


def cached_text(rev, rel):
    """base_text, read once per (rev, file): the pinned proofs re-read the split commit's file in every tamper check."""
    if (rev, rel) not in _CACHE:
        _CACHE[rev, rel] = base_text(rev, rel)
    return _CACHE[rev, rel]


def run_dir(parent, prefix):
    """A fresh scratch dir under parent (e.g. mod/<x>/build) for this run only, removed at exit: parallel runs never share files."""
    Path(parent).mkdir(parents=True, exist_ok=True)
    d = Path(tempfile.mkdtemp(prefix=prefix + "-", dir=parent))
    atexit.register(shutil.rmtree, d, ignore_errors=True)
    return d


def binding_gate(rev, paths=("mod/Nioh3Training/src",)):
    """split_bind.binding_gate of rev -> working tree (every call to a helper new since rev bound to the helper's
    parameters and aligned with the base function). Returns the failure count."""
    return _binding_gate(rev, ".", paths, cwd=REPO)


def tr_tree(rev, dest):
    """the files training.c includes, at rev, extracted under dest (replaced); returns dest/mod/Nioh3Training"""
    import io
    import tarfile
    dest = Path(dest)
    if dest.exists():
        shutil.rmtree(dest)
    tops = subprocess.run(["git", "ls-tree", "--name-only", rev, "mod/"], cwd=REPO, check=True, capture_output=True, text=True).stdout.split()
    paths = ["mod/Nioh3Training/src", "mod/Nioh3Training/style", "mod/Nioh3BossRematch/src", "mod/shared", "mod/settings"]
    paths = [p for p in paths + [t for t in tops if t.endswith(".h")]
             if subprocess.run(["git", "cat-file", "-e", f"{rev}:{p}"], cwd=REPO).returncode == 0]
    tar = subprocess.run(["git", "archive", rev] + paths, cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(dest, filter="data")
    return dest / "mod" / "Nioh3Training"


def tr_asm(tree, out):
    """training.c of tree compiled to assembly with build.bat's exact flags (TR_CFLAGS: debug info kept as shipped)"""
    r = zig_cc(TR_CFLAGS + ["-S", "src/training.c", "-o", str(out)], tree)
    if r.returncode:
        sys.exit(f"asm compile failed ({tree})\n{(r.stdout + r.stderr)[-3000:]}")
    return Path(out)


_STATIC = re.compile(r"\b[A-Za-z_]\w*\.([A-Za-z_]\w*)\b")


def asm_funcs(path):
    """function label -> instruction lines. Local labels and string/constant pool names masked, directives dropped, and a
    function-static's owner prefix (Fn.name) masked, so a static that moved with its block into an inlined helper still
    compares equal. Labels without instructions (data) are left out."""
    F, cur = {}, None
    for line in Path(path).read_text(errors="replace").splitlines():
        m = re.match(r"^([A-Za-z_][\w.$]*):", line)
        if m:
            cur = m.group(1)
            F.setdefault(cur, [])
            continue
        x = re.sub(r"#.*", "", line).strip()
        if cur is None or not x or x.startswith("."):
            continue
        x = re.sub(r"\.(LBB|Ltmp|LJTI|LCPI)\d+(_\d+)?", ".L", x)
        x = re.sub(r"\$ehgcr_\d+_\d+", "$ehgcr", x)  # SEH catch-return labels carry the function's number in the TU
        x = re.sub(r"(\.L\.str|__unnamed_|\.Lswitch\.table\.)[\w.]*", "STR", x)
        F[cur].append(_STATIC.sub(r"S.\1", x))
    return {k: v for k, v in F.items() if v}


def tr_codegen(base_tree, new_tree, out, helpers=(), show=()):
    """#162762 codegen gate: training.c of base and split built to assembly with build.bat's exact flags; no function may
    differ, vanish or appear, and the split may not call a helper. Returns (fails 0/1, report dict)."""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    sb, sn = tr_asm(base_tree, out / "base.s"), tr_asm(new_tree, out / "new.s")
    fb, fn = asm_funcs(sb), asm_funcs(sn)
    rep = {"fns": (len(fb), len(fn)), "differ": sorted(k for k in fb if k in fn and fb[k] != fn[k]),
           "gone": sorted(set(fb) - set(fn)), "new": sorted(set(fn) - set(fb)), "calls": []}
    if helpers:
        rep["calls"] = re.findall(r"call\w*\s+\*?(?:" + "|".join(helpers) + r")\b", sn.read_text(errors="replace"))
    for k in show:
        print(f"  asm {k}: base {len(fb.get(k, []))} split {len(fn.get(k, []))} instrs: {'IDENTICAL' if fb.get(k) == fn.get(k) else 'DIFFER'}")
    print(f"  asm training.c (build.bat flags): {len(fb)} fns base, {len(fn)} split, differ {rep['differ'][:8]}, "
          f"gone {rep['gone'][:8]}, new {rep['new'][:8]}, helper calls {len(rep['calls'])}")
    bad = bool(rep["differ"] or rep["gone"] or rep["new"] or rep["calls"])
    print("SAME CODE, NO HELPER CALLS" if not bad else "CODEGEN DIFFERS")
    return int(bad), rep
