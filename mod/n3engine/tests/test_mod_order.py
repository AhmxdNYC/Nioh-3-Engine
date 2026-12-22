"""The loader's order comes from the manifests (Order=). n3modlist.h kMods is only its fallback for a module of ours whose manifest is
missing or damaged, and how it knows that one whose folder is gone is missing. So kMods and the shipped mods must be the same mods at
the same paths, in the same order. Also: the Version= of the two mods that carry their version in code too. Run: python -I test_mod_order.py [repo root]."""
import os
import re
import sys

ROOT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "release"))
import gen_modules  # noqa: E402


def problems(kmods, mods):
    """kmods / mods: [(name, "Mods/X/Nioh3X.dll")], mods = the shipped manifests in load order"""
    out = [f"kMods {n} ({rel}) is no shipped module" for n, rel in kmods if (n, rel) not in mods]
    out += [f"{n} ({rel}) is shipped but not in kMods: the loader could not say that it is missing" for n, rel in mods if (n, rel) not in kmods]
    if not out and mods != kmods:
        out.append(f"kMods order {[n for n, _ in kmods]} differs from the manifests' Order= {[n for n, _ in mods]}")
    return out


def main():
    with open(os.path.join(ROOT, "mod", "shared", "n3modlist.h"), encoding="utf-8") as f:
        kmods = [(n, rel.replace("\\\\", "/")) for n, rel in re.findall(r'\{L"(\w+)", L"([^"]+)"\}', f.read())]
    mods = [m for m in gen_modules.modules() if not m.tool]
    bad = problems(kmods, [(m.name, f"{m.folder}/{m.dll}") for m in mods])
    if not kmods:
        bad.append("no kMods entry read")
    bad += [f"{m.name}: Order={m.order} is used twice" for a, m in zip(mods, mods[1:]) if a.order == m.order != gen_modules.NO_ORDER]
    for name, src, pat in (("BossRematch", "boss_rematch/common/addon.h", r'define ADDON_VERSION "([^"]+)"'),
                           ("Training", "training/training_pipes.h", r"int Nioh3Training_Version\(void\) \{ return (\d+); \}")):
        with open(os.path.join(ROOT, "mod", *src.split("/")), encoding="utf-8", errors="replace") as f:
            code = re.search(pat, f.read())
        said = next((m.keys.get("version") for m in mods if m.name == name), None)
        if not code or code[1] != said:
            bad.append(f"{name}: manifest Version={said}, but mod/{src} says {code[1] if code else 'nothing'}")
    a, b, c = ("A", "Mods/A/A.dll"), ("B", "Mods/B/B.dll"), ("C", "Mods/C/C.dll")
    if problems([a, b, c], [a, b, c]) or not problems([a, c], [a, b, c]) or not problems([b, a, c], [a, b, c]) or not problems([a, ("B", "Mods/B/X.dll"), c], [a, b, c]):
        bad.append("the check itself is broken")
    if len(bad) and "kMods" in " ".join(bad):
        bad.append("run: py -I tools/gen_mods.py --write")
    for x in bad:
        print("FAIL " + x)
    print(f"test_mod_order: {len(kmods)} fallback entries, {len(mods)} manifests, {len(bad)} failures")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
