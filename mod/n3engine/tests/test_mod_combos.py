"""Mod combos: one source of truth.

Combo=Partner|text in each mod's manifest.ini is the truth. Built-in modules that ship no manifest.ini are listed in three places
that must agree: mod/shared/n3combo_calc.h Builtin() (loader + in-game menu), launcher/forge-core/ModDeps.cs BuiltInCombos (Mod Forge
Windows) and launcher/shrine/linux/shrine_lib.py BUILTIN_COMBOS (Mod Forge Linux). This checks that the three lists are equal,
that no module in them ships a manifest.ini (the manifest would win, so the entry would be a second, stale truth), and that every
combo names real modules (n3modlist.h kMods or a shipped manifest). Each Combo= line has its call in the code and each call its line
(mod/shared/tests/combo_lines.py). Run: python -I test_mod_combos.py [repo root].
"""
import glob
import os
import re
import sys

ROOT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "shared", "tests"))
import combo_lines  # noqa: E402

TRIPLE = r'"(\w+)", "(\w+)", "([^"]*)"'


def read(rel):
    with open(os.path.join(ROOT, rel), "r", encoding="utf-8-sig") as f:
        return f.read()


def manifests():
    out = {}
    for p in sorted(glob.glob(os.path.join(ROOT, "mod", "*", "manifest.ini"))):
        name, combos, in_mod = None, [], False
        with open(p, "r", encoding="utf-8-sig") as f:
            for raw in f:
                line = raw.strip()
                if not line or line[0] in ";#":
                    continue
                if line.startswith("["):
                    in_mod = line.lower() == "[mod]"
                    continue
                if not in_mod or "=" not in line:
                    continue
                k, v = (x.strip() for x in line.split("=", 1))
                if k.lower() == "name":
                    name = v
                elif k.lower() == "combo":
                    combos.append(v)
        out[name] = (os.path.relpath(p, ROOT), combos)
    return out


def block(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def main():
    bad = []
    c = re.findall(r"\{" + TRIPLE + r"\}", block(read("mod/shared/n3combo_calc.h"), "Builtin(int* n)", "*n = (int)"))
    w = re.findall(r"new ComboDef\(" + TRIPLE + r"\)", block(read("launcher/forge-core/ModDeps.cs"), "BuiltInCombos =", "};"))
    lx = re.findall(r"\(" + TRIPLE + r"\)", block(read("launcher/shrine/linux/shrine_lib.py"), "BUILTIN_COMBOS:", "\n]"))
    if "*n = (int)" not in read("mod/shared/n3combo_calc.h"):
        bad.append("n3combo_calc.h Builtin(): not found")
    if c != w:
        bad.append(f"ModDeps.cs BuiltInCombos {w} differs from n3combo_calc.h {c}")
    if c != lx:
        bad.append(f"shrine_lib.py BUILTIN_COMBOS {lx} differs from n3combo_calc.h {c}")

    mods = {m.lower() for m in re.findall(r'\{L"(\w+)", L"', read("mod/shared/n3modlist.h"))}
    mf = manifests()
    known = mods | {n.lower() for n in mf if n}
    declared = 0
    for name, (path, combos) in sorted(mf.items(), key=lambda x: str(x[0])):
        if len(combos) > 4:
            bad.append(f"{path}: more than 4 Combo= lines (the rest are dropped)")
        for v in combos:
            declared += 1
            partner, sep, text = v.partition("|")
            partner, text = partner.strip(), text.strip()
            if not sep or not re.match(r"^\w{1,32}$", partner) or not text or len(text) > 64 or "|" in text or not all(" " <= ch <= "~" for ch in text):
                bad.append(f"{path}: Combo={v} is not Partner|text (ASCII, max 64): it would be dropped")
            if partner.lower() not in known:
                bad.append(f"{path}: Combo={v} names {partner}, which is not a module (n3modlist.h) or a shipped manifest")
            if partner.lower() == (name or "").lower():
                bad.append(f"{path}: Combo= names the mod itself")
    for mod, partner, text in c:
        if mod.lower() not in mods or partner.lower() not in known:
            bad.append(f"n3combo_calc.h: {mod} + {partner}: not both modules")
        if mod.lower() in {n.lower() for n in mf if n}:
            bad.append(f"{mod} ships a manifest.ini: declare Combo= there and drop it from the built-in lists")
        if not text or len(text) > 64:
            bad.append(f"n3combo_calc.h: {mod} + {partner}: text empty or longer than 64")
    bad += combo_lines.selftest() + combo_lines.check(os.path.join(ROOT, "mod"))
    for b in bad:
        print("FAIL " + b)
    print(f"test_mod_combos: {len(mf)} manifests, {declared} Combo= lines, {len(c)} built-in combos, {len(bad)} failures")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
