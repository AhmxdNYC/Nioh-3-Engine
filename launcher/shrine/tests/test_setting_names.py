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


if __name__ == "__main__":
    unittest.main()
