r"""golden_off.py - a golden that says "not installed" is a finding, not a fact to keep. Used by golden_ef.py; no game, no DLL.

    py -I mod/Nioh3EngineFix/tests/golden_off.py       tests the check itself

An install golden records what Engine Fix logs. A feature that stays off by mistake was recorded like any other line, and from then on
the test protected the mistake (the pad guards and the table upload on 3.00.02). Now every line that says a feature did not go in fails,
also while regenerating, unless golden/install_off_reasons.json has the line and says why it is right.
"""
import json
import pathlib
import re
import sys

REASONS = pathlib.Path(__file__).resolve().parent / "golden" / "install_off_reasons.json"
SWITCHED_OFF = {"everything_off", "module_off"}  # here every feature is off because the settings say so
OFF = re.compile(r"\bnot (installed|guarded|found|applied|hooked|armed|patched)\b|\bskipped( \(|, stock|$)|, skipped\)|: skipped\b"
                 r"|\b[1-9]\d* (skipped|missing)\b|\bbytes differ\b|\bdiffers? from\b|\brefused\b|\bstays? (off|stock)\b", re.I)


def load():
    return json.loads(REASONS.read_text(encoding="utf-8"))["reasons"]


def off_lines(text):
    return [t for t in text.splitlines() if t.startswith("log ") and OFF.search(t)]


def complaints(name, text, reasons):
    """lines of this scenario that say a feature is off without a reason, and reasons that fit no line any more"""
    if name in SWITCHED_OFF:
        return []
    mine = [r for r in reasons if name in r["in"]]
    lines = off_lines(text)
    out = [f"says a feature is off and has no reason in {REASONS.name}: {t}" for t in lines if not any(r["line"] in t for r in mine)]
    return out + [f"{REASONS.name}: no such line any more, remove '{name}' there: {r['line']}" for r in mine if not any(r["line"] in t for t in lines)]


def main():
    bad = []

    def check(ok, what):
        print(("ok: " if ok else "FAIL: ") + what)
        if not ok:
            bad.append(what)
    for t in ("log    [warn][menu] PADGUARD: pad map guard #96 not installed (at() bytes differ)",
              "log    [warn][fps] MW: SKIPPED",
              "log    [warn][fps] MW: skipped, stock retained (paired wait)",
              "log    [warn][menu] PADGUARD: pad map guard #96: 8 of 9 call sites guarded (1 inlined/non-call on this build, skipped)",
              "log    [warn][core] done: 61 group(s) applied, 2 skipped. Patches live until the game exits",
              "log    [warn][fps] CBU: SynFlushCbvTables differ from v2.02/DLC2 (another mod?) - not installed",
              "log    [warn][menu] PADGUARD: walks NOT guarded (bytes differ - another patch or build): +1"):
        check(len(complaints("default", t, [])) == 1, "fails: " + t[7:90])
        check(complaints("default", t, [{"line": t[20:60], "in": ["default"], "why": "x"}]) == [], "  passes with its reason")
        check(len(complaints("default", t, [{"line": t[20:60], "in": ["wine"], "why": "x"}])) == 1, "  not with a reason for another scenario")
        check(complaints("everything_off", t, []) == [], "  no matter when all is switched off")
    for t in ("log    [info][core] done: 63 group(s) applied, 0 skipped. Patches live until the game exits",
              "log    [info][fps] MW: ON (paired meshlet completion wait/wake; no job work skipped)",
              "log    [info][core] COREGUARD: installed at 4 of 4 places: a soul core is skipped instead of crashing",
              "log    [info][fps] FgAsync: off (stock)"):
        check(complaints("default", t, []) == [], "passes: " + t[7:90])
    check(len(complaints("default", "", [{"line": "x", "in": ["default"], "why": "x"}])) == 1, "a reason without its line fails")
    for r in load():
        check(set(r) == {"line", "in", "why"} and len(r["why"]) > 20 and len(r["line"]) > 8 and r["in"], "has a real reason: " + r["line"][:70])
    print("FAILED" if bad else "ALL OK")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
