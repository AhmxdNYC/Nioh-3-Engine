"""test_st_ini.py - Streaming's settings live in its own ini only (offline, no game).
    py -I tests/test_st_ini.py
Every key the sources read is in the shipped Nioh3Streaming.ini with the value the code uses when the key is missing, nothing
in the file is unread, the settings rows ship the same values, and the engine's ini and sources hold none of them."""
import configparser
import json
import pathlib
import re
import sys

ST = pathlib.Path(__file__).resolve().parent.parent
MOD = ST.parent
sys.path.insert(0, str(MOD / "Nioh3EngineFix" / "tests"))
import menu_src  # noqa: E402
MENU = menu_src.FOLDERS["menu"][len("mod/"):]
PATCH = re.compile(r'(?:PatchIniInt\(|IniInt\([\w.]+,\s*)L"(\w+)",\s*(-?\w+)')
ANY = re.compile(r'(?:GetPrivateProfileIntW|\bI)\(\s*L"(\w+)",\s*L"(\w+)",\s*(-?\w+)')
bad = []


def ini(path):
    c = configparser.ConfigParser(interpolation=None, strict=True)
    c.optionxform = str
    c.read_string(path.read_text(encoding="utf-8-sig"))
    return {(s, k): v for s in c.sections() for k, v in c[s].items()}


def reads(text):
    return [("Patches", k, d) for k, d in PATCH.findall(text)] + ANY.findall(text)


shipped = ini(ST / "Nioh3Streaming.ini")
read = {}
for p in sorted(ST.glob("*.cpp")) + sorted(ST.glob("*.h")):
    text = p.read_text(encoding="utf-8")
    for sec, key, default in reads(text):
        if read.setdefault((sec, key), default) != default:
            bad.append("%s: [%s] %s is read with two defaults (%s, %s)" % (p.name, sec, key, read[sec, key], default))
    if "Nioh3EngineFix.ini" in text:
        bad.append("%s names Nioh3EngineFix.ini" % p.name)
if len(read) < 20:
    bad.append("only %d reads found: the pattern no longer matches the sources" % len(read))
for k, default in sorted(read.items()):
    if k not in shipped:
        bad.append("[%s] %s is read but not in Nioh3Streaming.ini" % k)
    elif shipped[k] != default:
        bad.append("[%s] %s ships %s but the code uses %s when it is missing" % (*k, shipped[k], default))
bad += ["[%s] %s is in Nioh3Streaming.ini but nothing reads it" % k for k in sorted(set(shipped) - set(read))]

rows = {(r["section"], r["key"]): r for r in json.loads((MOD / "settings" / "catalog.json").read_text(encoding="utf-8"))["Nioh3EngineFix"]["settings"]
        if r.get("owner") == "Streaming"}
for k, r in sorted(rows.items()):
    if shipped.get(k) != str(r["default"]):
        bad.append("[%s] %s: the settings row ships %s, the ini %s" % (*k, r["default"], shipped.get(k)))

engine = ini(MOD / "Nioh3EngineFix" / "Nioh3EngineFix.ini")
bad += ["[%s] %s is still in Nioh3EngineFix.ini" % k for k in sorted(set(shipped) & set(engine))]
for d in (*dict.fromkeys(("Nioh3EngineFix/src", MENU, MENU + "/menu")), "perf", "overlay", "loading", "input", "crash_guards"):
    for p in sorted((MOD / d).glob("*.cpp")) + sorted((MOD / d).glob("*.h")):
        for sec, key, _ in reads(p.read_text(encoding="utf-8", errors="replace")):
            if (sec, key) in shipped:
                bad.append("%s/%s still reads [%s] %s" % (d, p.name, sec, key))

for b in bad:
    print("FAIL", b)
print("test_st_ini: " + ("FAILED" if bad else "PASS (%d keys, %d rows)" % (len(shipped), len(rows))))
sys.exit(1 if bad else 0)
