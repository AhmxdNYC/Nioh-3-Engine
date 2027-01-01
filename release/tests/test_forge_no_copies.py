"""Mod Forge, the installer and the updater hold nothing that is written down in a mod: no text of its manifest, no list of the mods, no count of
its rows. Otherwise a change inside one mod needs an edit there. Fails with the place and what to do instead.
py -I release/tests/test_forge_no_copies.py"""
from pathlib import Path
import re
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "release"))
import gen_modules as gen  # noqa: E402

PLACES = ("launcher/", "release/", "tools/updater/", "tools/setup/")
CODE = (".cs", ".py", ".ps1", ".sh", ".xaml", ".axaml", ".json", ".ini", ".txt", ".csproj")
LONG = 24  # a shorter text ("Boss Rush", "Outline size") says nothing about where it came from
TEXTS = ("description", "help", "label", "combo", "tooltip", "note")
LIST = 5  # so many of our mods' names in one list, each beside its file or folder, are a list of the mods
SAMPLE = "launcher/forge-core-tests/sample_colors_manifest.ini"
# Files that are generated from the mods and are in a commit on purpose, with their check. The strict list of what may ship: a wrong file is seen
# in its diff. Only between the marks.
GENERATED = {"release/install_mod.py"}
# What players read about a version that is out. It may use the words of a manifest, and stays as it is when the manifest changes.
TOLD = {"release/patch_notes.json"}
# A test that gives one real manifest to Mod Forge: for what it does with that mod, never for how many rows it has or what they say.
REAL = {
    ("launcher/forge-core-tests/Checks.cs", "mod/tools/menu"): "the in-game menu is a part of every install",
    ("launcher/forge-core-tests/ManifestHotkeyTests.cs", "mod/tools/menu"): "the in-game menu is a part of every install",
    ("launcher/forge-core-tests/PageTests.cs", "mod/Nioh3EngineFix"): "its page is put together from catalog.json and its manifest",
    ("launcher/forge-core-tests/SettingsTests.cs", "mod/Nioh3EngineFix"): "its page is put together from catalog.json and its manifest",
    ("launcher/shrine/linux/test_shrine.py", "mod/tools/menu"): "the in-game menu is a part of every install",
    ("launcher/shrine/linux/test_shrine.py", "mod/Nioh3EngineFix"): "its page is put together from catalog.json and its manifest",
    ("launcher/forge-core-tests/SettingKindTests.cs", "mod/skiploadprompt"): "only to find the mod folder, all manifests are read",
}
REAL_RX = re.compile(r"""(?:FindRepoFile\(|REPO\s*/|ROOT\s*/)[^\n;]*?["'](mod)["'/\\,)][^\n;]*?manifest\.ini""")


def mod_texts(files):
    """{text: (mod folder, key)} of every long text in the manifests ({path: content})"""
    out = {}
    for path, content in files.items():
        for line in content.splitlines():
            k, eq, v = line.partition("=")
            v = v.strip()
            if eq and k.strip().lower() in TEXTS and len(v) >= LONG:
                out.setdefault(v, (path.rsplit("/", 1)[0], k.strip()))
                if "|" in v and len(v.split("|", 1)[1]) >= LONG:  # Combo=Mod|text
                    out.setdefault(v.split("|", 1)[1], (path.rsplit("/", 1)[0], k.strip()))
    return out


def without_generated(text):
    return re.sub(re.escape(gen.BEGIN) + r".*?" + re.escape(gen.END), "", text, flags=re.S)


def copies(name, text, texts, mods, folders):
    """what is wrong with one file"""
    bad = []
    body = without_generated(text) if name in GENERATED else text
    plain = body.replace('\\"', '"')
    for t, (where, key) in texts.items():
        if t in plain:
            bad.append(f"{name} has {key}= of {where} written down: \"{t[:70]}\". Read it from the manifest (ModCatalog / mod_catalog.py have it for a mod "
                       "that is not installed), or use a made-up mod in a test")
    # a list of our mods with their files: name and "Mods/<name>/" or "Nioh3<name>.dll" near each other, many times in a row
    for block in re.findall(r"[\[({]\s*(?:[^\[\](){}]|[\[({][^\[\](){}]*[\])}]){40,6000}[\])}]", body):
        named = {m for m in mods if re.search(rf"""["'](?:[^"'\n]*[/\\])?{m}["']""", block) and re.search(rf"\b(?:Mods|Performance)[/\\]+(?:Tools[/\\]+)?{m}[/\\]", block)}
        if len(named) >= LIST and "tests" not in name.lower():
            bad.append(f"{name} has a list of our mods written down ({', '.join(sorted(named)[:6])}, ...). Take it from release/gen_modules.py")
            break
    if "test" in name.lower():
        if re.search(r'"mod",\s*\w+,\s*"manifest\.ini"', body):
            bad.append(f"{name} reads the real manifest of a mod when it finds the repo beside the program, so it fails or passes by where it was built. Use a made-up manifest")
        for m in REAL_RX.finditer(body):
            for f in folders:
                parts = f.split("/")
                asked = re.search(r"""["'/\\]""" + r"""["'\s,/\\]+""".join(map(re.escape, parts)) + r"""["'\s,/\\]+manifest""", m[0])
                if asked and (name, f) not in REAL:
                    bad.append(f"{name} tests Mod Forge with the real {f}/manifest.ini: its rows and texts change with the mod. Use {SAMPLE} or a made-up "
                               "manifest; what has to hold for every mod is checked over all of them without a count")
    return bad


def tracked():
    r = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "--", *PLACES], cwd=ROOT, capture_output=True, text=True, encoding="utf-8")
    return [f for f in r.stdout.splitlines() if f.endswith(CODE) and (ROOT / f).is_file()]


class NoCopies(unittest.TestCase):
    maxDiff = None

    def setUp(self):
        self.mods = gen.every_module()
        self.texts = mod_texts({(m.src / "manifest.ini").relative_to(ROOT).as_posix(): (m.src / "manifest.ini").read_text(encoding="utf-8-sig") for m in self.mods})
        self.names = [m.name for m in self.mods]
        self.folders = [m.src.relative_to(ROOT).as_posix() for m in self.mods]

    def ask(self, name, text):
        return copies(name, text, self.texts, self.names, self.folders)

    def test_nothing_of_a_mod_is_written_down(self):
        files = tracked()
        self.assertGreater(len(files), 100)
        self.assertGreater(len(self.texts), 100)
        bad = [b for f in files if f != "release/tests/test_forge_no_copies.py" and f not in TOLD for b in self.ask(f, (ROOT / f).read_text(encoding="utf-8", errors="replace"))]
        self.assertEqual(bad, [], "\n" + "\n".join(bad))

    def test_the_generated_files_are_in_no_commit(self):
        r = subprocess.run(["git", "ls-files", "*ShippedMods.g.cs", "*shipped_mods.py", "launcher/shrine/catalog.json"], cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(r.stdout.split(), [])

    def test_what_is_refused(self):
        text = next(t for t, (w, k) in self.texts.items() if k == "Description" and w == "mod/combatcolors")
        self.assertIn("Description= of mod/combatcolors", self.ask("launcher/forge-core/ModCatalog.cs", f'Description = "{text}"')[0])
        self.assertEqual(self.ask("launcher/forge-core/X.cs", 'Description = "' + text[:20] + '"'), [])
        rows = lambda ns: "Mods = (\n" + "".join(f'    ("{n}", "Mods/{n}/Nioh3{n}.dll"),\n' for n in ns) + ")\n"
        some = [m.name for m in self.mods if not m.tool][:8]
        for f in ("tools/updater/updater.py", "release/install_mod.py", "launcher/shrine/linux/shrine_lib.py"):
            self.assertIn("a list of our mods", self.ask(f, rows(some))[0], f)
            self.assertEqual(self.ask(f, rows(some[:2])), [], f)
        self.assertEqual(self.ask("release/install_mod.py", f"# {gen.BEGIN}\n{rows(some)}# {gen.END}\n"), [])
        cs = 'g.Put("Mods/CombatColors/manifest.ini", File.ReadAllText(FindRepoFile("mod/combatcolors/manifest.ini"), Encoding.UTF8));'
        py = 'shutil.copy(REPO / "mod" / "combatcolors" / "manifest.ini", folder)'
        self.assertIn("real mod/combatcolors/manifest.ini", self.ask("launcher/forge-core-tests/SettingKindTests.cs", cs)[0])
        self.assertIn("real mod/combatcolors/manifest.ini", self.ask("launcher/shrine/linux/test_shrine.py", py)[0])
        self.assertEqual(self.ask("launcher/shrine/linux/test_shrine.py", 'for f in (REPO / "mod").glob("**/manifest.ini"): pass'), [])


if __name__ == "__main__":
    unittest.main()
