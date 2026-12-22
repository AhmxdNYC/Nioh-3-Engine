"""Report #304: one source of truth for mod dependencies.

Requires= in each mod's manifest.ini is the truth. Built-in modules that ship no manifest.ini are listed in three places that
must agree: mod/shared/n3requires.h (loader + in-game menu), launcher/forge-core/ModDeps.cs (Mod Forge Windows) and
launcher/shrine/linux/shrine_lib.py (Mod Forge Linux). This checks that the three lists are equal, that no module is in them
while it ships a manifest.ini (the manifest would win, so the list entry would be a second, stale truth), and that every
required name is a real module (n3modlist.h kMods) or a shipped manifest. Run: python -I test_mod_requires.py [repo root].
"""
import glob
import os
import re
import sys

ROOT = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))


def read(rel):
    with open(os.path.join(ROOT, rel), "r", encoding="utf-8-sig") as f:
        return f.read()


def manifests():
    out = {}
    for p in sorted(glob.glob(os.path.join(ROOT, "mod", "*", "manifest.ini"))):
        name, req, in_mod = None, [], False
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
                elif k.lower() == "requires":
                    req = [x.strip() for x in v.split(",") if x.strip()]
        out[name] = (os.path.relpath(p, ROOT), req)
    return out


def norm(d):
    return {k.lower(): sorted(x.lower() for x in v) for k, v in d.items()}


def main():
    bad = []
    h = read("mod/shared/n3requires.h")
    block = h[h.index("Builtin(int* n)"):h.index("*n = ", h.index("Builtin(int* n)"))]
    c = {}
    for k, v in re.findall(r'\{"(\w+)", "(\w+)"\}', block):
        c.setdefault(k, []).append(v)
    cs = read("launcher/forge-core/ModDeps.cs")
    block = cs[cs.index("BuiltInRequires ="):cs.index("};", cs.index("BuiltInRequires ="))]
    w = {k: re.findall(r'"(\w+)"', v) for k, v in re.findall(r'\{ "(\w+)", new\[\] \{ ([^}]*) \} \}', block)}
    py = read("launcher/shrine/linux/shrine_lib.py")
    block = py[py.index("BUILTIN_REQUIRES:"):py.index("\n}", py.index("BUILTIN_REQUIRES:"))]
    lx = {k: re.findall(r'"(\w+)"', v) for k, v in re.findall(r'"(\w+)": \[([^\]]*)\]', block)}
    if not re.search(r"\*n = 0;", h) and not c:
        bad.append("n3requires.h Builtin(): no entries parsed")  # an empty list says so (*n = 0), 2.0.28
    if norm(c) != norm(w):
        bad.append(f"ModDeps.cs BuiltInRequires {w} differs from n3requires.h {c}")
    if norm(c) != norm(lx):
        bad.append(f"shrine_lib.py BUILTIN_REQUIRES {lx} differs from n3requires.h {c}")

    mods = re.findall(r'\{L"(\w+)", L"', read("mod/shared/n3modlist.h"))
    mf = manifests()
    known = {m.lower() for m in mods} | {n.lower() for n in mf if n}
    for name, (path, req) in sorted(mf.items(), key=lambda x: str(x[0])):
        for r in req:
            if r.lower() not in known:
                bad.append(f"{path}: Requires={r} is not a module (n3modlist.h) or a shipped manifest")
            if r.lower() == (name or "").lower():
                bad.append(f"{path}: Requires names the mod itself")
    for k, v in c.items():
        if k.lower() not in {m.lower() for m in mods}:
            bad.append(f"n3requires.h names {k}, which is not in n3modlist.h kMods")
        if k.lower() in {n.lower() for n in mf if n}:
            bad.append(f"{k} ships a manifest.ini: declare Requires= there and drop it from the built-in lists")
        for r in v:
            if r.lower() not in known:
                bad.append(f"n3requires.h: {k} needs {r}, which is not a module")
    declared = sum(len(v[1]) for v in mf.values()) + sum(len(v) for v in c.values())
    for b in bad:
        print("FAIL " + b)
    print(f"test_mod_requires: {len(mf)} manifests, {len(c)} built-in entries, {declared} declared requirements, {len(bad)} failures")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
