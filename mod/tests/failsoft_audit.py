"""Fail-soft audit (#163749): every byte-pattern / byte-guard miss that turns a mod feature off must also write one
"skipped, pattern not found" Report line (mod/shared/pattern_skip.h PSkip_Off / PSkip_Note / PSkip_NoteGroup / PSkip_NoteAddr).

A miss site = a log line in mod/<module>/src whose text says game bytes / a pattern / a prologue / a head did not match.
It counts as covered when a PSkip_ call, or a local helper whose body makes one (SiteOff, LootOff, HeadMatches, NfPatchCall...),
sits within WINDOW lines (helpers: WRAPPERS) of it (the wiring puts the call right next to the log line). Lines that match the wording but are not
game-byte lookups are listed in NOT_A_SITE with the reason; a new uncovered miss log fails the audit.

Usage: py mod/tests/failsoft_audit.py [--root REPO] [-v]   exit 0 = every site covered.
"""
import argparse
import pathlib
import re
import sys

SKIP_DIRS = {"tests", "shared", "n3engine"}
WINDOW = 4
LOG = re.compile(r"\b(Log|g_log|LogW?|\w*LOG|\w+\.log)\s*\(")  # #169438: FLOG/TLOG/VLOG/OLOG and info.log too
MISS = re.compile(
    r"(bytes? (differ|not found|mismatch)|pattern (not found|matched|matches)|prologue (differs|mismatch)"
    r"|head (bytes )?(of \S+ )?differ|guard \S+ failed|call site \S+ differs|signature not found|code not recognised"
    r"|layout guard|shell guard|original (bytes|code)[^\"]*differ)",
    re.I,
)
MISS_CS = re.compile(r"NOT (FOUND|UNIQUE)")  # upper case only: EngineFix's site-resolve wording
# #169438: a feature on fixed v2.02 addresses that turns off on another game build is a miss too (the player sees it after a game patch)
MISS_BUILD = re.compile(r"unknown (game )?build|v2\.02 only|known build only \(skipped\)|bad pattern", re.I)
CALL = re.compile(r"\bPSkip_(Off|Note|NoteGroup|NoteAddr|NoteKind|UnknownBuild)\s*\(")
WRAPPERS = ["SiteOff", "LootOff", "HeadMatches", "NfPatchCall", "TmrPatchLeaf", "BtHook", "OutCallSiteKnown"]
# (file suffix, text in the line) -> reason. Each entry is a reviewed non-site.
NOT_A_SITE = [  # keep only live entries: the audit fails on an entry that matches nothing or has empty text
    ("frame_meter/frame_meter_game.h", "IFRAMEPR", "result never used; log only"),
    ("training/training_nofinisher.h", "nofintrace", "debug command refused, no feature turns off"),
    ("style_meter/style_meter_game.h", "STYLE PURIFY", "consequence of the KIFLAG hook miss, which writes the line"),
    ("perf/frameoverlap.cpp", "bytes differ", "FO verify loop; its 'not installed (byte / table check failed)' exit writes the one FO line"),
    ("Nioh3EngineFix/src/dllmain.cpp", "each patch is installed only when its own bytes match", "info line; every site miss below writes its own line"),
    ("overlay/osd/draw_ctx.h", "D3D12SerializeRootSignature not found", "d3d12.dll export, not a game byte pattern"),
    ("perf/fwarp.cpp", "ffxDispatch (0x18DFDF4) bytes mismatch", "optional diagnostic Prepare capture hook (off by default); Mode B FrameWarp works without it"),
]


def wrappers(texts):
    """Reviewed local helpers that make the PSkip_ call for their caller (each is a miss path that turns the feature off)."""
    return set(WRAPPERS)


def scan(root: pathlib.Path, verbose: bool):
    total, bad, used = {}, [], set()
    mod_root = root / "mod"
    for d in sorted(p for p in mod_root.iterdir() if p.is_dir() and p.name not in SKIP_DIRS):
        mod = d.name
        files = [
            f for f in sorted([*d.rglob("*.c"), *d.rglob("*.cpp"), *d.rglob("*.h")])
            if not f.name.endswith("_gen.h") and "tests" not in f.relative_to(d).parts
        ]
        if not files:
            continue
        texts = {f: f.read_text(encoding="utf-8", errors="replace").splitlines() for f in files}
        wr = wrappers(texts.values())
        hit = re.compile(CALL.pattern + (r"|\b(" + "|".join(sorted(wr)) + r")\s*\(" if wr else ""))
        sites = covered = allowed = calls = 0
        for f in files:
            lines = texts[f]
            calls += sum(1 for l in lines if CALL.search(l) and "PSKIP_INLINE" not in l)
            rel = f.relative_to(mod_root).as_posix()
            for i, l in enumerate(lines):
                if not (LOG.search(l) and (MISS.search(l) or MISS_CS.search(l) or MISS_BUILD.search(l))):
                    continue
                sites += 1
                if any(hit.search(x) for x in lines[max(0, i - WINDOW):i + WINDOW + 1]):
                    covered += 1
                    continue
                hit_ns = next((n for n in NOT_A_SITE if n[1] and rel.endswith(n[0]) and n[1].lower() in l.lower()), None)
                why = hit_ns[2] if hit_ns else None
                if why:
                    used.add(hit_ns)
                    allowed += 1
                    if verbose:
                        print(f"  not a site {rel}:{i + 1} ({why})")
                    continue
                bad.append(f"{rel}:{i + 1}: {l.strip()[:150]}")
        if sites or calls:
            total[mod] = (sites, covered, allowed, calls, len(wr))
    bad += [f"stale NOT_A_SITE entry (matches no miss log, or empty text): {n[0]} '{n[1]}'" for n in NOT_A_SITE if n not in used]
    return total, bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=str(pathlib.Path(__file__).resolve().parents[2]))
    ap.add_argument("-v", action="store_true")
    a = ap.parse_args()
    total, bad = scan(pathlib.Path(a.root), a.v)
    for mod, (s, c, al, calls, nw) in total.items():
        print(f"{mod}: miss logs {s}, covered {c}, not a site {al}, uncovered {s - c - al}; PSkip_ calls {calls} (helpers: {nw})")
    for b in bad:
        print("UNCOVERED " + b)
    print("FAILSOFT AUDIT " + ("PASS" if not bad else f"FAIL ({len(bad)} uncovered)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
