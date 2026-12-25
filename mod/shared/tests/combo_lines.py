"""Mod combos: a Combo= line in a manifest.ini and the call that asks for the partner belong together (docs/engineer/MOD-COMBOS.md).

check(mod_dir) reads every manifest.ini and every source file below mod/ and says, in one line each, which half is missing. It also finds a
setting of a combo that is on another page than Mod Combos (rows()). Nothing to add here for a new combo. Used by the core's build (n3engine/tests/test_mod_combos.py, all mods) and by each mod's own build
(own_manifest.py, only its own combos).
"""
import os
import re

HELPER = "combo_bind.h"
GUIDE = "docs/engineer/MOD-COMBOS.md"
SKIP = {"build", "bin", "tests", "third_party", "__pycache__", "node_modules"}
CODE = (".h", ".hpp", ".c", ".cc", ".cpp", ".inc")
CALL = re.compile(r"\bN3Combo(?:Bind|IsOn)\s*\(")
NAMES = re.compile(r'[^;"]*?,\s*"(\w+)"\s*,\s*"(\w+)"\s*,')
COMMENT = re.compile(r'"(?:\\.|[^"\\\n])*"|//[^\n]*|/\*.*?\*/', re.S)


def _blank(m):
    return m[0] if m[0][0] == '"' else "\n" * m[0].count("\n")


def manifests(mod_dir):
    """[(blocks, path)] of every manifest.ini; a block = (its name in lower case, its line, [(key in lower case, value, line)])"""
    out = []
    for at, dirs, files in os.walk(mod_dir):
        dirs[:] = [d for d in dirs if d.lower() not in SKIP and not d.startswith(".")]
        if "manifest.ini" not in files:
            continue
        path = os.path.join(at, "manifest.ini")
        blocks = []
        with open(path, encoding="utf-8-sig", errors="replace") as f:
            for n, raw in enumerate(f, 1):
                line = raw.strip()
                if line.startswith("["):
                    blocks.append((line.lower(), n, []))
                elif blocks and "=" in line and line[0] not in ";#":
                    k, v = (x.strip() for x in line.split("=", 1))
                    blocks[-1][2].append((k.lower(), v, n))
        out.append((blocks, os.path.relpath(path, mod_dir)))
    return out


def _mod(blocks, key):
    return next((v for b, _, keys in blocks if b == "[mod]" for k, v, _ in keys if k == key), "")


def manifest_lines(mod_dir):
    """[(mod, partner, 'path:line')] of every Combo= line"""
    return [(_mod(blocks, "name"), v.partition("|")[0].strip(), f"{path}:{n}")
            for blocks, path in manifests(mod_dir) for b, _, keys in blocks if b == "[mod]" for k, v, n in keys if k == "combo"]


PAGE = re.compile(r"menu|page", re.I)  # a source file that draws a page, or a folder of them
PROVIDES = re.compile(r'"page\.(\w+)')
HOSTS = {"tools", "n3engine", "shared", "common", "modcombos"}  # they draw the pages of others
LITERAL = re.compile(r'"((?:\\.|[^"\\\n])*)"')
ROW = re.compile(r"n3pk_row(?:_vc)?\s*\([^;]*?;", re.S)


def rows(mod_dir, only=""):
    """A setting of a combo belongs on the Mod Combos page: a [Row] with ForCombo=, never a row of the mod's own page. What gives such a row away:
    it names the other mod of a combo. In a manifest: its label or help. In a page a mod draws itself: the text of a row (a format or n3pk_row)."""
    found = manifests(mod_dir)
    shown = {_mod(b, "name").lower(): _mod(b, "displayname") or _mod(b, "tab") for b, _ in found}
    others = {}
    for a, b, _ in manifest_lines(mod_dir):
        others.setdefault(a.lower(), set()).add(b)
        others.setdefault(b.lower(), set()).add(a)

    def named(mod, text):
        for o in sorted(others.get(mod.lower(), ())):
            for word in {o, re.sub(r"(?<=[a-z])(?=[A-Z])", " ", o), shown.get(o.lower()) or o}:
                if re.search(rf"\b{re.escape(word.rstrip('s'))}s?\b", text, re.I):  # "Soul core points": Soul Cores
                    return o
        return ""

    how = f"Settings of a combo are only on the Mod Combos page: a [Row] with ForCombo=<the other mod>. How: {GUIDE}"
    bad = []
    for blocks, path in found:
        name = _mod(blocks, "name")
        if only and only.lower() != name.lower() or name == "ModCombos":
            continue
        mine = {v.partition("|")[0].strip().lower() for b, _, keys in blocks if b == "[mod]" for k, v, _ in keys if k == "combo"}
        there = {(r.get("section", "").lower(), r.get("key", "").lower()) for r in ({k: v for k, v, _ in keys} for b, _, keys in blocks if b == "[row]") if r.get("forcombo")}
        for b, line, keys in blocks:
            row = {k: v for k, v, _ in keys}
            where = f"{path}:{line}"
            if b not in ("[row]", "[feature]"):
                continue
            if row.get("forcombo"):
                if row["forcombo"].lower() not in mine:
                    bad.append(f"{where}: ForCombo={row['forcombo']}, but this manifest has no Combo={row['forcombo']} line, so the row would be nowhere. How: {GUIDE}")
                if row.get("type", "").lower() not in ("toggle", "slider", "list"):
                    bad.append(f"{where}: a row with ForCombo= is a toggle, slider or list, not {row.get('type')}. How: {GUIDE}")
                continue
            text = " ".join(row.get(k, "") for k in ("label", "displayname", "help", "description"))
            if (row.get("section", "").lower(), row.get("key", "").lower()) in there:
                bad.append(f"{where}: {row.get('key')} is a setting of a combo and has a second row here. {how}")
            elif named(name, text):
                bad.append(f'{where}: "{row.get("label") or row.get("displayname")}" is on the page of {name} and names {named(name, text)}. {how}')
    for folder in sorted(os.listdir(mod_dir)):
        top = os.path.join(mod_dir, folder)
        if folder.lower() in HOSTS | SKIP or not os.path.isdir(top):
            continue
        code, mods = [], set()
        for at, dirs, files in os.walk(top):
            dirs[:] = [d for d in dirs if d.lower() not in SKIP and not d.startswith(".")]
            for f in files:
                if f.endswith(CODE):
                    with open(os.path.join(at, f), encoding="utf-8", errors="replace") as h:
                        text = h.read()
                    mods |= set(PROVIDES.findall(text))
                    if PAGE.search(os.path.relpath(os.path.join(at, f), top)):
                        code.append((os.path.relpath(os.path.join(at, f), mod_dir), text))
        mods = {m for m in mods if m.lower() in others and (not only or m.lower() == only.lower())}
        for path, text in code if mods else ():
            text = COMMENT.sub(_blank, text)
            in_row = [m.span() for m in ROW.finditer(text)]
            for m in LITERAL.finditer(text):
                if re.search(r"%[-+.\d*]*[sd]", m[1]) or any(a < m.start() < b for a, b in in_row):
                    for mod in sorted(mods):
                        if named(mod, m[1]):
                            bad.append(f'{path}:{text.count(chr(10), 0, m.start()) + 1}: the row "{m[1]}" on the page of {mod} names {named(mod, m[1])}. {how}')
    return bad


def calls(mod_dir):
    """[(name, name, 'path:line')] of every N3ComboBind / N3ComboIsOn call; names None when they are not written as text"""
    out = []
    for at, dirs, files in os.walk(mod_dir):
        dirs[:] = [d for d in dirs if d.lower() not in SKIP and not d.startswith(".")]
        for f in files:
            if not f.endswith(CODE) or f == HELPER:
                continue
            path = os.path.join(at, f)
            with open(path, encoding="utf-8", errors="replace") as h:
                text = h.read()
            if "N3Combo" not in text:
                continue
            text = COMMENT.sub(_blank, text)
            for m in CALL.finditer(text):
                n = NAMES.match(text, m.end())
                where = f"{os.path.relpath(path, mod_dir)}:{text.count(chr(10), 0, m.start()) + 1}"
                out.append((n[1], n[2], where) if n else (None, None, where))
    return out


def check(mod_dir, only=""):
    """what is wrong, as text; only = just the combos of this mod"""
    def key(a, b):
        return frozenset((a.lower(), b.lower()))

    lines, asks = manifest_lines(mod_dir), calls(mod_dir)
    lined, asked = {key(a, b) for a, b, _ in lines}, {key(a, b) for a, b, _ in asks if a}
    mine = only.lower()
    bad = []
    for a, b, where in lines:
        if key(a, b) not in asked and (not mine or a.lower() == mine):
            bad.append(f'{where}: Combo={b} has no call in the code, so the bonus and its switch do nothing. '
                       f'Get the partner with N3ComboBind(&slot, core, "{a}", "{b}", ...) from common/{HELPER}. How: {GUIDE}')
    for a, b, where in asks:
        if a is None:
            if not mine:
                bad.append(f'{where}: write both mod names as text in this N3ComboBind / N3ComboIsOn call ("MyMod", "Partner"). How: {GUIDE}')
        elif key(a, b) not in lined and (not mine or mine in (a.lower(), b.lower())):
            bad.append(f"{where}: the code asks for the combo {a} + {b}, but no manifest.ini has it. "
                       f"Add Combo={b}|what the player gets to the manifest.ini of {a}, with the names as in Name=. How: {GUIDE}")
    return bad + rows(mod_dir, only)


def selftest():
    """a made-up pair in a temporary folder: right, without the call, without the line, with names that are not text"""
    import tempfile
    from pathlib import Path
    line, call = "Combo=PairB|a bonus\n", 'p = N3ComboBind(&slot, core,\n  "PairA", "PairB", SVC, 1, now);'
    want = [((line, call), []), ((line, '// N3ComboBind(&s, core, "PairA", "PairB", SVC, 1, now)'), ["PairB has no call in the code"]),
            (("", call), ["no manifest.ini has it"]), ((line, call.replace('"PairB"', "PARTNER")), ["PairB has no call", "write both mod names as text"]),
            ((line, 'if (N3ComboIsOn(&s, core, "PairB", "PairA", now)) x();'), []), ((line.replace("PairB|", "pairb|"), call), [])]
    bad = []
    for (man, code), texts in want:
        with tempfile.TemporaryDirectory() as tmp:
            for name, extra in (("PairA", man), ("PairB", "")):
                d = Path(tmp) / name.lower()
                d.mkdir()
                (d / "manifest.ini").write_text(f"[Mod]\nName={name}\nDll={name}.dll\n{extra}")
            (Path(tmp) / "paira" / "a.h").write_text(code)
            got = check(tmp)
            if len(got) != len(texts) or not all(any(t in g for g in got) for t in texts):
                bad.append(f"combo_lines selftest: {man!r} + {code!r}: wanted {texts}, got {got}")
    # a setting of the combo: on the Mod Combos page, or on PairA's own by mistake
    row = "[Row]\nType=toggle\nLabel=%s\nSection=S\nKey=%s\nDefault=0\n"
    page = 'svc_publish("page.PairA"); %s'
    want = [(row % ("Glow", "G") + "ForCombo=PairB\n", "", []), (row % ("Glow", "G"), "", []), (row % ("Glow with Pair B", "G"), "", ["names PairB"]),
            (row % ("Glow", "G") + "Help=Needs the second one.\n", "", ["names PairB"]), (row % ("Glow", "G") + "ForCombo=PairC\n", "", ["has no Combo=PairC"]),
            (row % ("Glow", "G") + "ForCombo=PairB\n" + row % ("Glow", "G"), "", ["second row"]),
            (row.replace("toggle", "key") % ("Glow", "G") + "ForCombo=PairB\n", "", ["is a toggle, slider or list"]),
            ("", page % 'n3pk_row(s, 1, W, "Pair B glow", on ? "[ON]" : "[OFF]");', ["names PairB"]), ("", page % 'snprintf(o, n, "%s Pair B: %s", a, b);', ["names PairB"]),
            ("", page % 'n3pk_row(s, 1, W, "Glow", "[ON]");  // with Pair B', [])]
    for man, code, texts in want:
        with tempfile.TemporaryDirectory() as tmp:
            for name, extra in (("PairA", line + man), ("PairB", "DisplayName=The second one\n")):
                d = Path(tmp) / name.lower()
                d.mkdir()
                (d / "manifest.ini").write_text(f"[Mod]\nName={name}\nDll={name}.dll\n{extra}")
            (Path(tmp) / "paira" / "a.h").write_text(call)
            (Path(tmp) / "paira" / "a_pages.h").write_text(code)
            got = check(tmp)
            if len(got) != len(texts) or not all(any(t in g for g in got) for t in texts):
                bad.append(f"combo_lines selftest: {man!r} + {code!r}: wanted {texts}, got {got}")
    return bad
