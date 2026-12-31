"""One mod's own manifest.ini, for that mod's tests/manifest_test.py (its build.bat runs it).

That every shipped manifest parses with nothing ignored is the core's test (mod/n3engine/tests/manifest_test.cpp); here a mod says what
its own manifest has to say. Find a row by its key, never by its number, and do not count rows: a new setting must not break a test.
"""
import sys
from pathlib import Path

MOD_DIR = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import combo_lines  # noqa: E402


class Manifest:
    def __init__(self, test_file):
        self.path = Path(test_file).resolve().parents[1] / "manifest.ini"
        self.mod, self.rows, self.features, self.hotkeys = {}, [], [], []
        self.bad = 0
        lists = {"[row]": self.rows, "[feature]": self.features, "[hotkey]": self.hotkeys}
        now = {}
        for line in self.path.read_text(encoding="utf-8-sig").splitlines():
            line = line.strip()
            if line.lower() == "[mod]":
                now = self.mod
            elif line.lower() in lists:
                now = {}
                lists[line.lower()].append(now)
            elif line.startswith("["):
                now = {}
            elif line and line[0] not in ";#" and "=" in line:
                key, value = line.split("=", 1)
                now[key.strip().lower()] = value.strip()
        self.combo_rows = [r for r in self.rows if r.get("forcombo")]  # on the Mod Combos page, not on the mod's own
        self.rows[:] = [r for r in self.rows if not r.get("forcombo")]
        self.pages = [r for r in self.rows if r.get("type") == "page"]  # how its pages are called and where they stand: no settings
        self.rows[:] = [r for r in self.rows if r.get("type") != "page"]
        self.name = self.mod.get("name", "")
        self.tab = self.mod.get("tab") or self.name
        self.display = self.mod.get("displayname") or self.tab
        self.ini = self.mod.get("ini") or self.name + ".ini"
        self.ini_in_root = self.mod.get("iniin", "").lower() == "root"
        self.tool = self.on(self.mod, "tool")
        self.internal = self.on(self.mod, "internal")

    @staticmethod
    def on(block, key):
        return block.get(key, "").lower() in ("1", "true")

    def check(self, ok, what):
        if not ok:
            self.bad += 1
            print(f"FAIL {self.path}: {what}")

    def is_mod(self, name):
        """the name, and the DLL and ini that go with it, the ini in the mod's own folder"""
        self.check(self.name == name, f"Name is {name}")
        self.check(self.mod.get("dll") == f"Nioh3{name}.dll", f"Dll is Nioh3{name}.dll")
        self.check(self.ini == f"Nioh3{name}.ini", f"Ini is Nioh3{name}.ini")
        self.check(not self.ini_in_root, "the ini is in the mod's own folder")

    def one(self, blocks, key, value):
        """the only block with this value; {} and a FAIL when there is none or more than one"""
        found = [b for b in blocks if b.get(key) == value]
        self.check(len(found) == 1, f"{key}={value} is there once, found {len(found)}")
        return found[0] if len(found) == 1 else {}

    def done(self):
        for what in combo_lines.check(MOD_DIR, self.name):  # a Combo= line without its call, or a call without its line
            self.bad += 1
            print(f"FAIL {what}")
        print(f"{self.name} manifest_test: {'FAILED' if self.bad else 'PASS'}")
        sys.exit(1 if self.bad else 0)
