"""Mod Forge's core names no setting and no section of our mods. python3 -I launcher/shrine/tests/test_setting_names.py

A mod describes itself: its manifest or its settings catalog says what its settings are, so a new or changed setting needs no edit in Mod Forge.
The names are read from the mods' own files under mod/ (manifest.ini, the settings files and catalog.json), there is no list of them here. Looked at: the
texts in launcher/forge-core/*.cs, and settings files of mods that ForgeCore.csproj builds in.

A name of two or more words (FrameWarp, ExtraPerf, AS_Slots) counts wherever it stands. One plain word (Enable, Look, Menu) is also what buttons
and messages say: it counts only as a pair of section and key that belong together ("Look", "Live" or "Look.Live"). So a plain word alone is
not found, and neither is a name that the code puts together.

There is no exception. What Mod Forge has to know about a setting stands in the mod's manifest, in the ".default" of its ini ("; Type: ...") or in
mod/settings/catalog.json (launcher/forge-core/SettingsCatalog.cs says what can stand there).
"""
import ast
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
CORE = ROOT / "launcher/forge-core"
TEXT_OR_COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/|@"((?:[^"]|"")*)"|"((?:\\.|[^"\\\n])*)"|\'(?:\\.|[^\'\\\n])+\'', re.S)
WORDS = re.compile(r"[A-Z][a-z]+|[A-Z]+(?![a-z])|[a-z]+")


def settings_of(files):
    """({(section, key)}, {name of a mod}) from {path: text} of manifests and settings files."""
    pairs, mods = set(), set()
    for path, text in files.items():
        manifest, section, key = Path(path).name.lower().startswith("manifest"), "", {}
        for line in [*text.splitlines(), "[end]"]:
            line = line.strip()
            if line.startswith("["):
                if manifest and key.get("key") and section.lower() in ("row", "feature", "hotkey"):
                    pairs.add((key.get("section", ""), key["key"]))
                if manifest and section.lower() == "mod" and key.get("name"):
                    mods.add(key["name"])
                section, key = line[1:].split("]")[0].strip(), {}
            elif "=" in line and line[0] not in ";#":
                name, value = (s.strip() for s in line.split("=", 1))
                if manifest:
                    key[name.lower()] = value
                else:
                    pairs.add((section, name))
    return pairs, mods


def described(catalog):
    """{(section, key)} that catalog.json names: every "section" with its "key", and every "Section.Key" in a list or as a value"""
    out = set()

    def walk(at):
        if isinstance(at, dict):
            if "section" in at and "key" in at:
                out.add((at["section"], at["key"]))
            for name, value in at.items():
                if name not in ("label", "help", "note", "otherwise", "default"):
                    walk(value)
        elif isinstance(at, list):
            for value in at:
                walk(value)
        elif isinstance(at, str):
            m = re.fullmatch(r"([A-Za-z]\w*)\.([A-Za-z]\w*)(=.*)?", at)
            if m:
                out.add((m[1], m[2]))
    walk(catalog)
    return out


def names_in(code, pairs, mods):
    """The settings and sections that the texts in `code` name: "Key", or "Section.Key" for a pair of plain words."""
    long_names = {n for p in pairs for n in p if len(WORDS.findall(n)) > 1 and re.fullmatch(r"\w+", n)} - mods
    texts = [(m.group(1) if m.group(1) is not None else m.group(2), m.start(), m.end()) for m in TEXT_OR_COMMENT.finditer(code)
             if m.group(1) is not None or m.group(2) is not None]
    found = set()
    for i, (text, _, end) in enumerate(texts):
        text = re.sub(r"\\[nrt]", " ", text)
        words = re.findall(r"\w+", text)
        found.update(w for w in words if w in long_names)
        near = list(re.findall(r"(?=\b(\w+)(?:\.|\|| = |=)(\w+)\b)", text))
        if i + 1 < len(texts) and re.fullmatch(r"\s*,\s*", code[end:texts[i + 1][1]]):
            near.append((text, texts[i + 1][0]))
        found.update(".".join(p) for p in near if p in pairs and not set(p) & long_names)
    return found


def mod_files():
    out = {}
    for f in sorted((ROOT / "mod").rglob("*.ini")):
        if not {"tests", "build"} & set(f.relative_to(ROOT).parts) and f.name != "ship.ini":
            out[f.as_posix()] = f.read_text(encoding="utf-8-sig", errors="replace")
    return out


def built_in(project):
    return {Path(p).name for p in re.findall(r'Include="([^"]*\bmod/[^"]*\.ini)"', project.replace("\\", "/"))}


def retired(installer):
    """Our mods of older versions, by their folder in RETIRED of release/install_mod.py: a leftover is still found, and may be called what a setting is called."""
    return set(re.findall(r'"Mods/(\w+)/', re.search(r"^RETIRED = \((.*?)\)", installer, re.S | re.M)[1]))


def ours():
    pairs, mods = settings_of(mod_files())
    mods |= retired((ROOT / "release/install_mod.py").read_text(encoding="utf-8"))
    return pairs | described(json.loads((ROOT / "mod/settings/catalog.json").read_text(encoding="utf-8"))), mods


def named_now():
    pairs, mods = ours()
    out = {(f.name, n) for f in sorted(CORE.glob("*.cs")) for n in names_in(f.read_text(encoding="utf-8-sig"), pairs, mods)}
    return out | {("ForgeCore.csproj", n) for n in built_in((CORE / "ForgeCore.csproj").read_text(encoding="utf-8-sig"))}


class SettingNames(unittest.TestCase):
    maxDiff = None

    def test_the_core_names_no_setting(self):
        found = named_now()
        if found:
            self.fail("\nThe core of Mod Forge names a setting of one of our mods. Say it in the mod's manifest or catalog and read it from there:\n"
                      + "\n".join(f"  {f}: {n}" for f, n in sorted(found)))

    def test_there_is_something_to_look_for(self):
        pairs, mods = ours()
        self.assertGreater(len(pairs), 900)
        self.assertGreater(len(mods), 20)
        for pair in (("Practice", "PlayerCantDie"), ("Summon", "PlayerCantDie"), ("General", "AutoContinueLoad"), ("Spirit", "FastSummonSpeed")):
            self.assertEqual(pair in pairs, pair[0] != "Practice", pair)

    def test_what_counts(self):
        files = {"a/manifest.ini": "[Mod]\nName=NewThing\n[Row]\nType=toggle\nSection=Look\nKey=Live\n; Key=NotThis\n[Feature]\nSection=NewThing\nKey=BigStep\n",
                 "a/Nioh3NewThing.ini": "[NewPart]\nPower = 1\nSome_more=2\n"}
        pairs, mods = settings_of(files)
        self.assertEqual(pairs, {("Look", "Live"), ("NewThing", "BigStep"), ("NewPart", "Power"), ("NewPart", "Some_more")})
        for code, want in {
            'x = "BigStep";': {"BigStep"}, 'Get("NewPart", "Power")': {"NewPart"}, 'f(@"a|NewPart|Power")': {"NewPart"}, '"Some_more"': {"Some_more"},
            'Get("Look", "Live")': {"Look.Live"}, '"Look.Live"': {"Look.Live"}, '"Look|Live"': {"Look.Live"},
            '"Look at it"; "Live"': set(), '"Power"': set(), '"NewThing"': set(), '// "BigStep"': set(), '/* "BigStep" */ BigStep()': set(), "'\"' + \"BigStep\"": {"BigStep"},
        }.items():
            with self.subTest(code):
                self.assertEqual(names_in(code, pairs, mods), want)
        self.assertEqual(built_in('<E Include="../../mod/a/Nioh3NewThing.ini" /><E Include="../shrine/catalog.json" />'), {"Nioh3NewThing.ini"})
        self.assertEqual(retired('A = ("Mods/No/x")\nRETIRED = ("Mods/OldThing/a.dll", "Mods/OldThing/a.ini",\n   "b.asi")\nB = ("Mods/No/x")'), {"OldThing"})
        self.assertEqual(described({"Nioh3A": {"settings": [{"section": "One", "key": "Two", "help": "Not.This", "twin": "Three.Four"}],
                                               "profiles": {"x": {"set": ["Five.Six=1.5"]}}, "live": {"keys": ["Seven.*", "Eight.Nine"]}, "words": ["Plain"]}}),
                         {("One", "Two"), ("Three", "Four"), ("Five", "Six"), ("Eight", "Nine")})




# ---- no name of a mod, a group or somebody else's tool either

LAUNCHER = ROOT / "launcher"
# {name: (why Mod Forge may say it, the only files that may; None = all)}. A name that Mod Forge or the loader has itself, or a plain word that says
# something else here. Everything else belongs into rules.json ("names") or into the manifest of the mod.
OWN = {
    "Cancel": ("the button", None),
    "Hotkeys": ("a page of Mod Forge", None),
    "Saves": ("a page of Mod Forge", None),
    "Mods": ("a page of Mod Forge, and the folder the loader reads", None),
    "Menu": ("the ini section of the menu key, and the settings group of the menu in catalog.json", None),
    "Mod Menu": ("what Mod Forge calls the menu in the game", None),
    "Nioh3Reports": ("the folder of the player's sent reports", None),
    "ReShade": ("told by its bytes, loaded by our loader and set up for it", None),
    "OptiScaler": ("told by its bytes, loaded by our loader and set up for it", None),
    "Outfits": ("the heading over the player's skins", {"UninstallPlan.cs", "shrine_tk.py"}),
    "Audio": ("the heading over the player's loose audio bank mods", {"AudioMods.cs", "ViewModDetails.cs"}),
    "Diagnostics": ("a switch of Mod Forge", {"ViewTools.cs"}),
    "Frames": ("an ending that says a setting is a number", {"Settings.cs"}),
    "Input": ("a part of a window", {"TextCard.axaml"}),
}


def mod_names():
    """{name} of our mods and headings: Name, Dll, DisplayName, Card, Category, Groups and OldGroups in the manifests, Replaces in ship.ini, and the other people's mods that rules.json knows"""
    out = set()
    for f in sorted((ROOT / "mod").rglob("*.ini")):
        if {"tests", "build"} & set(f.relative_to(ROOT).parts) or not (f.name.startswith("manifest") or f.name == "ship.ini"):
            continue
        section = ""
        for line in f.read_text(encoding="utf-8-sig", errors="replace").splitlines():
            line = line.strip()
            if line.startswith("["):
                section = line[1:].split("]")[0].lower()
            elif "=" in line and line[0] not in ";#":
                key, value = (s.strip() for s in line.split("=", 1))
                if key == "Dll":
                    out.add(value.rsplit(".", 1)[0])
                elif key in ("Name", "DisplayName", "Card", "Tab") and section == "mod" or key == "Category":
                    out.add(value)
                elif key == "ReportFile" and section == "mod":
                    out.add(value.rsplit(".", 1)[0])
                elif key == "Groups":
                    out.update(g.split("|")[0].strip() for g in value.split(","))
                elif key == "OldGroups":
                    out.update(n.strip() for g in value.split(",") for n in g.split(">"))
                elif key == "Codes":
                    out.update(c.split("|")[1].strip() for c in value.split(";") if len(c.split("|")) >= 2)
                elif key == "Replaces":
                    out.update(n.strip() for n in value.split(",") if re.fullmatch(r"\w+", n.strip()))
    names = json.loads((LAUNCHER / "shrine/rules.json").read_text(encoding="utf-8"))["names"]
    out.update(p["name"] for p in names["packs"])
    out.update((names["skillMod"]["stem"], names["skillMod"]["shown"], *names["shownNames"], *names["shownNames"].values(), *names["sameJob"], *names["sameJob"].values()))
    return {n for n in out if n and n != "*"}


def named_mods(texts, names):
    """The names in the texts of some code. One of two or more words counts wherever it stands, one plain word only as a whole text, a folder or a file."""
    found = set()
    long_names = {n for n in names if len(WORDS.findall(n)) > 1}
    either = re.compile(r"(?<![A-Za-z0-9])(?:%s)(?![A-Za-z0-9])" % "|".join(sorted(map(re.escape, long_names), key=len, reverse=True)))
    # Prefixed/compound stems (e.g. Nioh3EngineFix, Nioh3PlayerLog, Nioh3SkillMod) count case-insensitively anywhere in a text
    stems_ci = {n for n in long_names if re.match(r"^Nioh3[A-Z]", n)}
    ci_by_low = {n.lower(): n for n in stems_ci}
    either_ci = re.compile(r"(?<![A-Za-z0-9])(?:%s)(?![A-Za-z0-9])" % "|".join(sorted(map(re.escape, stems_ci), key=len, reverse=True)), re.I) if stems_ci else None
    plain = {n.lower(): n for n in sorted(names - long_names)}
    for text in texts:
        found.update(either.findall(text))
        if either_ci:
            found.update(ci_by_low[m.lower()] for m in either_ci.findall(text))
        whole = re.sub(r"^(?:Mods|Performance|Mods/Tools|Feature|Manifest)[/\\:]+|[/\\]$|\.(?:dll|asi|ini|log)$", "", text.strip(), flags=re.I)
        if whole in names or whole != text.strip() and whole.lower() in plain:
            found.add(whole if whole in names else plain[whole.lower()])
    return found


def texts_of(path, code):
    if path.suffix == ".py":
        tree = ast.parse(code)
        said = {id(n.value) for n in ast.walk(tree) if isinstance(n, ast.Expr)}  # what a function says about itself
        return [n.value for n in ast.walk(tree) if isinstance(n, ast.Constant) and isinstance(n.value, str) and id(n) not in said]
    if path.suffix in (".xaml", ".axaml"):
        return re.findall(r'="([^"]*)"', re.sub(r"<!--.*?-->", "", code, flags=re.S))
    return [m.group(1) if m.group(1) is not None else m.group(2) for m in TEXT_OR_COMMENT.finditer(code) if m.group(1) is not None or m.group(2) is not None]


def forge_code():
    """The code of Mod Forge that a player gets: the core, both windows and the Linux script. Its tests and what draws its demo pictures may name mods."""
    files = [*CORE.glob("*.cs"), *(LAUNCHER / "shrine").glob("*.cs"), *(LAUNCHER / "shrine").glob("*.xaml"), *(LAUNCHER / "shrine/linux").glob("*.py"),
             *(p for ext in ("*.cs", "*.axaml") for p in (LAUNCHER / "forge-app/app").rglob(ext) if not {"obj", "bin"} & set(p.parts))]
    made = ("ShippedMods.g.cs", "shipped_mods.py", "Selftest.cs", "demo_shot.py")
    return sorted(f for f in files if f.name not in made and not f.name.startswith("test_"))


def mods_named_now():
    names = mod_names()
    return {(f.name, n) for f in forge_code() for n in named_mods(texts_of(f, f.read_text(encoding="utf-8-sig")), names)}


class ModNames(unittest.TestCase):
    def test_mod_forge_names_no_mod(self):
        found = sorted((n, f) for f, n in mods_named_now() if n not in OWN or OWN[n][1] and f not in OWN[n][1])
        self.assertEqual(found, [], "Mod Forge names a mod or a group. It belongs into launcher/shrine/rules.json (\"names\") or into the mod's manifest.")

    def test_every_exception_is_needed(self):
        now = mods_named_now()
        self.assertEqual([n for n, (_, files) in OWN.items() if not {f for f, name in now if name == n} >= (files or set()) or n not in {name for _, name in now}], [])

    def test_there_is_something_to_look_for(self):
        self.assertGreater(len(mod_names()), 60)
        self.assertGreater(len(forge_code()), 60)

    def test_what_counts(self):
        names = {"New Thing", "NewThing", "Zed"}
        for code, want in {
            '"Paste it in New Thing."': {"New Thing"}, 'F("NewThing")': {"NewThing"}, 'x = "Mods/Zed/";': {"Zed"}, 'x = "Mods/Zed";': {"Zed"}, '"zed.dll"': {"Zed"},
            '"Zed"': {"Zed"}, '"the Zed way"': set(), '// "Zed"': set(), "NewThing()": set(), '"NewThings"': set(),
        }.items():
            with self.subTest(code):
                self.assertEqual(named_mods(texts_of(Path("a.cs"), code), names), want)
        self.assertEqual(texts_of(Path("a.py"), 'def f():\n    "Zed"\n    return "Zed"  # Zed'), ["Zed"])
        self.assertEqual(texts_of(Path("a.xaml"), '<!-- a="Zed" --><T Text="Zed"/>'), ["Zed"])


class NoManifestDuplicates(unittest.TestCase):
    def test_catalog_has_no_reset_keeps_duplicate(self):
        cat = json.loads((ROOT / "mod/settings/catalog.json").read_text(encoding="utf-8-sig"))
        dups = [k for k, v in cat.items() if isinstance(v, dict) and "resetKeeps" in v]
        self.assertEqual(dups, [], "catalog.json must not duplicate ResetKeeps= from manifest.ini")

    def test_rules_json_has_no_manifest_backup_lists(self):
        names = json.loads((LAUNCHER / "shrine/rules.json").read_text(encoding="utf-8"))["names"]
        groups = names.get("groups", {})
        for forbidden in ("list", "old", "codes"):
            self.assertNotIn(forbidden, groups, f"rules.json names.groups.{forbidden} duplicates manifest.ini")
        self.assertNotIn("catalogPages", names, "rules.json names.catalogPages duplicates catalog.json + manifests")
        shipped_stems = set()
        for f in (ROOT / "mod").rglob("manifest.ini"):
            if {"tests", "build"} & set(f.relative_to(ROOT).parts):
                continue
            for line in f.read_text(encoding="utf-8-sig", errors="replace").splitlines():
                if line.strip().startswith("Dll="):
                    shipped_stems.add(line.split("=", 1)[1].strip().rsplit(".", 1)[0].lower())
        own_shown = [k for k in names.get("shownNames", {}) if k.lower() in shipped_stems]
        self.assertEqual(own_shown, [], "rules.json names.shownNames must not duplicate our own mods' DisplayName=")


if __name__ == "__main__":
    unittest.main()
