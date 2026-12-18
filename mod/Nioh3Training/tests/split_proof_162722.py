r"""split_proof_162722.py - offline proof for the performance-ally #162722 Training splits (41-60 tier, no SEH, no game):
  frame_meter_game.h    FmFlagInstall 42 -> 18 (FmFlagStub: the stub bytes; FmFlagPatch: the site jump. The locals
                                                they alone use (`int at; int je_at, rel;` / `DWORD old;`) moved from
                                                the caller's declaration line into them; the rebuild puts them back.)
  aggro.h               AgDrillBoss   42 -> 21 (AgDrillWalk: the `g_agd.st == 1` block body verbatim, every path
                                                returns; caller `if (g_agd.st == 1) return AgDrillWalk(...);`)
  soul_core_swap_game.h ScwBuildIds   41 -> 23 (ScwLinkYang: the key -> Yang loop, return -> return 1, end return 0,
                                                caller `if (ScwLinkYang(...)) return;`; ScwIdsPublish: the tail verbatim)
Every helper is `static inline __attribute__((always_inline))`: zig -O2 leaves 0 helper function symbols.

    py -I tests/split_proof_162722.py [base-rev, default a5989783a = rewrite/untangle under the rebased split (was bb559be0c before the #163226 rebase)]

Each call is replaced by the helper body with its parameters BOUND to the call's arguments (split_bind.bind), plus the
listed reverse edits; the C token stream must be IDENTICAL to the base function; the rest of each file (minus the split
functions and their helpers) must be token-identical; tampers must be CAUGHT; training.c compiled with build.sh's zig
cc flags gives equal warnings; binding_gate aligns every call. Ends "ALL SPLIT PROOFS OK".
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, REPO, base_text, compare, func_text, tokens, tr_warnings, binding_gate, bound_body  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "a5989783a"
OUT = TRAINING / "build" / "split162722"
# caller-side reverse edits (split caller text -> base), applied before the calls are inlined
CALLER_SUBS = {"FmFlagInstall": [("uint8_t* stub;", "uint8_t* stub; int at; DWORD old; int je_at, rel;")]}
# (file, function, [(call statement in the caller, call expression, helper, [(regex, repl) on the bound body], wrap in braces)])
SPLITS = [
    ("frame_meter_game.h", "FmFlagInstall", [
        ("FmFlagStub(stub, site, pro);", None, "FmFlagStub", [(r"^\s*int at ; int je_at , rel ;", "")], False),
        ("FmFlagPatch(site, stub);", None, "FmFlagPatch", [(r"^\s*DWORD old ;", "")], False),
    ]),
    ("aggro.h", "AgDrillBoss", [
        ("return AgDrillWalk(a, me, pp, slow, now, b, dx, dz, d, r, comp, perc, st, haveSt, seq);",
         "AgDrillWalk(a, me, pp, slow, now, b, dx, dz, d, r, comp, perc, st, haveSt, seq)", "AgDrillWalk", [], True),
    ]),
    ("soul_core_swap_game.h", "ScwBuildIds", [
        ("if (ScwLinkYang(nc, ckey, cyang, S, sn)) return;", "ScwLinkYang(nc, ckey, cyang, S, sn)", "ScwLinkYang",
         [(r"\s*return 0 ;\s*$", ""), (r"\breturn 1 ;", "return ;")], False),
        ("ScwIdsPublish(nc, cid, cseal, n);", None, "ScwIdsPublish", [], False),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("frame_meter_game.h", "stub[at++] = 0x83; stub[at++] = 0xE0; stub[at++] = 0x07;", "stub[at++] = 0x83; stub[at++] = 0xE0; stub[at++] = 0x0F;"),
    ("frame_meter_game.h", "memcpy(stub + at, pro, 11); at += 11;", "memcpy(stub + at, pro, 11); at += 10;"),
    ("frame_meter_game.h", "rel = at - (je_at + 6);", "rel = at - (je_at + 5);"),
    ("frame_meter_game.h", "site[14] = 0x90; site[15] = 0x90;", "site[14] = 0x90; site[15] = 0xCC;"),
    ("frame_meter_game.h", "VirtualProtect(site, 17, old, &old);", "VirtualProtect(site, 16, old, &old);"),
    ("frame_meter_game.h", "    int at; int je_at, rel;\n", "    int at; int je_at; long rel;\n"),
    ("frame_meter_game.h", "    uint8_t* stub;\n    if (g_kp", "    uint8_t* stub; int at;\n    if (g_kp"),
    ("aggro.h", "if (d < g_agd_best - 50.0f) { g_agd_best = d;", "if (d < g_agd_best - 40.0f) { g_agd_best = d;"),
    ("aggro.h", "BossPlace(a, np, AgFacePlayer(np, 0.0f), \"aggro walk-up\");", "BossPlace(a, np, AgFacePlayer(np, 1.0f), \"aggro walk-up\");"),
    ("aggro.h", "        return st;\n    }\n    return 0;\n}", "        return st;\n    }\n    return st;\n}"),
    ("aggro.h", "now, b, dx, dz, d, r, comp,", "now, b, dz, dx, d, r, comp,"),
    ("aggro.h", "perc, st, haveSt, seq);", "perc, st, seq, haveSt);"),
    ("soul_core_swap_game.h", "if (!GameRead32(row + 0x0C, &k)) return 1;", "if (!GameRead32(row + 0x0C, &k)) return 0;"),
    ("soul_core_swap_game.h", "if (m == 1 && yang && yang < 0xFFFF)", "if (m >= 1 && yang && yang < 0xFFFF)"),
    ("soul_core_swap_game.h", "    }\n    return 0;\n}\n// ScwBuildIds part: publish", "    }\n    return 1;\n}\n// ScwBuildIds part: publish"),
    ("soul_core_swap_game.h", "if (cseal[c] == 1) k = ScwAddId(", "if (cseal[c] == 2) k = ScwAddId("),
    ("soul_core_swap_game.h", "if (dlo < (int)sizeof dl - 8)", "if (dlo < (int)sizeof dl - 9)"),
    ("soul_core_swap_game.h", "ScwIdsPublish(nc, cid, cseal, n);", "ScwIdsPublish(nc, cid, cseal, sn);"),
]
FILES = list(dict.fromkeys(r[0] for r in SPLITS))


def rel(f):
    return "mod/Nioh3Training/src/" + f


def rebuild(src, fn, calls):
    f = " ".join(tokens(func_text(src, fn)))
    for old, new in CALLER_SUBS.get(fn, []):
        o = " ".join(tokens(old))
        assert f.count(o) == 1, old
        f = f.replace(o, " ".join(tokens(new)))
    for stmt, expr, helper, subs, wrap in calls:
        b = bound_body(src, helper, expr or stmt)
        for a, r in subs:
            b = re.sub(a, r, b)
        if wrap:
            b = "{ " + b + " }"
        st = " ".join(tokens(stmt))
        assert f.count(st) <= 1, stmt
        f = f.replace(st, b)  # a changed call (tamper) stays in place and so DIFFERs
    return f


def rest(src, names):
    for n in names:
        src = src.replace(func_text(src, n), "")
    return tokens(src)


def check(srcs, quiet=False):
    bad = 0
    for f, fn, calls in SPLITS:
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        try:
            rb = rebuild(srcs[f], fn, calls)
        except Exception as e:  # a tamper that breaks binding / the call text
            if not quiet:
                print(f"{fn}: rebuild failed: {e}")
            bad += 1
            continue
        if quiet:
            bad += tokens(rb) != tokens(func_text(base, fn))
        else:
            bad += compare(f"{fn} rebuilt vs {REV}", func_text(base, fn), rb)
    for f in FILES:
        rows = [r for r in SPLITS if r[0] == f]
        base = base_text(REV, rel(f)).replace("\r\n", "\n")
        same = rest(srcs[f], [n for _, fn, calls in rows for n in [fn] + [c[2] for c in calls]]) == rest(base, [fn for _, fn, _ in rows])
        bad += not same
        if not quiet:
            print(f"  rest of {f}: {'IDENTICAL' if same else 'DIFFER'}")
    return bad


def warnings(tree, tag):
    return tr_warnings(tree, OUT / f"{tag}.o", tag)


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
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
