r"""split_proof_163549.py - offline proof for the performance-pc2 #163549 Training splits (no __try, no game):
  frame_meter_game.h     FmRowInstall            39 -> 22  (FmRowStub: the 160-byte KIROW stub builder, verbatim; 'at' passed by value)
  player_recovery_tick.h PlayerHazardRecoverTick 38 -> 28  (PhRecoverClock: the 3-line attempt clock; PhRecoverWarp: RecoverFull + warp + log; verbatim)
  boss_ai_cd.h           EaInstall               37 -> 32  (EaStubAll: the 5 stubs + flush; EaPatchOne: one site's call patch inside the 5-site loop; verbatim)
Tried and dropped (build.bat-flag asm differed even always_inline): PhRecoverGiveup (InfHpTick), SmAtlasLoad's SmAtlasBlit and
SmAtlasRelease (each alone changed SmAtlasLoad), EaInstall's whole patch loop as one helper (changed Worker).
Helpers are static inline __attribute__((always_inline)). Base = rw/tr-split-163549 base dac9c1af9 (TR recut parts 1+2 + untangle).
Same method and gates as split_proof_162762 (token rebuild, rest of file, tampers, warnings, build.bat-flag codegen of every
training.c function, binding_gate). Ends "ALL SPLIT PROOFS OK".

    py -I tests/split_proof_163549.py [base-rev, default dac9c1af9]
"""
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from split_proof_lib import TRAINING, base_text, compare, func_text, tokens, tr_warnings, binding_gate, tr_tree, tr_codegen  # noqa: E402

REV = sys.argv[1] if len(sys.argv) > 1 else "dac9c1af9"
OUT = TRAINING / "build" / "split163549"
SPLITS = [  # (file, function, [(call statement, helper, substitutions in the helper body, dropped final line)])
    ("frame_meter_game.h", "FmRowInstall", [
        ("FmRowStub(stub, site, pro, at);", "FmRowStub", [], None),
    ]),
    ("player_recovery_tick.h", "PlayerHazardRecoverTick", [
        ("PhRecoverClock();", "PhRecoverClock", [], None),
        ("PhRecoverWarp(player, p, native);", "PhRecoverWarp", [], None),
    ]),
    ("boss_ai_cd.h", "EaInstall", [
        ("EaStubAll(st);", "EaStubAll", [], None),
        ("EaPatchOne(s, len, st, i);", "EaPatchOne", [], None),
    ]),
]
HELPERS = [c[1] for _, _, calls in SPLITS for c in calls]
TAMPERS = [  # (file, old, new): each must make a rebuilt function DIFFER
    ("frame_meter_game.h", "(uint64_t)KiRowLog; at += 8;", "(uint64_t)KiRowLog; at += 9;"),
    ("frame_meter_game.h", "memcpy(stub + at, pro, 12); at += 12;", "memcpy(stub + at, pro, 11); at += 12;"),
    ("frame_meter_game.h", "FmRowStub(stub, site, pro, at);", "FmRowStub(stub, site + 1, pro, at);"),
    ("player_recovery_tick.h", "if(now-g_ph_recovery_last>2000)", "if(now-g_ph_recovery_last>=2000)"),
    ("player_recovery_tick.h", "    PhRecoverClock();\n", ""),
    ("player_recovery_tick.h", "if(ok>0) g_ph_hazard_actor=0;", "if(ok>=0) g_ph_hazard_actor=0;"),
    ("player_recovery_tick.h", "PhRecoverWarp(player, p, native);", "PhRecoverWarp(player, p, 0);"),
    ("boss_ai_cd.h", "EaStubEx(st + (3 + i) * 64, i == 1, 0, (uint64_t)EaBits, 1);", "EaStubEx(st + (3 + i) * 64, i == 1, 1, (uint64_t)EaBits, 1);"),
    ("boss_ai_cd.h", "FlushInstructionCache(GetCurrentProcess(), st, 5 * 64);", "FlushInstructionCache(GetCurrentProcess(), st, 4 * 64);"),
    ("boss_ai_cd.h", "EaStubAll(st);", "EaStubAll(st + 64);"),
    ("boss_ai_cd.h", "(intptr_t)(s + 5)); memcpy(patch + 1, &rel, 4);", "(intptr_t)(s + 4)); memcpy(patch + 1, &rel, 4);"),
    ("boss_ai_cd.h", "EaPatchOne(s, len, st, i);", "EaPatchOne(s, len, st, 0);"),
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


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    srcs = {f: (TRAINING / "src" / f).read_text(encoding="utf-8").replace("\r\n", "\n") for f in FILES}
    fails = check(srcs)
    for f, old, new in TAMPERS:
        assert srcs[f].count(old) == 1, old
        caught = check(dict(srcs, **{f: srcs[f].replace(old, new)}), quiet=True) > 0
        print(f"  tamper {f} {old[:50]!r}: {'CAUGHT' if caught else 'MISSED'}")
        fails += not caught
    bt = tr_tree(REV, OUT / "base")
    wb, wn = warnings(bt, "base"), warnings(TRAINING, "new")
    same = wb == wn
    print(f"warnings training.c: base {len(wb)}, split {len(wn)}: {'EQUAL' if same else 'DIFFER'}")
    if not same:
        print("  base only :", sorted(set(wb) - set(wn)), "\n  split only:", sorted(set(wn) - set(wb)))
    fails += not same
    fails += tr_codegen(bt, TRAINING, OUT / "asm", helpers=HELPERS, show=("FmRowInstall", "EaInstall"))[0]
    fails += binding_gate(REV)
    shutil.rmtree(OUT, ignore_errors=True)
    print("ALL SPLIT PROOFS OK" if not fails else f"FAILED ({fails})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
