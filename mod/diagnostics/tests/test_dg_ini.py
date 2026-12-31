"""test_dg_ini.py - the settings of Diagnostics live in its own ini only (offline, no game).
    py -I tests/test_dg_ini.py
A key its sources read with a plain number has that number in the shipped Nioh3Diagnostics.ini, so a player without the file runs
the same; every shipped key is named in the sources; neither the engine's ini nor its sources hold one of them."""
import configparser
import pathlib
import re
import sys

DG = pathlib.Path(__file__).resolve().parent.parent
MOD = DG.parent
sys.path.insert(0, str(MOD / "Nioh3EngineFix" / "tests"))
import menu_src  # noqa: E402
MENU = menu_src.FOLDERS["menu"][len("mod/"):]
bad = []


def ini(path):
    c = configparser.ConfigParser(interpolation=None, strict=True)
    c.optionxform = str
    c.read_string(path.read_text(encoding="utf-8-sig"))
    return {(s, k): v for s in c.sections() for k, v in c[s].items()}


def text(d):
    files = [p for p in sorted((MOD / d).glob("*.cpp")) + sorted((MOD / d).glob("*.h")) if not p.name.endswith(("_gen.h", "_defaults.h"))]
    return {p: re.sub(r"//[^\n]*", "", p.read_text(encoding="utf-8", errors="replace")) for p in files}


shipped = ini(DG / "Nioh3Diagnostics.ini")
code = "\n".join(text("diagnostics").values())
checked = 0
for (sec, key), value in shipped.items():
    if not re.search(r'L"%s"' % key, code):
        bad.append("[%s] %s: nothing reads it" % (sec, key))
    for default in re.findall(r'L"%s",\s*(-?\d+)\b' % key, code):
        checked += 1
        if default != value and not (value == "30" and key.endswith("ReportSec")):
            bad.append("[%s] %s ships %s but the code uses %s when it is missing" % (sec, key, value, default))
if checked < 25:
    bad.append("only %d defaults checked: the pattern no longer matches the sources" % checked)

engine = ini(MOD / "Nioh3EngineFix" / "Nioh3EngineFix.ini")
bad += ["[%s] %s is still in Nioh3EngineFix.ini" % k for k in sorted(set(shipped) & set(engine))]
for d in (*dict.fromkeys(("Nioh3EngineFix/src", MENU, MENU + "/menu")), "perf", "overlay", "overlay/osd", "loading", "input", "crash_guards"):
    for p, t in text(d).items():
        for sec, key in re.findall(r'L"(\w+)",\s*L"(\w+)"', t):
            if (sec, key) in shipped:
                bad.append("%s/%s still reads [%s] %s" % (d, p.name, sec, key))

for b in bad:
    print("FAIL", b)
print("test_dg_ini: " + ("FAILED" if bad else "PASS (%d keys, %d defaults)" % (len(shipped), checked)))
sys.exit(1 if bad else 0)
