r"""split_proof_162169.py - offline proof for the performance-pc2 #162169 Training splits (41-60 tier d, no game):
  training_commands.h ExecBossCmd    42 -> 36  (BossNearWarp: 'nearboss' branch body; BossRdump: 'rdump' branch body, verbatim)
  training_commands.h ExecWorldCmd   45 -> 37  (WorldArena / WorldKillId: branch bodies; the helpers' `return;` = the
                                                original `return 1;`, which the if-chain reaches anyway)
  style_meter_game.h  SmReadIniBonus 45 -> 36  (SmReadIniVers: the 5 Versatility keys; SmReadIniDefMix: the DefenseMixPct block, verbatim)

    py -I tests/split_proof_162169.py [base-rev, default 93489762c = rewrite/untangle before the split]

Each helper body is put back in place of its call statement (`return;` back to `return 1;`) and the C token stream
(comments/whitespace ignored) must be IDENTICAL to the base function; the rest of each file (minus the split functions
and their helpers) must be token-identical too; tampers in every helper must DIFFER; training.c compiled with
build.bat's zig cc flags must give equal warnings for base and split sources. Ends "ALL SPLIT PROOFS OK".
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, REPO, base_text, compare, func_text, tokens, tr_warnings  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "93489762c"
OUT = TRAINING / "build" / "split162169"
R = [(r"return;", "return 1;")]
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, added final line)])
    ("training_commands.h", "ExecBossCmd", [
        ("BossNearWarp(a, n);", "BossNearWarp", [], None),
        ("BossRdump(a);", "BossRdump", [], None),
    ]),
    ("training_commands.h", "ExecWorldCmd", [
        ("WorldArena(line);", "WorldArena", R, None),
        ("WorldKillId(a, n);", "WorldKillId", R, None),
    ]),
    ("style_meter_game.h", "SmReadIniBonus", [
        ("SmReadIniVers(ini, c);", "SmReadIniVers", [], None),
        ("SmReadIniDefMix(ini, c);", "SmReadIniDefMix", [], None),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("training_commands.h", "(float)a[0] : 150.0f;", "(float)a[0] : 15.0f;"),
    ("training_commands.h", "float yaw = atan2f(-dx, -dz);", "float yaw = atan2f(dx, -dz);"),
    ("training_commands.h", "(DWORD)a[1], &w, 0);", "(DWORD)a[0], &w, 0);"),
    ("training_commands.h", "BossRdump(a);", "BossRdump(a + 1);"),
    ("training_commands.h", "if (k < 8) { Log(\"CMD arena: need charId x y z yaw bx by bz [bossYaw]\"); return; }", "if (k < 8) { Log(\"CMD arena: need charId x y z yaw bx by bz [bossYaw]\"); }"),
    ("training_commands.h", "k < 9 ? v[3] + 180.0f : v[7]", "k < 9 ? v[3] + 90.0f : v[7]"),
    ("training_commands.h", "int drop = n >= 3 ? (int)a[1] : 1;", "int drop = n >= 2 ? (int)a[1] : 1;"),
    ("training_commands.h", "guard refused (needs +ab84==-1 and comp)\"); return; }", "guard refused (needs +ab84==-1 and comp)\"); }"),
    ("training_commands.h", "WorldKillId(a, n);", "WorldKillId(a, 0);"),
    ("style_meter_game.h", "\"VersatilityIncPct\", SM_VERS_INC_PCT", "\"VersatilityIncPct\", SM_VERS_BASE_PCT"),
    ("style_meter_game.h", "\"0,0,6,8,10,13,18\"", "\"0,0,6,8,10,13,19\""),
    ("style_meter_game.h", "if (n == SM_DEF_N + 1) for", "if (n >= SM_DEF_N) for"),
    ("style_meter_game.h", "    SmReadIniVers(ini, c);\n", ""),
]


FILES = list(dict.fromkeys(r[0] for r in SPLITS))


def rel(f):
    return "mod/Nioh3Training/src/" + f


def body(src, name):
    return "\n".join(func_text(src, name).split("\n")[1:-1])


def rebuild(src, fn, calls):
    f = func_text(src, fn)
    for call, helper, subs, tail in calls:
        b = body(src, helper)
        if tail:
            lines = b.rstrip("\n").split("\n")
            if lines[-1].strip() == tail:  # a tampered final line stays and so DIFFERs
                lines = lines[:-1]
            b = "\n".join(lines)
        for a, r in subs:
            b = re.sub(a, r, b)
        assert f.count(call) <= 1, call
        f = f.replace(call, b)  # a changed call (tamper) stays in place and so DIFFERs
    return f


def rest(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return tokens(src)


def check(srcs, quiet=False):
    bad = 0
    for f, fn, calls in SPLITS:
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        new = srcs[f]
        if quiet:
            bad += tokens(rebuild(new, fn, calls)) != tokens(func_text(base, fn))
        else:
            bad += compare(f"{fn} rebuilt vs {REV}", func_text(base, fn), rebuild(new, fn, calls))
    for f in FILES:  # rest of each file: minus every split function (base) / split function + helpers (new)
        rows = [r for r in SPLITS if r[0] == f]
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        same = rest(srcs[f], [n for _, fn, calls in rows for n in [fn] + [c[1] for c in calls]]) == rest(base, [fn for _, fn, _ in rows])
        bad += not same
        if not quiet:
            print(f"  rest of {f}: {'IDENTICAL' if same else 'DIFFER'}")
    return bad


def warnings(tree, tag):
    return tr_warnings(tree, OUT / f"{tag}.o", tag)  # build.bat flags + fresh zig cache (#162762)


def base_tree():
    d = OUT / "base"
    if d.exists():
        shutil.rmtree(d)
    tops = subprocess.run(["git", "ls-tree", "--name-only", REV, "mod/"], cwd=REPO, check=True, capture_output=True, text=True).stdout.split()
    paths = ["mod/Nioh3Training/src", "mod/Nioh3Training/style", "mod/Nioh3BossRematch/src", "mod/shared", "mod/settings"] + [p for p in tops if p.endswith(".h")]
    paths = [p for p in paths if subprocess.run(["git", "cat-file", "-e", f"{REV}:{p}"], cwd=REPO).returncode == 0]
    tar = subprocess.run(["git", "archive", REV] + paths, cwd=REPO, check=True, capture_output=True).stdout
    tarfile.open(fileobj=io.BytesIO(tar)).extractall(d, filter="data")
    return d / "mod" / "Nioh3Training"


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    srcs = {f: (TRAINING / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n") for f in FILES}
    fails = check(srcs)
    for f, old, new in TAMPERS:
        assert srcs[f].count(old) == 1, old
        caught = check(dict(srcs, **{f: srcs[f].replace(old, new)}), quiet=True) > 0
        print(f"  tamper {f} {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    wb, wn = warnings(base_tree(), "base"), warnings(TRAINING, "new")
    same = wb == wn
    print(f"warnings training.c: base {len(wb)}, split {len(wn)}: {'EQUAL' if same else 'DIFFER'}")
    if not same:
        print("  base only :", sorted(set(wb) - set(wn)), "\n  split only:", sorted(set(wn) - set(wb)))
    fails += not same
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    _os = __import__("os"); _t = _os.path.dirname(_os.path.abspath(__file__))  # binding gate (#162364)
    sys.path.insert(0, _os.path.join(_t, "..", "..", "shared"))
    from split_bind import gated_exit  # noqa: E402
    gated_exit(main(), REV, ".", ["mod/Nioh3Training/src"], cwd=_os.path.join(_t, "..", "..", ".."))
