r"""split_recut.py - #163114 codegen proof of a recut MSVC-mod split (EngineFix, BossRematch, CamKiProbe; offline, no game).

The MSVC twin of Training's tests/split_recut_check.py (#162913). History stays as it is; a merged split that changes
machine code (split_codegen gate CHANGED) is recut on the current tip: helpers made __forceinline, or the cut undone.
The proof of a recut: the recut tree compiles to the same code, function by function, as the SAME tree with the
original split(s) undone (each split commit's diff of the given paths reverse-applied, newest first, with a 3-way merge
onto the recut's parent). When the recut source of those paths is byte-identical to that unsplit tree (split fully
undone) that is SAME SOURCE, so SAME CODE; otherwise split_codegen.codegen_gate compiles both with build.bat's flags.

    py -I mod/shared/split_recut.py MOD SPLIT[,SPLIT2...] PATH[,PATH2...] [--rev R]
      MOD    Nioh3EngineFix | Nioh3BossRematch | Nioh3CamKiProbe
      SPLIT  original split commit(s), newest first when several split the same code
      PATH   repo paths the split(s) changed (only these are reverse-applied)
      --rev  the recut commit (unsplit base = R^1); default: the working tree (unsplit base = HEAD)
Exit 0 = SAME CODE.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import split_codegen  # noqa: E402


def _git(*a, cwd=None, inp=None):
    r = subprocess.run(["git", *a], cwd=cwd, input=inp, capture_output=True)
    if r.returncode:
        raise RuntimeError(f"git {' '.join(a)}: {r.stderr.decode('utf-8', 'replace').strip()}")
    return r.stdout


def unsplit_commit(splits, paths, parent, top, work, rebuild=None):
    """a local (unreferenced) commit = parent with each split's diff of paths reverse-applied; its sha.
    rebuild(path, text) -> text: a path whose reverse diff conflicts with later edits inside the split code (#163154:
    PJ port f795b971a edited psojournal Start / OpenJournal after their splits) is taken from parent with the split
    undone by the split proof itself (each helper call -> its body, helpers removed); one split only."""
    wt = work / "unsplit"
    _git("worktree", "add", "-q", "--detach", str(wt), parent, cwd=top)
    try:
        for s in splits:
            for path in paths:
                rev = _git("diff", "--binary", s, s + "^1", "--", path, cwd=top)
                if not rev.strip():
                    continue
                try:
                    _git("apply", "-3", "--index", cwd=wt, inp=rev)
                    continue
                except RuntimeError:  # conflicted: back to parent's text + the splits already undone
                    _git("checkout", "-q", "HEAD", "--", path, cwd=wt)
                    for done in splits[:splits.index(s)]:
                        d = _git("diff", "--binary", done, done + "^1", "--", path, cwd=top)
                        if d.strip():
                            _git("apply", "-3", "--index", cwd=wt, inp=d)
                try:  # #163153: a later unrelated edit next to the split moved its context lines; 1 line of context still
                    _git("apply", "-C1", "--index", cwd=wt, inp=rev)  # places every hunk exactly
                    continue
                except RuntimeError:
                    if rebuild is None or len(splits) != 1:
                        raise
                # #163154: later edits INSIDE the split code: the split proof's own rebuild of parent's text
                text = _git("show", f"{parent}:{path}", cwd=top).decode("utf-8").replace("\r\n", "\n")
                (wt / path).write_bytes(rebuild(path, text).encode("utf-8"))
                _git("add", "--", path, cwd=wt)
                print(f"recut: {path.rsplit('/', 1)[-1]}: {s[:9]}'s reverse diff conflicts with later edits; "
                      f"unsplit = parent with the split proof's rebuild (helpers inlined, removed)")
        _git("-c", "user.name=split_recut", "-c", "user.email=split_recut@localhost", "commit", "-q", "--allow-empty",
             "--no-verify", "-m", "unsplit " + ",".join(x[:9] for x in splits), cwd=wt)
        return _git("rev-parse", "HEAD", cwd=wt).decode().strip()
    finally:
        _git("worktree", "remove", "--force", str(wt), cwd=top)


def _blob(rev, path, top):
    """blob id of path at rev; rev '.' = the working-tree file through git's clean filters (eol), like git diff sees it"""
    if rev == ".":
        r = subprocess.run(["git", "hash-object", "--", path], cwd=top, capture_output=True)
    else:
        r = subprocess.run(["git", "rev-parse", "-q", "--verify", f"{rev}:{path}"], cwd=top, capture_output=True)
    return r.stdout.strip() if r.returncode == 0 else None


def recut_rev(proof, paths, cwd=None):
    """the rev a proof's recut check judges: the working tree while paths have uncommitted changes, else the newest
    commit on HEAD tagged '[recut <proof>]' (the recut commit), else the working tree"""
    top = _git("rev-parse", "--show-toplevel", cwd=cwd).decode().strip()
    if _git("status", "--porcelain", "--", *paths, cwd=top).strip():
        return "."
    c = _git("log", "-1", "--format=%H", "--fixed-strings", "--grep", f"[recut {proof}]", "HEAD", cwd=top).decode().strip()
    return c or "."


def recut_gate(mod, splits, paths, rev=".", cwd=None, rebuild=None):
    """0 = the recut equals the unsplit code (SAME SOURCE or SAME CODE); 1 = differs / could not run. Prints one line."""
    top = Path(_git("rev-parse", "--show-toplevel", cwd=cwd).decode().strip())
    parent = "HEAD" if rev == "." else rev + "^1"
    label = f"({','.join(s[:9] for s in splits)} undone on {parent if rev == '.' else rev[:9] + '^1'} vs {'working tree' if rev == '.' else rev[:9]})"
    work = Path(tempfile.mkdtemp(prefix="recut-"))
    try:
        base = unsplit_commit(splits, paths, _git("rev-parse", parent, cwd=top).decode().strip(), top, work, rebuild)
    except RuntimeError as e:
        print(f"recut ({mod}): ERROR {e}: FAILED {label}")
        return 1
    finally:
        shutil.rmtree(work, ignore_errors=True)
    same = [p for p in paths if _blob(base, p, top) == _blob(rev, p, top)]
    if len(same) == len(paths):
        print(f"recut ({mod}): {len(paths)} files byte-identical to the unsplit tree (split undone): SAME SOURCE, SAME CODE {label}")
        return 0
    print(f"recut ({mod}): {len(paths) - len(same)} of {len(paths)} files differ from the unsplit tree: codegen gate {label}")
    return split_codegen.codegen_gate(base, rev, mod, top)


def proof_recut(proof_file, mod, splits, paths):
    """#163151: a split proof whose split was recut (a HEAD commit tagged '[recut <proof name>]') is proven by the recut
    check instead of its token proof; None = not recut (run the token proof), else recut_gate's exit code"""
    name = Path(proof_file).name
    top = _git("rev-parse", "--show-toplevel", cwd=os.path.dirname(os.path.abspath(proof_file))).decode().strip()
    if not _git("log", "-1", "--format=%H", "--fixed-strings", "--grep", f"[recut {name}]", "HEAD", cwd=top).strip():
        return None
    rev = recut_rev(name, paths, top)
    print(f"{name}: split recut (#163151): recut check {rev[:9] if rev != '.' else 'working tree'}")
    return recut_gate(mod, splits, paths, rev, top)


def proof_recut_auto(proof_file, mod):
    """#163859: proof_recut for a proof without RECUT_SPLITS / RECUT_PATHS (the BossRematch proofs recut in #163153):
    splits/paths come from the base..split the proof records, the same rule split_codegen_audit.recut_spec uses.
    None = not recut (run the token proof), else recut_gate's exit code. Called before the proof parses its arguments,
    so a recut proof needs none (suite runners call every proof with no arguments)."""
    import split_bind
    import split_codegen_audit as aud
    name = Path(proof_file).name
    top = _git("rev-parse", "--show-toplevel", cwd=os.path.dirname(os.path.abspath(proof_file))).decode().strip()
    if not _git("log", "-1", "--format=%H", "--fixed-strings", "--grep", f"[recut {name}]", "HEAD", cwd=top).strip():
        return None
    text = Path(proof_file).read_text(encoding="utf-8", errors="replace")
    base, split = aud.recorded(text)
    if base and not split:
        split = split_bind.own_split(base, top, script=proof_file)
    if not base or not split:
        print(f"{name}: split recut but no recorded base/split (base {base}, split {split}): FAILED")
        return 1
    splits, paths = aud.recut_spec(text, base, split, mod)
    return proof_recut(proof_file, mod, splits, paths)


def main(argv):
    rev = "."
    if "--rev" in argv:
        i = argv.index("--rev")
        rev = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    if len(argv) != 4:
        print(__doc__)
        return 2
    return recut_gate(argv[1], argv[2].split(","), argv[3].split(","), rev)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
