r"""split_codegen_audit.py - #162762 codegen re-check of every Training split proof (offline, no game).

The older tests/split_proof_*.py prove C token identity (and some compiled with -g0). This re-checks each one's machine
code: for every split_proof_*.py here, split = the commit that added the proof (each Training split commit carries its
proof and the src change), base = that commit's first parent. training.c of both is compiled to assembly with build.bat's exact flags
(split_proof_lib.TR_CFLAGS, read from build.bat: debug info kept as shipped) and every function's instruction stream is
compared (split_proof_lib.tr_codegen). Prints one line per proof and a final list of the proofs whose code differs.
#162913: a split that was recut (a later commit whose message holds "[recut split_proof_X.py]") is judged by its recut:
split_recut_check.py --rev <recut> (recut tree vs its parent with the original split undone, every function's asm).

    py -I tests/split_codegen_audit.py [-j 4] [proof name substrings...]
"""
import hashlib
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import REPO, asm_funcs, tr_asm, tr_tree  # noqa: E402

TESTS = Path(__file__).resolve().parent
REL = "mod/Nioh3Training/tests/"


def git(*a):
    return subprocess.run(["git"] + list(a), cwd=REPO, check=True, capture_output=True, text=True, encoding="utf-8").stdout.strip()


def split_commit(name):
    """the commit that added the proof = the split commit (each TR split commit carries its own proof); it must change src"""
    c = git("log", "--diff-filter=A", "--format=%H", "-1", "--", REL + name)
    return c if c and git("diff", "--name-only", f"{c}^1", c, "--", "mod/Nioh3Training/src") else None


def main():
    args, jobs = [a for a in sys.argv[1:] if a != "--list"], 4
    if "-j" in args:
        i = args.index("-j")
        jobs = int(args[i + 1])
        args = args[:i] + args[i + 2:]
    def recut_of(name):
        return git("log", "-1", "--format=%H", "--fixed-strings", f"--grep=[recut {name}]", "HEAD")

    proofs, recuts = [], []
    for p in sorted(TESTS.glob("split_proof_*.py")):
        if p.name == "split_proof_lib.py" or (args and not any(a in p.name for a in args)):
            continue
        sc = split_commit(p.name)
        rc = recut_of(p.name)
        if rc:
            recuts.append((p.name, rc))
            continue
        proofs.append((p.name, sc and git("rev-parse", sc + "^1"), sc))
    if "--list" in sys.argv:
        for x in proofs + recuts:
            print(x)
        return 0
    chk = TESTS / "split_recut_check.py"

    def recheck(x):
        r = subprocess.run([sys.executable, "-I", str(chk), x[0], "--rev", x[1]], capture_output=True, text=True, errors="replace")
        return x[0], x[1], r.returncode, (r.stdout + r.stderr).strip().splitlines()[-1:] or [""]

    with ThreadPoolExecutor(max(1, jobs // 2)) as ex:
        RC = list(ex.map(recheck, recuts))
    differ = []
    for name, rc, code, last in RC:
        print(f"{name}: recut {rc[:9]}: {last[0]}")
        if code:
            differ.append(f"{name} (recut {rc[:9]} differs)")
    work = Path(tempfile.mkdtemp(prefix="trcg-", dir=TESTS.parent / "build" if (TESTS.parent / "build").exists() else None))
    revs = sorted({r for _, a, b in proofs for r in (a, b) if r})

    def asm(rev):
        tree = tr_tree(rev, work / rev[:10])
        s = tr_asm(tree, work / f"{rev[:10]}.s")
        f = {k: hashlib.sha1("\n".join(v).encode()).hexdigest() for k, v in asm_funcs(s).items()}
        shutil.rmtree(tree.parents[1], ignore_errors=True)
        s.unlink()
        return rev, f

    with ThreadPoolExecutor(jobs) as ex:
        A = dict(ex.map(asm, revs))
    for name, rev, sc in proofs:
        if not rev or not sc:
            print(f"{name}: SKIP (base {rev}, split commit {sc})")
            differ.append(name + " (no base/split found)")
            continue
        fb, fn = A[rev], A[sc]
        d = sorted(k for k in fb if k in fn and fb[k] != fn[k])
        gone, new = sorted(set(fb) - set(fn)), sorted(set(fn) - set(fb))
        src = git("diff", "--stat", rev, sc, "--", "mod/Nioh3Training/src").splitlines()
        ok = not (d or gone or new)
        print(f"{name}: base {rev[:9]} split {sc[:9]} ({len(src) - 1 if src else 0} src files): "
              + ("SAME CODE" if ok else f"DIFFERS differ {d} gone {gone} new {new}"))
        if not ok:
            differ.append(f"{name} ({', '.join(d + ['-' + g for g in gone] + ['+' + n for n in new])})")
    shutil.rmtree(work, ignore_errors=True)
    n = len(proofs) + len(recuts)
    print(f"{n} proofs ({len(recuts)} recut), {n - len(differ)} same code, {len(differ)} differ")
    for x in differ:
        print("  DIFFERS", x)
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
