r"""split_recut_check.py - #162913 codegen proof of a recut Training split (offline, no game).

#162762 found 37 merged Training splits that change machine code under build.bat's flags (split_codegen_audit.py).
History stays as it is; each split is recut on the current tip (helpers made always_inline, or the cut undone). The proof
of a recut: the recut tree must compile to the same code, function by function, as the SAME tree with the original split
undone (the split commit's src diff reverse-applied with a 3-way merge onto the recut's parent). That is: the recut code
equals the unsplit code in today's context.

    py -I tests/split_recut_check.py SPLIT [--rev R]
      SPLIT  proof name (split_proof_X.py / X) or the original split commit
      --rev  the recut commit (base = R^1 with SPLIT undone); default: the working tree (base = HEAD with SPLIT undone)
      -vN    print the first N lines of the asm diff of up to 2 differing functions
Exit 0 = SAME CODE.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import REPO, asm_funcs, tr_asm, tr_tree  # noqa: E402

REL = "mod/Nioh3Training/tests/"
SRC = "mod/Nioh3Training/src"
SHOW = 0


def git(*a, cwd=REPO, inp=None, check=True):
    r = subprocess.run(["git"] + list(a), cwd=cwd, input=inp, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if check and r.returncode:
        sys.exit(f"git {' '.join(a)}: {r.stderr.strip()}")
    return r.stdout.strip()


def split_of(arg):
    """proof name or commit -> original split commit (the commit that added split_proof_X.py)"""
    name = arg if arg.startswith("split_proof_") else f"split_proof_{arg.removesuffix('.py')}.py"
    if not name.endswith(".py"):
        name += ".py"
    c = git("log", "--diff-filter=A", "--format=%H", "-1", "--", REL + name, check=False)
    return c or git("rev-parse", arg + "^{commit}")


def unsplit_tree(split, parent, work):
    """parent with split's src change reverse-applied (3-way); returns the Nioh3Training dir of a temp worktree"""
    wt = work / "unsplit"
    git("worktree", "add", "-q", "--detach", str(wt), parent)
    rev = subprocess.run(["git", "diff", "--binary", split, split + "^1", "--", SRC], cwd=REPO, capture_output=True, check=True).stdout
    r = subprocess.run(["git", "apply", "-3", "--index"], cwd=wt, input=rev, capture_output=True)  # bytes: CRLF sources
    conf = git("diff", "--name-only", "--diff-filter=U", cwd=wt, check=False)
    if r.returncode or conf:
        sys.exit(f"undo of {split[:9]} does not apply on {parent[:9]}: {(r.stderr.decode(errors='replace') or conf).strip()[:800]}")
    return wt / "mod" / "Nioh3Training"


def main():
    global SHOW
    a = [x for x in sys.argv[1:] if not x.startswith("-v")]
    SHOW = next((int(x[2:] or 60) for x in sys.argv[1:] if x.startswith("-v")), 0)
    rev = None
    if "--rev" in a:
        i = a.index("--rev")
        rev = git("rev-parse", a[i + 1] + "^{commit}")
        a = a[:i] + a[i + 2:]
    if len(a) != 1:
        sys.exit(__doc__)
    split = split_of(a[0])
    parent = git("rev-parse", (rev + "^1") if rev else "HEAD")
    work = Path(tempfile.mkdtemp(prefix="trrc-"))
    try:
        base = unsplit_tree(split, parent, work)
        new = tr_tree(rev, work / "recut") if rev else REPO / "mod" / "Nioh3Training"
        fb, fn = asm_funcs(tr_asm(base, work / "unsplit.s")), asm_funcs(tr_asm(new, work / "recut.s"))
        d = sorted(k for k in fb if k in fn and fb[k] != fn[k])
        gone, newf = sorted(set(fb) - set(fn)), sorted(set(fn) - set(fb))
        ok = not (d or gone or newf)
        print(f"recut of {split[:9]} ({rev[:9] if rev else 'working tree'} vs {parent[:9]} with the split undone): "
              f"{len(fb)}/{len(fn)} fns: " + ("SAME CODE" if ok else f"DIFFERS differ {d} gone {gone} new {newf}"))
        if not ok and SHOW:
            import difflib
            for k in d[:2]:
                print(f"--- {k} ({len(fb[k])} vs {len(fn[k])} instrs)")
                print(chr(10).join(list(difflib.unified_diff(fb[k], fn[k], "unsplit", "recut", n=2, lineterm=""))[:SHOW]))
        return 0 if ok else 1
    finally:
        git("worktree", "remove", "--force", str(work / "unsplit"), check=False)
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
