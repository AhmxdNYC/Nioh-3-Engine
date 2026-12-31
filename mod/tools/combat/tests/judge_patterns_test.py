r"""judge_patterns_test.py - #anybuild for the N3CB_JUDGE hook (combat_judge_calc.h). In every dump the HP damage call is found by its
bytes, and the lethal decision must stand exactly once in the N3CB_JUDGE_BACK bytes before it. The matcher is the mod's own: this
compiles nothing, it reads the byte strings out of combat_judge_calc.h, so a changed pattern is what gets tested.

    py -I tests/judge_patterns_test.py
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / "tools"))
import anybuild_patterns as ab  # noqa: E402

SRC = (ROOT / "mod/tools/combat/combat_judge_calc.h").read_text(encoding="utf-8")
BACK = int(re.search(r"#define N3CB_JUDGE_BACK (0x[0-9A-F]+)", SRC).group(1), 16)
fn = SRC[SRC.index("static inline int N3CbJudgeAt"):SRC.index("static inline int N3CbJudgeFind")]
S = [re.escape(bytes(int(x, 16) for x in re.findall(r"\\x([0-9A-F]{2})", s))) for s in re.findall(r'"((?:\\x[0-9A-F]{2})+)"', fn)]
assert len(S) == 5, "the matcher changed: update this test with it"
JUDGE = re.compile(S[0] + b"." + S[1] + b"." + b"\xE8...." + b"(?:" + S[2] + b")?" + S[3] + b"[\x42\x4A\x52\x5A\x62\x6A\x72\x7A]\x48\x74." + S[4], re.S)
# the bytes CbHpInstall checks around the HP damage call
HP = re.compile(rb"\x45\x8A\x85\x8D\x02\x00\x00\x45\x33\xC9\xF3\x41\x0F\x2C\xD7(?:\x49\x8B\xCC|\x48\x8B\xCE)\x44\x0F\x28\xD8\xE8", re.S)

dumps = {**ab.DUMPS, "2.02": ab.V202}
bad = seen = 0
for name, path in dumps.items():
    if not path.exists():
        print(f"judge_patterns_test: {name} dump absent, skipped")
        continue
    seen += 1
    img = ab.map_dump(path)
    hp = [m.end() - 1 for m in HP.finditer(img)]
    if len(hp) != 1:
        bad += 1
        print(f"FAIL {name}: HP damage call found {len(hp)} times")
        continue
    at = [m.start() + 17 for m in JUDGE.finditer(img, hp[0] - BACK, hp[0])]
    if len(at) != 1:
        bad += 1
        print(f"FAIL {name}: lethal decision found {len(at)} times before the HP damage call")
        continue
    print(f"  {name}: lethal decision +{at[0]:X}, {hp[0] - at[0]:#x} before the HP damage call +{hp[0]:X}")
print("judge_patterns_test: " + (f"{bad} FAILED" if bad else f"ok ({seen} dumps)"))
sys.exit(1 if bad else 0)
