"""What our settings files say about their own settings. python3 -I mod/settings/test_ini_types.py

Mod Forge reads "<name>.ini.default" beside a mod's settings file (launcher/forge-core/SettingKinds.cs): the same file as shipped. A setting
that ships as 0 or 1 is an on/off switch there, unless a comment line directly above the key says "; Type: number" (or switch, text). Below
a [section] the line counts for all its keys.

Checked: every such line is written so that it counts, and a setting that ships as 0 or 1 and can be more has one. What a setting can be is read
from the range tables in a mod's code ({L"Key", step, lowest, highest, ...}, soulcores/forms_api.inc). Most settings are in no table, so a
new number without a table and without a line is not found here; KNOWN are those the notes in the ini call numbers.
"""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "release"))
import gen_modules  # noqa: E402

TYPES = ("number", "switch", "text")
TABLE_ROW = re.compile(r'\{L"(\w+)",\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+),')
KNOWN = {"Nioh3Training.ini": ["ArenaSwap.CrossWorldCellLoads", "Summon.PlayerCantDie", "Summon.PerceptionFix", "Debug.IFrameProbe", "Practice.Weather",
                               *("BossInsert." + k for k in ("Mission", "Chr", "X", "Y", "Z", "Yaw"))],
         "Nioh3SoulCores.ini": ["Spirit." + k for k in ("FastSummonSpawnCm", "FastSummonSpawnSideCm", "FastSummonSpawnEarlyF", "YawWatch")]}


def read(text):
    """({Section.Key: value}, {Section.Key or Section: type}, [what is wrong])"""
    values, types, wrong, section, said, head = {}, {}, [], "", None, False
    for n, raw in enumerate([*text.splitlines(), ""], 1):
        line = raw.strip()
        note = re.fullmatch(r"[;#]\s*Type:\s*(.*?)\s*", line, re.I)
        if said and not (line and line[0] not in ";#[" and "=" in line):
            wrong.append(f"line {n - 1}: a Type line with no key right below it")
        if note and note[1].lower() not in TYPES:
            wrong.append(f"line {n}: Type is not one of {', '.join(TYPES)}")
        if note and head:
            types[section] = note[1].lower()
        if line.startswith("["):
            section = line[1:].split("]")[0].strip()
        elif line and line[0] not in ";#" and "=" in line:
            key, value = line.split("=", 1)
            key = f"{section}.{key.strip()}"
            values.setdefault(key, re.split(r"\s[;#]", value)[0].strip())
            if said:
                types[key] = said
        said = note[1].lower() if note and not head else None
        head = line.startswith("[")
    return values, types, wrong


def more_than_a_switch(code):
    """The keys of the range tables in a mod's code whose range is not 0 to 1."""
    return {m[1] for m in TABLE_ROW.finditer(code) if (float(m[3]), float(m[4])) != (0, 1)}


def without_a_line(values, types, numbers):
    """The settings in `numbers` (Section.Key, or Key) that ship as 0 or 1 and are called nothing."""
    return sorted(k for k, v in values.items() if v in ("0", "1") and (k in numbers or k.split(".", 1)[1] in numbers) and k not in types and k.split(".")[0] not in types)


def ours():
    """{module: its settings file} of the mods that ship the file twice"""
    return {m: p for m in gen_modules.modules(ROOT) for n, p in m.data.items() if n.endswith(".ini.default")}


class IniTypes(unittest.TestCase):
    def test_our_files(self):
        files = ours()
        self.assertLessEqual({"Training", "SoulCores", "Saves", "SkipLoadPrompt"}, {m.name for m in files})
        tables = 0
        for m, path in files.items():
            with self.subTest(m.name):
                values, types, wrong = read(path.read_text(encoding="utf-8-sig"))
                self.assertEqual(wrong, [])
                code = "".join(f.read_text(encoding="utf-8", errors="replace") for f in sorted(m.src.glob("*")) if f.suffix in (".inc", ".h", ".c", ".cpp"))
                numbers = more_than_a_switch(code)
                tables += len(numbers)
                # an ending like Ms, Pct or Count says number by itself (Settings.cs LooksLikeNumericKeyName)
                named = {k for k in numbers if re.search(r"(Ms|Pct|Sec|Count|Frames|Min|Max)$", k)}
                self.assertEqual(without_a_line(values, types, (numbers - named) | set(KNOWN.get(path.name, []))), [])
                for k in KNOWN.get(path.name, []):
                    self.assertEqual((k in values, types.get(k)), (True, "number"), k)
        self.assertGreater(tables, 15)

    def test_a_section_line(self):
        values, types, _ = read((ROOT / "mod/soulcores/Nioh3SoulCores.ini").read_text(encoding="utf-8-sig"))
        self.assertEqual([types.get(s) for s in ("SealHits", "SealHitsA", "Spirit")], ["number", "number", None])

    def test_what_is_found(self):
        values, types, wrong = read("[A]\n; Type: number\nx=0\n; Type: Switch\ny=1 ; note\n\n; Type: number\n\nz=1\n; Type: often\nw=1\n[B]\n; Type: number\nv=0\n")
        self.assertEqual(values, {"A.x": "0", "A.y": "1", "A.z": "1", "A.w": "1", "B.v": "0"})
        self.assertEqual({k: types.get(k) for k in ("A", "A.x", "B", "B.v", "A.z")}, {"A": "number", "A.x": None, "B": "number", "B.v": None, "A.z": None})
        self.assertEqual(len(wrong), 2)
        self.assertEqual(more_than_a_switch('{L"On", 1, 0, 1, false}, {L"Speed", .1, 0, 3, true}'.replace(".1", "0.1")), {"Speed"})
        self.assertEqual(without_a_line({"A.Speed": "0", "A.On": "1", "B.Speed": "1", "C.Speed": "2"}, {"B": "number"}, {"Speed"}), ["A.Speed"])


if __name__ == "__main__":
    unittest.main()
