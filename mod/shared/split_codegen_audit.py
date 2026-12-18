r"""split_codegen_audit.py - #162956 codegen audit of every merged EngineFix / BossRematch / CamKiProbe split proof.

For each mod/<Mod>/tests/split_proof_*.py: base = the revision the proof records (REV/BASE default, `_REC`, usage line),
split = the revision it records, else the first commit after base that touched the proof (split_bind.own_split). Both are
compiled with the DLL's own build.bat flags (split_codegen.codegen_gate, MSVC; only TUs whose include closure changed)
and every function's instruction stream compared. Prints SAME CODE / CHANGED per proof and per-DLL counts.
Training is audited by mod/Nioh3Training/tests/split_codegen_audit.py (#162762), not here.
#163153: a split that was recut (a later HEAD commit whose message holds "[recut split_proof_X.py]") is judged by its
recut: split_recut.recut_gate --rev <recut> (recut tree vs its parent with the original split(s) undone). Splits/paths =
the proof's RECUT_SPLITS / RECUT_PATHS lists when it has them, else the base..split commits and files under mod/<Mod>/src.

    py -I mod/shared/split_codegen_audit.py [--list] [Mod ...] [proof-name substrings ...]
    --list   only print each proof's base..split and the TUs it touches (runs without MSVC)
"""
import io
import re
import sys
from contextlib import redirect_stdout
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import split_bind  # noqa: E402
import split_codegen as cg  # noqa: E402

REPO = HERE.parents[1]
MODS = ["Nioh3EngineFix", "Nioh3BossRematch", "Nioh3CamKiProbe"]
_SHA = r"([0-9a-f]{7,40})"


def recorded(text):
    """(base, split or None) the proof script records"""
    m = re.search(r"REPO, BASE, HEAD = .*, '" + _SHA + r"', '(?:" + _SHA + r"|HEAD)'", text)  # code default wins over usage
    if m:
        return m.group(1), m.group(2)
    m = re.search(r'^_REC = \("' + _SHA + r'", "' + _SHA + r'"\)', text, re.M)
    if m:
        return m.group(1), m.group(2)
    m = re.search(r"\(default: this checkout, " + _SHA + r", (?:split commit )?" + _SHA + r"\)", text)
    if m:
        return m.group(1), m.group(2)
    m = re.search(r"usage: .*\.py \[?<repo> " + _SHA + r" (?:" + _SHA + r"|HEAD)", text)
    if m:
        return m.group(1), m.group(2)
    m = re.search(r'^\s*(?:REV|BASE) = (?:.*else |next\(.*, )?"' + _SHA + r'"\)?\s*$', text, re.M) or \
        re.search(r'^rev = .*"' + _SHA + r'"', text, re.M)
    return (m.group(1), None) if m else (None, None)


def pairs(mods, subs):
    out = []
    for mod in mods:
        for p in sorted((REPO / "mod" / mod / "tests").glob("split_proof_*.py")):
            if subs and not any(s in p.name for s in subs):
                continue
            base, split = recorded(p.read_text(encoding="utf-8", errors="replace"))
            if base and not split:
                split = split_bind.own_split(base, str(REPO), script=str(p))
            out.append((mod, p.name, base, split))
    return out


def touched(base, split, mod):
    """the build.bat TUs whose quoted-include closure differs between base and split (what the gate compiles)"""
    import tempfile
    w = Path(tempfile.mkdtemp(prefix="cgl-"))
    try:
        rb, rs = cg.tree(base, w / "b", str(REPO)), cg.tree(split, w / "s", str(REPO))
        changed = set(cg._git("diff", "--name-only", base, split, "--", "mod", cwd=str(REPO)).split())
        cs = cg.build_bat_compiles((rs / "mod" / mod / "build.bat").read_text(encoding="utf-8", errors="replace"))
        return sorted({s for _, ss in cs for s in ss if any(f in changed for f in cg.includes(rb, mod, s) | cg.includes(rs, mod, s))})
    finally:
        import shutil
        shutil.rmtree(w, ignore_errors=True)


def recut_of(name):
    """newest HEAD commit tagged [recut <proof>] or ''"""
    return cg._git("log", "-1", "--format=%H", "--fixed-strings", "--grep", f"[recut {name}]", "HEAD", cwd=str(REPO)).strip()


def recut_spec(text, base, split, mod):
    """(splits newest first, paths) the recut undoes: the proof's RECUT_SPLITS / RECUT_PATHS, else base..split under src"""
    def lst(key):
        m = re.search(r"^" + key + r" = \[([^\]]*)\]", text, re.M)
        return re.findall(r"[\"']([^\"']+)[\"']", m.group(1)) if m else None
    src = f"mod/{mod}/src"
    splits = lst("RECUT_SPLITS") or cg._git("rev-list", f"{base}..{split}", "--", src, cwd=str(REPO)).split()
    paths = lst("RECUT_PATHS") or cg._git("diff", "--name-only", base, split, "--", src, cwd=str(REPO)).split()
    return splits, paths


def main(argv):
    lst = "--list" in argv
    args = [a for a in argv if not a.startswith("--")]
    mods = [a for a in args if a in MODS] or MODS
    subs = [a for a in args if a not in MODS]
    count = {m: {"same": [], "changed": [], "norev": []} for m in mods}
    for mod, name, base, split in pairs(mods, subs):
        pid = name[len("split_proof_"):-3]
        if not base or not split:
            print(f"{mod} {name}: NO BASE/SPLIT (base {base}, split {split})", flush=True)
            count[mod]["norev"].append(pid)
            continue
        rc = recut_of(name)
        if lst:
            print(f"{mod} {name}: {base[:9]}..{split[:9]} TUs {touched(base, split, mod)}" + (f" recut {rc[:9]}" if rc else ""),
                  flush=True)
            continue
        buf = io.StringIO()
        with redirect_stdout(buf):
            if rc:
                import split_recut  # noqa: E402
                splits, paths = recut_spec((REPO / "mod" / mod / "tests" / name).read_text(encoding="utf-8", errors="replace"),
                                           base, split, mod)
                bad = split_recut.recut_gate(mod, splits, paths, rc, str(REPO))
            else:
                bad = cg.codegen_gate(base, split, mod, str(REPO))
        print(f"{mod} {name}: {buf.getvalue().strip()}", flush=True)
        count[mod]["changed" if bad else "same"].append(pid)
    if lst:
        return 0
    for m, c in count.items():
        print(f"{m}: {len(c['same'])} SAME CODE, {len(c['changed'])} CHANGED, {len(c['norev'])} no base/split")
        if c["changed"]:
            print("   CHANGED:", " ".join(c["changed"]))
        if c["norev"]:
            print("   no base/split:", " ".join(c["norev"]))
    return 1 if any(c["changed"] or c["norev"] for c in count.values()) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
