r"""split_proof_162306.py - offline proof for the performance-pc2 #162306 Training splits (41-60 tier e, no game):
  style_jump.h             SmJumpStepEx  52 -> 33  (SmJumpAirUse: the air-move candidate block; SmJumpWin: the boss hit window tail, verbatim)
  frame_probe_game.h       FpTick        51 -> 23  (FpTickActors: the boss-slot loop; FpTickWindows: pool read + hit-window loop, verbatim)
  frame_meter_text_cache.h FmCachedLabel 52 -> 35  (FmBlitTile: clip clamp + GdiFlush + blit loop; locals dst/clip become pointer
                                                    params, so the rebuild maps `dst->` / `clip->` back to `dst.` / `clip.`)

    py -I tests/split_proof_162306.py [base-rev, default a40b5a5f4 = rewrite/untangle tip under the split]

Each helper body is put back in place of its call statement and the C token stream (comments/whitespace ignored) must
be IDENTICAL to the base function; the rest of each file (minus the split functions and their helpers) must be
token-identical too; tampers in every helper must DIFFER; training.c compiled with build.bat's zig cc flags must give
equal warnings for base and split sources; binding_gate aligns every call's arguments. Ends "ALL SPLIT PROOFS OK".
"""
import io
import re
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, REPO, base_text, compare, func_text, tokens, tr_warnings, binding_gate  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "a40b5a5f4"
OUT = TRAINING / "build" / "split162306"
P = [(r"\bdst->", "dst."), (r"\bclip->", "clip.")]
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, added final line)])
    ("style_jump.h", "SmJumpStepEx", [
        ("SmJumpAirUse(j, use, o);", "SmJumpAirUse", [], None),
        ("SmJumpWin(j, win, took, hurt, isNear, o);", "SmJumpWin", [], None),
    ]),
    ("frame_probe_game.h", "FpTick", [
        ("FpTickActors(now, gdt);", "FpTickActors", [], None),
        ("FpTickWindows(now);", "FpTickWindows", [], None),
    ]),
    ("frame_meter_text_cache.h", "FmCachedLabel", [
        ("FmBlitTile(tile,&dst,&clip,x,y);", "FmBlitTile", P, None),
    ]),
]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("style_jump.h", "if (j->air && use && !o->takeoff) j->lastAirUse = use;", "if (j->air && use) j->lastAirUse = use;"),
    ("style_jump.h", "j->cand = again ? use : 0; j->candPaid = 0;", "j->cand = again ? use : 0; j->candPaid = 1;"),
    ("style_jump.h", "o->dodge = j->winAir && j->winNear && !j->winHit && !hurt;", "o->dodge = j->winAir && j->winNear && !j->winHit;"),
    ("style_jump.h", "if (isNear) j->winNear = 1;", "if (isNear) j->winNear = 0;"),
    ("style_jump.h", "SmJumpWin(j, win, took, hurt, isNear, o);", "SmJumpWin(j, win, hurt, took, isNear, o);"),
    ("frame_probe_game.h", "if (sp == 0.0f) g_fp[s].stopMs += gdt; }", "if (sp == 0.0f) g_fp[s].stopMs += 1; }"),
    ("frame_probe_game.h", "g_fp[s].a = g_fp[s].ai = 0; continue;", "g_fp[s].ai = 0; continue;"),
    ("frame_probe_game.h", "} else if (now - g_fpw[w].t > 5000) {", "} else if (now - g_fpw[w].t > 500) {"),
    ("frame_probe_game.h", "Rd64(g_fpw[w].obj + 0xB0, &hb)", "Rd64(g_fpw[w].obj + 0xB8, &hb)"),
    ("frame_probe_game.h", "FpTickActors(now, gdt);", "FpTickActors(gdt, now);"),
    ("frame_meter_text_cache.h", "if(clip->left<0)clip->left=0;", "if(clip->left<0)clip->left=1;"),
    ("frame_meter_text_cache.h", "    GdiFlush();\n    for(int yy", "    for(int yy"),
    ("frame_meter_text_cache.h", "c==0x10151e?115:255;", "c==0x10151e?116:255;"),
    ("frame_meter_text_cache.h", "FmBlitTile(tile,&dst,&clip,x,y);", "FmBlitTile(tile,&dst,&clip,y,x);"),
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
